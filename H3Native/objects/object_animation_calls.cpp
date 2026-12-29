// Objects: playing and blending animations (docs/ROADMAP.md 6.4).
//
// An object plays its animations on "channels". These start, advance, blend and reset them, for objects, units
// and the first-person arms of a player.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "game_function.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(820E1DA0, animation_state_offset_get);
H3_GAME_FUNCTION(822FBE70, animation_channel_get_length_seconds);

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820D63A0, timer_update_with_reset);
H3_GAME_FUNCTION(820D6D80, animations_step);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DBAD8, animation_state_record_clear_stopped);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820DCD80, animation_state_pair_export);
H3_GAME_FUNCTION(820DF7D8, animation_channel_advance_if_playing);
H3_GAME_FUNCTION(820E2418, animation_blend_get_base_weight);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820ED738, object_play_animation);
H3_GAME_FUNCTION(820EDAF8, animation_state_seek);
H3_GAME_FUNCTION(82102318, animation_choose_for_action);
H3_GAME_FUNCTION(82110730, impulse_accumulate_scaled);
H3_GAME_FUNCTION(8211A238, animation_state_needs_start);
H3_GAME_FUNCTION(8228E078, weapon_animation_state_initialize);
H3_GAME_FUNCTION(8228E1A8, animations_choose_set);
H3_GAME_FUNCTION(8228F240, animations_play);
H3_GAME_FUNCTION(822FA840, animation_channel_check_last_frame);
H3_GAME_FUNCTION(822FA988, animation_channel_set_fraction);
H3_GAME_FUNCTION(822FB1A8, animation_with_blends_update);
H3_GAME_FUNCTION(822FB6B8, animation_channel_process_events);
H3_GAME_FUNCTION(822FB790, animation_channel_sample);
H3_GAME_FUNCTION(823497F8, animation_state_pair_clear_stopped);
H3_GAME_FUNCTION(82362740, animation_blend_seconds_get);
H3_GAME_FUNCTION(82475CE0, first_person_update_bones);
H3_GAME_FUNCTION(82477E90, view_weapon_pause_animations);

namespace
{
    using namespace h3::native::helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;

    // The s16 at an address, sign-extended.
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }

    // Whether an animation channel is playing something: +17 on, a real animation graph tag (+0) and a real
    // animation index (+10; the high bit means none).
    bool LivePart(uint32_t part) { return Load8(part + 17) != 0 && Load32(part) != kNone && Load16(part + 10) < 32768; }

    // An object's entry in the object table (16 bytes): +0 its salt, +3 its type, +12 where its data is
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }

    // An object's data from its handle (the same as ObjectOf).
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// Puts an animation channel at its start, ready to play forward.
//   In:  r3 animation channel
//   Out: speed 1, position 0; four flags on at +50
// (name unconfirmed)
H3_REPLACE_INT(822FA908, animation_channel_reset, {
    uint32_t channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Speed 1
    ctx.f1.f64 = Real(0x820221FC);  // 1.0
    Call(ctx, base, animation_channel_set_fraction, channel);
    // Turn off bit 0
    Store16(channel + 12, Load16(channel + 12) & 0xFFFE);
    uint32_t result = Call(ctx, base, animation_channel_check_last_frame, channel);
    uint32_t flags = Load8(channel + 50);
    // Turn on four flags, one after the other, as the original does
    for (uint32_t bit : { 4u, 1u, 8u, 16u })
    {
        flags = (flags | bit) & 0xFF;
        Store8(channel + 50, flags);
    }
    return result;
})

// Moves an animation channel on by one tick, with the animation laid over it if there is one.
//   In:  r3 animation channel {+52 animation on top, +124 graph}; f1 how fast; r4 to r10 passed along
// r5 and what the callees leave in the registers pass through, as in the original.
// (name unconfirmed)
H3_REPLACE_INT(8228F050, animation_channel_update_with_overlay, {
    uint32_t channel = ctx.r3.u32;
    // Without a graph there is nothing to play
    if (Load32(channel + 124) == kNone)
        return channel;
    double seconds = ctx.f1.f64;
    uint64_t r4 = ctx.r4.u64, r6 = ctx.r6.u64, r7 = ctx.r7.u64, r8 = ctx.r8.u64, r10 = ctx.r10.u64;
    GuestFrame frame(ctx, base, 64);
    // Is this one playing? (+17 on, +0 a real graph, +10 a real animation)
    auto live = [](uint32_t part) { return Load8(part + 17) != 0 && Load32(part) != kNone && Load16(part + 10) < 32768; };
    // Call one of the update functions with the arguments we were given. Each may change the registers, so they are
    // set again every time
    auto update = [&](PPCFunc* function, uint32_t target) {
        ctx.r3.u64 = target;
        ctx.r4.u64 = r4;
        ctx.r6.u64 = r6;
        ctx.r7.u64 = r7;
        ctx.r8.u64 = r8;
        ctx.r9.u64 = 0;
        ctx.r10.u64 = r10;
        ctx.f1.f64 = seconds;
        Call(ctx, base, function);
    };
    // The animation on top goes first; only without one, the main animation does
    uint32_t sub = channel + 52;
    if (live(sub))
    {
        update(animation_with_blends_update, sub);
        // The movement of the whole object is added up here, but only when somebody asked for it, and for node 0
        uint32_t mask = uint32_t(r6);
        if (int32_t(uint32_t(r7)) > 0 && (mask == 0 || (Load32(mask) & 1) != 0))
        {
            ctx.r3.u64 = channel;
            ctx.r5.u64 = r8;
            ctx.f1.f64 = seconds;
            Call(ctx, base, impulse_accumulate_scaled);
        }
    }
    else if (live(channel))
        update(animation_with_blends_update, channel);
    update(animations_play, channel);
    return ctx.r3.u32;
})

// Reacts to the events of a playing animation (footsteps, sounds...) and of the two laid over it.
//   In:  r3 animation channel {+32 two layers, +40 their weights}; r4, r7 to r9, f1, f2 and one word on the
//        caller's stack passed along; f2 is multiplied by each one's weight
// (name unconfirmed)
H3_REPLACE_INT(822FB4B0, animation_channel_process_events_with_layers, {
    uint32_t part = ctx.r3.u32;
    uint64_t r4 = ctx.r4.u64, r7 = ctx.r7.u64, r8 = ctx.r8.u64, r9 = ctx.r9.u64;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    // Arguments that don't fit in registers are on the caller's stack
    uint32_t extra = Load32(ctx.r1.u32 + 84);
    if (!(Load8(part + 17) != 0 && Load32(part) != kNone && Load16(part + 10) < 32768))
        return part;
    GuestFrame frame(ctx, base, 128);
    // `at(96)` is the place that is at +96 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    Call(ctx, base, animation_blend_get_base_weight, at(96), part);
    Call(ctx, base, short_to_real_scaled, at(96));
    // How much the main animation counts compared with the two layers
    double weight = ctx.f1.f64;
    // Two more registers go to the function as the functions before left them, as in the original
    auto apply = [&](uint32_t handle, double scale, bool extraFirst) {
        // The order in which the original stores these two differs, and so does ours
        if (extraFirst)
        {
            Store32(at(84), 0);
            Store32(at(92), extra);
        }
        else
        {
            Store32(at(92), extra);
            Store32(at(84), 0);
        }
        // More arguments than "Call" can take: put them into the registers by hand
        ctx.r3.u64 = part;
        ctx.r4.u64 = handle;
        ctx.r5.u64 = r4;
        ctx.r8.u64 = r7;
        ctx.r9.u64 = r8;
        ctx.r10.u64 = r9;
        ctx.f1.f64 = f1;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            ctx.f2.f64 = Single(scale * f2);
        }
        Call(ctx, base, animation_channel_process_events);
    };
    // The main animation
    apply(Load32(part + 8), weight, true);
    // 8192 is a weight of 1: the layers don't count at all
    if (Load16(at(96)) == 8192)
        return ctx.r3.u32;
    // The two layers, if they are used (a real animation, and a weight above 0)
    for (uint32_t i = 0; i < 2; ++i)
    {
        uint32_t layer = part + 32 + i * 4, blend = part + 40 + i * 2;
        if (Load16(layer + 2) < 32768 && Short(blend) > 0)
        {
            Call(ctx, base, short_to_real_scaled, blend);
            apply(Load32(layer), ctx.f1.f64, false);
        }
    }
    return ctx.r3.u32;
})

// Reads the pose of a playing animation and of the two laid over it, by weight.
//   In:  r3 animation channel; r7 to r9, f1 to f3 and one word on the caller's stack passed along; f3 is
//        multiplied by each one's weight
// (name unconfirmed)
H3_REPLACE_INT(822FB350, animation_channel_sample_with_layers, {
    uint32_t part = ctx.r3.u32;
    uint64_t r7 = ctx.r7.u64, r8 = ctx.r8.u64, r9 = ctx.r9.u64;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    // Arguments that don't fit in registers are on the caller's stack
    uint32_t extra = Load32(ctx.r1.u32 + 84);
    if (!LivePart(part))
        return part;
    GuestFrame frame(ctx, base, 128);
    // `at(96)` is the place that is at +96 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    Call(ctx, base, animation_blend_get_base_weight, at(96), part);
    Call(ctx, base, short_to_real_scaled, at(96));
    // How much the main animation counts compared with the two layers
    double weight = ctx.f1.f64;
    // Three more registers go to the function as the functions before left them, as in the original
    auto apply = [&](uint32_t handle, double scale, bool extraFirst) {
        // The order in which the original stores these two differs, and so does ours
        if (extraFirst)
        {
            Store32(at(84), 0);
            Store32(at(92), extra);
        }
        else
        {
            Store32(at(92), extra);
            Store32(at(84), 0);
        }
        // More arguments than "Call" can take: put them into the registers by hand
        ctx.r3.u64 = part;
        ctx.r4.u64 = handle;
        ctx.r8.u64 = r7;
        ctx.r9.u64 = r8;
        ctx.r10.u64 = r9;
        ctx.f1.f64 = f1;
        ctx.f2.f64 = f2;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            ctx.f3.f64 = Single(scale * f3);
        }
        Call(ctx, base, animation_channel_sample);
    };
    // The main animation
    apply(Load32(part + 8), weight, true);
    // 8192 is a weight of 1: the layers don't count at all
    if (Load16(at(96)) == 8192)
        return ctx.r3.u32;
    // The two layers, if they are used (a real animation, and a weight above 0)
    for (uint32_t i = 0; i < 2; ++i)
    {
        uint32_t layer = part + 32 + i * 4, blend = part + 40 + i * 2;
        if (Load16(layer + 2) < 32768 && Short(blend) > 0)
        {
            Call(ctx, base, short_to_real_scaled, blend);
            apply(Load32(layer), ctx.f1.f64, false);
        }
    }
    return ctx.r3.u32;
})

// Plays an animation that was asked for by its name and a position in it.
// Used to set an object's pose from outside; it stays at that position until it changes.
//   In:  r3 object handle {+624 graph, +628 and +630 which animation, +632 position, +640 how}
//   Out: r3 = 1 once the animation has finished. Without that animation the request is dropped
// (name unconfirmed)
H3_REPLACE_INT(82350E30, object_update_pending_animation, {
    uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    // `at(144)` is the place that is at +144 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    // Nothing was asked for
    uint32_t data = Data(ctx, object), done = 0;
    if (Load32(data + 624) == kNone || Load16(data + 630) >= 32768)
        return 0;
    // Build an animation player on the stack, only for this one tick
    Call(ctx, base, weapon_animation_state_initialize, at(144));
    if (True(Call(ctx, base, animations_choose_set, at(144), Load32(data + 624), kNone, 1u)))
    {
        Call(ctx, base, animation_state_record_initialize, at(80));
        // How it should play; the 4096 is one more flag
        uint32_t mode = Load32(data + 640) == 0 ? 20993u : 20993u + 4096u;
        if (True(Call(ctx, base, object_play_animation, at(144), at(80), Load32(data + 628), mode)))
        {
            constexpr uint32_t kScales = 0x8202AED4;  // 1 / 30
            {
                ppc::FlushModeOff flushModeOff(ctx);
                // Go to the position it had: from seconds to frames (30 a second)
                ctx.f1.f64 = Single(Real(data + 632) * Real(kScales + 168));
            }
            Call(ctx, base, animation_state_seek, at(80));
            // Play one tick; a function of the game (0x82350B88) is told about it
            Call(ctx, base, animation_channel_advance_if_playing, at(144), at(80), 0x82350B88u, object);
            uint32_t flags = Load8(at(130));
            {
                ppc::FlushModeOff flushModeOff(ctx);
                // Remember the new position, in seconds again
                StoreFloat(data + 632, Single(Real(at(104)) * Real(kScales)));
            }
            // Flag 4 says that it goes on; done is the opposite
            done = ((flags >> 2) & 1) ^ 1;
        }
        Call(ctx, base, animation_state_record_clear_stopped, at(80));
    }
    // Forget the request
    if (done == 0)
    {
        uint32_t current = Data(ctx, object);
        Store16(current + 628, 0xFFFF);
        Store16(current + 630, 0xFFFF);
        Store32(current + 632, Load32(0x8202251C));  // 0.0
        Store32(current + 624, kNone);
        Store32(current + 636, kNone);
        Store32(current + 640, 0);
    }
    Call(ctx, base, animation_state_pair_clear_stopped, at(144));
    return done;
})

// Moves the bones of a device (a door, a lift, a switch) by the two animations that can lie over its main one (+448 and +500).
//   In:  r3 object handle; r4 which bones, one bit each, or 0 for all; r5 how many; r6 the bones (32 bytes each)
// r5 and what the callees leave in the registers pass through, as in the original.
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(823586E0, device_move_bones, {
    uint32_t object = ctx.r3.u32;
    uint64_t r4 = ctx.r4.u64, r5 = ctx.r5.u64, r6 = ctx.r6.u64;
    GuestFrame frame(ctx, base, 64);
    uint32_t data = Data(ctx, object);
    // From the object to its tag, its model, and the model's animations. Any of these may be missing
    uint32_t model = Load32(objects::RawTagAddress(Load32(data)) + 64);
    if (model == kNone)
        return object;
    uint32_t graph = Load32(objects::RawTagAddress(model) + 12);
    if (graph == kNone)
        return object;
    uint32_t animations = objects::RawTagAddress(graph);
    // The object has no animation channels
    if (Load16(data + 336) == 65535)
        return object;
    double one = Real(0x820221FC);  // 1.0
    uint32_t result = object;
    // The two channels
    for (uint32_t offset : { 448u, 500u })
    {
        uint32_t channel = data + offset;
        result = channel;
        // Nothing plays in this one. Skip it. (After the second one the loop is over either way)
        if (!(Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 32768))
        {
            if (offset == 448)
                continue;
            break;
        }
        // Move it on by one tick, at speed 1
        ctx.r3.u64 = channel;
        ctx.r4.u64 = animations;
        ctx.r6.u64 = r4;
        ctx.r7.u64 = r5;
        ctx.r8.u64 = r6;
        ctx.r9.u64 = 0;
        ctx.r10.u64 = object;
        ctx.f1.f64 = one;
        // (The function has so many arguments that they are put into the registers one by one)
        Call(ctx, base, animation_with_blends_update);
        result = ctx.r3.u32;
    }
    return result;
})

// Starts an animation on a unit, blending from the one before.
//   In:  r3 unit handle; r4 mode; r7 name; r9 flags; r10 and f1 passed along; on the caller's stack: where to put the
//        blend time, and a byte passed along
//   Out: r3 = 1 when it started. Asking for "none" (226, 226) on a finished animation only keeps its pose
// (name unconfirmed)
H3_REPLACE_INT(82357E48, unit_start_animation, {
    uint32_t unit = ctx.r3.u32, mode = ctx.r4.u32, kind = ctx.r7.u32;
    uint32_t flags = ctx.r9.u32, more = ctx.r10.u32;
    double seconds = ctx.f1.f64;
    // Arguments that don't fit in registers are on the caller's stack
    uint32_t out = Load32(ctx.r1.u32 + 92), quick = Load8(ctx.r1.u32 + 87);
    GuestFrame frame(ctx, base, 80);
    uint32_t header = Header(ctx, unit), data = Load32(header + 12);
    // Is it a unit? (4099 has the bits of all unit types)
    bool player = (objects::ShiftBit(Load8(header + 3)) & 4099) != 0;
    uint32_t part = data + uint32_t(Short(data + 336));
    // What it is doing now
    uint32_t current = Load32(part + 132), style = Load32(part + 144);
    if (player && Load32(data + 380) != kNone && Load8(0x828C443E) == 0)
        // A unit that a player controls gets one more flag, unless a setting says otherwise
        flags |= 512;
    // 226 is "none": nothing to start, and what plays now is still going on. So keep the pose
    if (mode == names::kCurrent && kind == names::kCurrent && (more & 0x10) == 0
        && !True(Call(ctx, base, animation_state_needs_start, part)))
    {
        Call(ctx, base, animation_state_pair_export, part, out);
        Store32(out + 108, Load32(0x8202251C));  // 0.0
        return 1;
    }
    // Start it. The function also uses r5, r6 and f1, which still have what we were given
    ctx.r3.u64 = part;  // r5, r6 and f1 pass through
    ctx.r4.u64 = mode;
    ctx.r7.u64 = kind;
    ctx.r8.u64 = flags;
    ctx.r9.u64 = more;
    ctx.r10.u64 = out;
    Call(ctx, base, animation_choose_for_action);
    if (!True(ctx.r3.u32))
        return 0;
    // How long should the change from the old one to the new one take? That depends on both
    uint32_t blend = (current == mode || mode == names::kCurrent) ? (quick != 0 ? 1u : 0u) : 1u;
    ctx.f1.f64 = seconds;
    Call(ctx, base, animation_blend_seconds_get, 0u, blend, style, kind);
    StoreFloat(out + 108, ctx.f1.f64);
    return 1;
})

// Clears the animations of one of the weapons a player holds in first person.
//   In:  r3 which player (0 to 3); r4 which weapon (0 or 1)
//   Out: its four animation channels empty and six handles NONE ("fp weapons")
// (name unconfirmed)
H3_REPLACE_INT(82476CA0, first_person_weapon_reset, {
    // Each player has 9264 bytes with two weapons of 4540 bytes
    uint32_t slot = objects::TlsSlot(ctx, tls::kFirstPersonWeapons) + ctx.r3.u32 * 9264 + ctx.r4.u32 * 4540 + 48;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, animation_state_initialize, slot + 272);
    Call(ctx, base, animation_state_initialize, slot + 220);
    uint32_t main = slot + 44;
    // No animations chosen
    for (uint32_t offset : { 328u, 330u, 332u, 334u, 324u, 326u })
        Store16(slot + offset, 0xFFFF);
    Call(ctx, base, animation_state_initialize, main);
    Call(ctx, base, animation_state_initialize, main + 52);
    // 0xFFBF is everything but bit 6
    Store16(main + 128, Load16(main + 128) & 0xFFBF);
    return ctx.r3.u32;
})

// Keeps a special first-person animation (one that isn't a weapon's) going, and ends it when it is over.
//   In:  r3 which player (0 to 3)
//   Out: r3 = 1 while it plays; when it ends the hands go back to the weapon
// (name unconfirmed)
H3_REPLACE_INT(824782D0, player_update_first_person_animation, {
    uint32_t player = ctx.r3.u32;
    if (player > 3)
        return 0;
    GuestFrame frame(ctx, base, 64);
    uint32_t state = objects::TlsSlot(ctx, tls::kFirstPersonWeapons) + player * 9264;
    // 0x40: there is a special animation. 0x80: it is playing
    uint32_t flags = Load32(state);
    if ((flags & 0x40) == 0)
        return 0;
    if (flags & 0x80)
    {
        uint32_t animation = state + 92;
        bool playing = false;
        // Is it still a proper animation?
        if (True(Call(ctx, base, animation_state_keyframes_enabled, animation)))
        {
            // Move it on by one tick, and work out the pose of the hands from it (8192 bytes for each player)
            uint32_t buffer = objects::TlsSlot(ctx, tls::kFirstPersonBones) + (player << 13);
            if (True(Call(ctx, base, animations_step, animation, 0x82473750u, player, Load32(state + 48 + 1132), buffer + 2048, buffer)))
            {
                // Has it reached its end?
                bool live = Load8(animation + 17) != 0 && Load32(animation) != kNone && Load16(animation + 10) < 32768;
                bool skip = !live || ((Load8(animation + 50) >> 1) & 1) != 0;
                if (!skip && !True(Call(ctx, base, animation_state_needs_start, animation)))
                    playing = true;
            }
            Call(ctx, base, timer_update_with_reset, animation);
            Call(ctx, base, first_person_update_bones, player, 0u);
        }
        // It is over: forget it
        if (!playing)
        {
            uint32_t now = Load32(state) & ~0x80u;
            Store32(state + 9252, kNone);
            Store32(state + 9256, kNone);
            Store32(state, now);
            Store16(state + 9260, 0xFFFF);
            Store16(state + 9262, 0xFFFF);
        }
    }
    // May the hands go back to the weapon?
    if (True(Call(ctx, base, view_weapon_pause_animations, player, 0u)))
        return 0;
    return 1;
})

// Tells how long an object's current animation is and how far along it is.
// Both are 0 when the object plays none.
//   In:  r3 object handle; r4 where to put the length in seconds, or 0
//   Out: f1 = the position in seconds (the frame, +24, at 30 frames a second)
// (name unconfirmed)
H3_REPLACE_DOUBLE(82354FD8, object_animation_get_times, {
    uint32_t out = ctx.r4.u32;
    // Its animation channel is somewhere in its data; +336 says where
    uint32_t object = ObjectOf(ctx, ctx.r3.u32), block = object + uint32_t(int32_t(int16_t(Load16(object + 336))));
    double zero = Real(kZero);
    GuestFrame frame(ctx, base, 32);
    // The length, if it is wanted
    if (out != 0)
    {
        double value = zero;
        if (LivePart(block))
        {
            Call(ctx, base, animation_channel_get_length_seconds, block);
            value = ctx.f1.f64;
        }
        StoreFloat(out, value);
    }
    if (!LivePart(block))
        return zero;
    ppc::FlushModeOff flushModeOff(ctx);
    // The frame times 1/30 is the time in seconds
    return Single(Real(block + 24) * Real(0x8202AED4));  // 1 / 30
})

// Tells how far the current frame of an animation moves and turns its object.
//   In:  r3 animation channel {+20 weight, +24 frame}; r4 movement out; r5 turn out
//   Out: both scaled by the weight; zero when the channel plays nothing
// (name unconfirmed)
H3_REPLACE_INT(822FB030, animation_channel_get_offset, {
    // Start with no movement and no turn
    uint32_t light = ctx.r3.u32, color = ctx.r4.u32, intensity = ctx.r5.u32;
    uint32_t a = Load32(0x8203AA90), b = Load32(0x8203AA94), c = Load32(0x8203AA98);  // (0, 0, 0); 0.0
    StoreFloat(intensity, Real(kZero));
    Store32(color, a);
    Store32(color + 4, b);
    Store32(color + 8, c);
    // Nothing plays
    if (Load8(light + 17) == 0 || Load32(light) == 0xFFFFFFFF || Load16(light + 10) >= 32768)
        return light;
    GuestFrame frame(ctx, base, 64);
    uint32_t frameIndex = frame.Address(0), values = frame.Address(8);
    // The number of the frame, without what comes after the point
    int32_t index = ppc::Fctiwz(Real(light + 24));
    Store32(frameIndex, uint32_t(index));
    // Read both for this frame
    uint32_t result = Call(ctx, base, animation_state_offset_get, light, uint32_t(index), values, frameIndex);
    ppc::FlushModeOff flushModeOff(ctx);
    // And multiply them by how much this animation counts
    double scale = Real(light + 20);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(color + i, Single(scale * Real(values + i)));
    StoreFloat(intensity, Single(scale * Real(frameIndex)));
    return result;
})
