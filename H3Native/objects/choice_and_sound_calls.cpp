// Medium-sized functions from many places: what AI characters choose and forget, how strong a hit is, which sound is played and
// whether it can be heard, animations, and lights that throw a picture.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82087C20, record_flags_predicate);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820AC2E8, attachment_get_world_matrix);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820B67E0, actor_behavior_choose_child);
H3_GAME_FUNCTION(820BF098, actor_get_engage_properties);
H3_GAME_FUNCTION(820BF9A8, actor_update_steady_fire_flag);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820ED798, animation_channel_start_playing);
H3_GAME_FUNCTION(820F8B88, sound_get_maximum_distance);
H3_GAME_FUNCTION(820F8C08, sound_get_dont_play_distance);
H3_GAME_FUNCTION(820F8C88, sound_find_nearest_listener);
H3_GAME_FUNCTION(820F9188, sound_distances_get);
H3_GAME_FUNCTION(820F9318, real_inverse_interpolate_clamped);
H3_GAME_FUNCTION(820F9390, sound_get_gain);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820F9790, decibels_clamp);
H3_GAME_FUNCTION(820FA4F8, sound_permutation_pick_random);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(82129A18, sound_is_xma);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(821F6900, sound_pitch_range_get_first_runtime_permutation_flag);
H3_GAME_FUNCTION(821F8F90, sound_source_from_sound);
H3_GAME_FUNCTION(821F9AA0, cone_random_velocity);
H3_GAME_FUNCTION(82205B58, real_inverse_interpolate_scaled);
H3_GAME_FUNCTION(822232F0, teams_are_allied_now);
H3_GAME_FUNCTION(822AB988, cache_block_request);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(82528238, creature_second_list_iterator_next);
H3_GAME_FUNCTION(82557400, actor_clump_delete_prop);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kSilence = 0x8203AA58;       // the quietest a sound can be, in decibels

    // Some functions give a float in r3, as its 32 bits
    double FromBits(uint32_t bits) { return double(std::bit_cast<float>(bits)); }

    // The larger one of two sizes, whichever sign they have
    double LargerSize(double a, double b) { return std::fabs(a) > std::fabs(b) ? std::fabs(a) : std::fabs(b); }

    // Is one bit set in a row of 32-bit words? And sets or clears one
    uint32_t BitWord(uint32_t row, uint32_t bit) { return row + uint32_t(int32_t(bit) >> 5) * 4; }
    bool BitIsSet(uint32_t row, uint32_t bit) { return (Load32(BitWord(row, bit)) & ShiftBit(bit & 31)) != 0; }
    void SetBit(uint32_t row, uint32_t bit, bool on)
    {
        const uint32_t word = BitWord(row, bit), old = Load32(word), mask = ShiftBit(bit & 31);
        Store32(word, on ? old | mask : old & ~mask);
    }

    // How many variants (recordings) does a sound have? A tag keeps two numbers of 6 bits
    uint32_t VariantCount(uint32_t variants)
    {
        const uint32_t counts = Load32(variants + 8);
        return Load8(kSoundTagsAreWide) != 0 ? counts >> 26 : counts >> 20 & 63;
    }
    // A sound's entry in the table of its variants: 12 bytes, found through the number at +6 of its tag
    uint32_t SoundVariants(uint32_t sound) { return Load32(Load32(kSoundTags) + 64) + uint32_t(Short(sound + 6)) * 12; }
    // What sounds of the same kind have in common: 68 bytes, through the number at +12
    uint32_t SoundClass(uint32_t sound) { return Load32(Load32(kSoundTags) + 16) + uint32_t(Short(sound + 12)) * 68; }

    // How strongly something pushes at a distance: 0 at the edge, 1 a `reach` further. Never outside of that
    double PushPart(double distance, double reach)
    {
        const double zero = Real(kZero), positive = distance > zero ? distance : zero;
        double part = positive < reach ? (distance > zero ? distance : zero) : reach;
        return Single(part / reach);
    }

    // Moves a point along a direction
    void MoveAlong(uint32_t point, uint32_t direction, double distance)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(point + i, Single(Real(direction + i) * distance + Real(point + i)));
    }
}

// Makes a hit weaker or stronger that comes from an AI character, or that a character in a vehicle gives.
//   In:  r3 who hits; r4 who is hit; r5 the hit: +4 bits; r6 how strong it is, which is changed
//   Out: r3 = 1 when something was changed
// (name unconfirmed)
H3_REPLACE_INT(820F4F78, actor_scale_damage, {
    const uint32_t attacker = ctx.r3.u32, victim = ctx.r4.u32, hit = ctx.r5.u32, strength = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (attacker == kNone)
        return 0;
    // Is it a player, an AI character, or one that rides with a player?
    const uint32_t vitality = Call(ctx, base, object_get_damage_info, victim);
    uint32_t actor = 0;
    bool isPlayer = false, withPlayer = false;
    if (const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, attacker, 0x1003u))
    {
        if (Load32(unit + 364) == kNone)
            isPlayer = Load32(unit + 380) != kNone;
        else
        {
            actor = Actor(ctx, Load32(unit + 364));
            const uint32_t vehicle = Load32(actor + 904);
            if (vehicle != kNone)
            {
                // Look at everybody in the same vehicle
                GuestFrame frame(ctx, base, 112);
                const uint32_t search = frame.Address(0);
                Call(ctx, base, vehicle_passenger_iterator_new, search, vehicle);
                while (!withPlayer && True(Call(ctx, base, object_passenger_iterator_next, search)))
                    withPlayer = Load32(Data(ctx, Load32(search + 16)) + 380) != kNone;
            }
        }
    }
    // Bit 11: only players can hurt this one
    if (vitality != 0 && (Load32(vitality) & 0x800) != 0 && !withPlayer && !isPlayer)
    {
        StoreFloat(strength, Real(kZero));
        return 1;
    }
    // Bit 3 of the hit: it is one that an AI character's skill counts for
    const uint32_t bits = actor != 0 ? Load32(hit + 4) : 0;
    if ((bits & 8) == 0)
        return 0;
    uint32_t changed = 0;
    const double zero = Real(kZero);
    if ((ShiftBit(Load8(ObjectEntry(ctx, victim) + 3)) & 0x1003) != 0)
    {
        const uint32_t data = Data(ctx, victim), game = TlsSlot(ctx, kGame);
        if (Load32(game + 16) == 1 && Load32(data + 380) != kNone)
        {
            // In the campaign, a player is hit. Is the attacker one of the eight that may finish a player off?
            const uint32_t ai = TlsSlot(ctx, tls::kAiGlobals);
            bool listed = false;
            for (uint32_t i = 0; i < 8 && !listed; ++i)
                listed = Load32(ai + 1020 + i * 16) == Load32(actor + 20);
            if (listed && True(Call(ctx, base, teams_are_allied_now, uint32_t(Short(actor + 32)), 1u)))
            {
                Store32(hit + 4, bits | 4);
                return 1;
            }
        }
        // An AI character hits another one: that has its own strength, and other ones in a vehicle and with a player
        const uint32_t globals = Load32(kGameGlobalsTag);
        if (Load32(data + 364) != kNone && globals != 0 && int32_t(Load32(globals + 200)) > 0)
        {
            const uint32_t strengths = Load32(globals + 204);
            if (TlsSlot(ctx, tls::kAiGlobals) != 0)
            {
                double part = Real(strengths + (Load32(actor + 904) == kNone ? 0 : withPlayer ? 8 : 4));
                if (part > zero)
                {
                    changed = 1;
                    StoreFloat(strength, Single(Real(strength) * part));
                }
            }
        }
    }
    // Every character can have a strength of its own
    const double own = Real(actor + 2492);
    if (!(own > zero))
        return changed;
    StoreFloat(strength, Single(own * Real(strength)));
    return 1;
})

// An object goes away: makes all AI characters forget it.
//   In:  r3 object
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82557798, ai_forget_object, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    uint32_t result = object;
    GuestFrame frame(ctx, base, 176);  // +0 the walk through a group, +20 the walk through a table
    // Is it something that several characters can use together (type 11), such as a big weapon? Then they can go on with another
    // one of the same group
    uint32_t other = kNone;
    bool shared = false, unit = false;
    if (Byte(data + 154) == 11)
    {
        const uint32_t part = data + uint32_t(Short(data + 374));
        if (Load32(data + 368) == 0 && part != 0)
        {
            shared = true;
            const uint32_t group = Load32(part + 8);
            if (group != kNone)
            {
                const uint32_t search = frame.Address(0);
                Store32(search + 4, kNone);
                Store32(search, Load32(TlsElement(ctx, tls::kSwarms, group, 52) + 24));
                while (other == kNone && (result = Call(ctx, base, creature_second_list_iterator_next, search)) != 0)
                    if (Load32(search + 4) != object)
                    {
                        other = Load32(search + 4);
                        break;
                    }
            }
        }
    }
    else
        unit = (ShiftBit(uint32_t(Byte(data + 154))) & 0x1003) != 0;

    // Go through all squads (264 bytes each), and through the targets that a squad knows (196 bytes each, a list)
    const uint32_t search = frame.Address(20);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        BeginTableSearch(search, TlsSlot(ctx, kActorSquads));
    while (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        const uint32_t squad = result = Call(ctx, base, data_iterator_next, search);
        if (squad == 0)
            break;
        bool found = false;
        uint32_t next = Load32(TlsElement(ctx, kActorSquads, Load32(search + 4), 264) + 28);
        while (next != kNone)
        {
            const uint32_t handle = next, target = TlsElement(ctx, kTargets, handle, 196);
            next = Load32(target + 28);
            bool removed = false;
            if (Load32(target + 8) == object)
            {
                // This is the one. Take the other one instead, or remove it from the list
                found = true;
                if (other != kNone)
                    Store32(target + 8, other);
                else
                {
                    result = Call(ctx, base, actor_clump_delete_prop, squad, handle);
                    removed = true;
                }
            }
            else if (Load32(target + 152) == object)
            {
                // It is only what the target sits in or stands on
                Store32(target + 152, kNone);
                Store8(target + 191, 0);
                Store8(target + 190, 0);
            }
            if (!removed && shared && Load8(target + 42) != 0)
            {
                // What each character knows about the target (60 bytes each, a list)
                for (uint32_t prop = Load32(TlsElement(ctx, kTargets, handle, 196) + 32); prop != kNone;)
                {
                    const uint32_t known = TlsElement(ctx, kProps, prop, 60);
                    prop = Load32(known + 44);
                    if (Load32(known + 16) == object)
                    {
                        found = true;
                        Store32(known + 16, other);
                    }
                }
            }
            // A squad knows everything but characters and vehicles only once
            if (found && !unit)
                break;
        }
    }
    // A vehicle: nobody follows it any longer
    if (Load8(data + 154) == 1)
    {
        BeginTableSearch(search, TlsSlot(ctx, kTrackings));
        while (const uint32_t tracking = result = Call(ctx, base, data_iterator_next, search))
            if (Load32(tracking + 72) == object)
                Store32(tracking + 72, kNone);
    }
    return result;
})

// Chooses which variant (recording) of a sound to play, so that the same one doesn't come twice in a row.
//   In:  r3 sound tag; r4 where to put it: +0 is always 0, +1 which variant, or -1 both when there is none; r5 a byte that is
//        set to 0, or 0
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8223DCF8, sound_choose_variant, {
    const uint32_t tag = ctx.r3.u32, out = ctx.r4.u32, flag = ctx.r5.u32;
    if (flag != 0)
        Store8(flag, 0);
    uint32_t result = tag, count = 0, sound = 0;
    // Only sounds with one group of variants
    if (tag != kNone && Load8((sound = TagData(tag)) + 3) == 1)
        count = VariantCount(result = SoundVariants(sound));
    if (count == 0)
    {
        Store8(out, 0xFF);
        Store8(out + 1, 0xFF);
        return result;
    }
    // Where in the long row of bits is the sound's memory? It has one bit for each variant that was played already, and behind
    // them the number of the last one
    const uint32_t memory = result = Call(ctx, base, sound_pitch_range_get_first_runtime_permutation_flag, result, sound);
    if (memory == kNone)
        // It has none: any variant, by chance
        Store8(out + 1, NextRandomBelow(TlsSlot(ctx, kRandomSeed), int32_t(count)));
    else
    {
        // How many bits does the number of the last one need?
        uint32_t width = 1;
        if (count > 1)
            for (uint32_t rest = count - 1; rest != 1; rest >>= 1)
                ++width;
        const uint32_t row = Load32(0x828C403C);
        GuestFrame frame(ctx, base, 80);
        const uint32_t playedAddress = frame.Address(0);
        uint32_t played = 0, last = 0;
        for (uint32_t i = 0; i < count; ++i)
            if (BitIsSet(row, memory + i))
                played |= ShiftBit(i);
        Store32(playedAddress, played);
        for (uint32_t i = 0; i < width; ++i)
            if (BitIsSet(row, memory + count + i))
                last |= ShiftBit(i);
        // Choose. In the campaign, bit 4 of a setting takes part too
        const uint32_t game = TlsSlot(ctx, kGame);
        const uint32_t settings = Load32(game + 16) == 1 ? Load32(game + 344) : 0;
        const uint32_t seed = TlsSlot(ctx, kRandomSeed);
        result = Call(ctx, base, sound_permutation_pick_random, sound, 0u, uint32_t(int32_t(int16_t(last))), playedAddress, seed, flag,
                      settings >> 4 & 1);
        Store8(out + 1, result);
        // Remember it
        for (uint32_t i = 0; i < width; ++i)
            SetBit(row, memory + count + i, (ShiftBit(i) & uint32_t(Byte(out + 1))) != 0);
        for (uint32_t i = 0; i < count; ++i)
            SetBit(row, memory + i, (ShiftBit(i) & Load32(playedAddress)) != 0);
    }
    Store8(out, 0);
    return result;
})

// Can a sound be played now, and would anybody hear it?
//   In:  r3 sound tag; r4 who plays it: +12 bits, +16 how likely, +20 how loud, +76 how far it can be heard; r5 where to put the
//        nearest listener; r6 where to put why not, or 0 (0 it can, 1 by chance, 4 too quiet or too far away, 5 no sound at all)
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821A3CD0, sound_can_be_heard, {
    const uint32_t tag = ctx.r3.u32, source = ctx.r4.u32 + 12, listenerOut = ctx.r5.u32, reasonOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    enum Reason : uint32_t { kCanBeHeard = 0, kByChance = 1, kTooQuiet = 4, kNoSound = 5 };
    auto Tell = [&](Reason reason) {
        if (reasonOut != 0)
            Store32(reasonOut, reason);
        return uint32_t(reason == kCanBeHeard);
    };
    // The sound system has to run, and the sound has to be loaded
    const uint32_t state = Load32(kSoundSystem);
    if (Load8(state + 152) == 0 || Load8(state + 153) == 0 || Load8(state + 154) == 0)
        return Tell(kNoSound);
    if (!True(Call(ctx, base, sound_is_xma, tag)))
        return Tell(kNoSound);
    // Some sounds are only played now and then
    const uint32_t sound = TagData(tag);
    const double chance = NextRandomUnit(h3::hooks::LocalRandomSeedAddress()), likely = Real(source + 4);
    const uint32_t range = Load32(Load32(kSoundTags) + 28) + uint32_t(Short(sound + 14)) * 20;
    double skip = Single(Single(Real(range + 16) - Real(range + 12)) * likely + Real(range + 12));
    skip = Single(Real(SoundClass(sound) + 20) * skip);
    if (!(chance > skip))
        return Tell(kByChance);
    // It needs at least one variant
    if (!True(Call(ctx, base, sound_is_xma, tag)) || Load8(sound + 3) == 0 || VariantCount(SoundVariants(sound)) == 0)
        return Tell(kTooQuiet);
    // How far can it be heard? Bit 3: whoever plays it says that
    GuestFrame frame(ctx, base, 128);  // +0 a number, +16 the four distances {silent below, quieter from, .., silent from}
    double farthest;
    if ((Load16(source) >> 3 & 1) != 0)
        farthest = Real(source + 64);
    else
    {
        Call(ctx, base, sound_get_maximum_distance, tag);
        farthest = ctx.f1.f64;
    }
    ctx.f2.f64 = farthest;
    Call(ctx, base, sound_get_dont_play_distance, tag);
    // Who is the nearest listener, and how far away?
    ctx.f2.f64 = farthest;
    ctx.r6.u64 = frame.Address(0);  // the 4th place: floats take one each too
    const uint32_t listener = Call(ctx, base, sound_find_nearest_listener, source);
    Store32(listenerOut, listener);
    if (listener == kNone)
        return Tell(kTooQuiet);
    const uint32_t limits = frame.Address(16);
    Call(ctx, base, sound_distances_get, source, tag, limits);
    double distance = Real(frame.Address(0));
    if (distance < Real(limits + 4))
    {
        // Close: measure from the other side
        const double end = Real(limits + 12);
        ctx.f3.f64 = Single(end - distance);
        ctx.f2.f64 = Single(end - Real(limits));
        ctx.f1.f64 = Single(end - Real(limits + 4));
    }
    else
    {
        ctx.f3.f64 = distance;
        ctx.f2.f64 = Real(limits + 12);
        ctx.f1.f64 = Real(limits + 8);
    }
    Call(ctx, base, real_inverse_interpolate_scaled);
    const double part = ctx.f1.f64;
    // How loud is that all together, in decibels?
    ctx.f1.f64 = likely;
    const double own = FromBits(Call(ctx, base, sound_get_gain, sound, Load32(source + 8)));
    ctx.f1.f64 = part;
    const double byDistance = FromBits(Call(ctx, base, gain_to_decibels));
    const double loudness = Single(Real(SoundClass(sound) + 28) + Single(own + byDistance));
    // Bits 8 and 11: it doesn't matter how loud
    const uint32_t bits = Load16(source);
    if ((bits >> 11 & 1) != 0 || (bits >> 8 & 1) != 0 || loudness > Real(kSilence))
        return Tell(kCanBeHeard);
    return Tell(kTooQuiet);
})

// Puts what was asked for into an object's animation state: which animation to play, and how to change over to it.
//   In:  r3 state: +0 the animation, +52 a second one that is mixed in, +120 the object, +124 its animation tag, +128 bits, +132
//        the names of the animation (16 bytes), +148 those before; r4 what was asked for: +0 names, +16 the second animation,
//        +60 the first, +104 bits, +108 seconds
//   Out: r3 = 1 when an animation plays afterwards
// (name unconfirmed)
H3_REPLACE_INT(82120B80, animation_state_apply_request, {
    const uint32_t state = ctx.r3.u32, request = ctx.r4.u32, second = state + 52, names = state + 132;
    ppc::FlushModeOff flushModeOff(ctx);
    // Stops an animation
    auto stop = [&](uint32_t animation) { Call(ctx, base, animation_state_initialize, animation); };
    // Bit 0 of an animation's bits: it stands still at its end when nothing follows it; note that it does
    auto hold = [&]() {
        if ((Load16(state + 12) & 1) != 0)
            Store8(state + 50, Load8(state + 50) | 1);
    };
    auto stopSecond = [&]() {
        stop(second);
        if (AnimationIsPlaying(state))
            hold();
        else
            stop(state);
    };
    Store16(state + 130, Load16(state + 130) & ~3u);
    // Bit 4: without the second animation
    if ((Load16(request + 104) >> 4 & 1) != 0)
        stopSecond();
    const uint32_t bits = Load16(request + 104);
    bool plays = false;
    if ((bits >> 3 & 1) != 0 || ((bits >> 2 & 1) != 0 && Load16(request + 70) >= 0x8000))
    {
        // Bit 3 (or bit 2 when none was found): only the names change, the animation goes on
        plays = true;
        Copy(names, request, 16);
        stopSecond();
    }
    else
    {
        uint32_t missing = 0;
        bool lookUp = true;
        if (Load16(request + 70) < 0x8000 && True(Call(ctx, base, animation_channel_start_playing, state, request + 60)))
        {
            plays = true;
            // And the second one
            if (Load16(request + 26) >= 0x8000)
            {
                stop(second);
                lookUp = false;
            }
            else if (True(Call(ctx, base, animation_channel_start_playing, second, request + 16)))
            {
                hold();
                lookUp = false;
            }
            else
            {
                stop(second);
                missing = Load32(request + 24);
            }
        }
        else
        {
            // It can't play: stop both
            stop(state);
            stop(second);
            Store16(state + 128, Load16(state + 128) & ~0x40u);
            missing = Load32(request + 68);
        }
        // Look up the one that couldn't play, which makes sure that it gets loaded
        if (lookUp)
            Call(ctx, base, animation_graph_get_animation, TagData(Load32(state + 124)), missing);
        if (plays)
        {
            // Remember the names, and those before
            Copy(state + 148, names, 16);
            Store16(state + 128, Load16(state + 128) & ~1u);
            Copy(names, request, 16);
            // Change over to it little by little. Bit 11: at once
            const uint32_t object = Load32(state + 120);
            const double seconds = Real(request + 108);
            if (object != kNone && seconds > Real(kAlmostNothing) && (Load16(request + 104) >> 11 & 1) == 0)
            {
                ctx.f1.f64 = seconds;
                Call(ctx, base, object_update_node_functions, object);
            }
        }
    }
    // Bit 6: there is an animation
    const bool set = Load32(state + 124) != kNone && plays;
    Store16(state + 128, set ? Load16(state + 128) | 0x40 : Load16(state + 128) & ~0x40u);
    return plays;
})

// Sets a new record to its first state: a number of four parts that are all alike, and a few settings.
//   In:  r3 the record: +0 is 1; parts of 28 bytes at +4, +36, +64 and +92; +32 and +34 are -1; +120 to +123
//   Out: r3 the record
// (name unconfirmed)
H3_REPLACE_INT(822645F0, four_part_record_initialize, {
    const uint32_t record = ctx.r3.u32;
    Store32(record, 1);
    // The four parts
    constexpr uint32_t kParts[4] = {4, 36, 64, 92};
    for (uint32_t part : kParts)
    {
        // All 0, but two bytes that are -2 ("not chosen")
        for (uint32_t i = 0; i < 28; i += 4)
            Store32(record + part + i, 0);
        Store8(record + part + 10, uint32_t(-2));
        Store8(record + part + 11, uint32_t(-2));
    }
    // Two numbers that say "none", in the last word of the first part
    Store16(record + 32, 0xFFFF);
    Store16(record + 34, 0xFFFF);
    // The settings that it starts with
    Store8(record + 120, 5);
    Store8(record + 121, 30);
    Store8(record + 122, 30);
    Store8(record + 123, 0);
    return record;
})

// A sound gets louder or quieter over some time. How loud is it now, and can it be heard?
//   In:  r3 the sound that is played: +4 bits, +178 how the change goes (0 evenly, 1 fast first, 2 slowly first), +180 the
//        loudness after it in decibels, +184 when it begins and +188 when it ends (-1 = from now on)
//   Out: r3 = 1 if so; 0 when it doesn't change at all
// (name unconfirmed)
H3_REPLACE_INT(8213D038, sound_fade_is_audible, {
    const uint32_t played = Load32(Load32(kPlayedSounds) + 68) + (ctx.r3.u32 & 0xFFFF) * 192;
    if ((Load16(played + 4) >> 7 & 1) == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // The clock counts thousandths of a second. Without times, both numbers are relative to now; note when that is
    const uint32_t state = Load32(kSoundSystem);
    if (Load32(played + 184) == kNone || Load32(played + 188) == kNone)
    {
        const uint32_t end = Load32(played + 188);
        Store32(played + 184, Load32(state + 168) + Load32(played + 184) + 1);
        Store32(played + 188, Load32(state + 168) + end + 1);
    }
    const int32_t begin = int32_t(Load32(played + 184)), end = int32_t(Load32(played + 188));
    const bool louder = begin < end;
    // How much of the time is over, 0 to 1?
    const int32_t later = begin > end ? begin : end;
    ctx.f1.f64 = ToReal(uint32_t(begin) - uint32_t(later));
    ctx.f2.f64 = ToReal(uint32_t(end) - uint32_t(later));
    ctx.f3.f64 = ToReal(Load32(state + 168) - uint32_t(later));
    ctx.r6.u64 = louder ? 1 : 0;  // the 4th place: floats take one each too
    Call(ctx, base, real_inverse_interpolate_clamped);
    const double part = ctx.f1.f64;

    // From where to where, in decibels; in between it goes by real loudness, so change both
    const uint32_t from = louder ? played + 180 : kSilence, to = louder ? kSilence - 4 : played + 180;
    const double fromDecibels = Real(from), toDecibels = Real(to);
    const int32_t shape = Byte(played + 178);
    double loudness = 0;
    if (uint32_t(shape) >= 3)
        // Unknown: silent
        return Call(ctx, base, decibels_clamp, 0u);
    auto toLoudness = [&](double decibels) {
        ctx.f1.f64 = Single(decibels * Real(0x820009BC));
        Call(ctx, base, game_exp);
        return Single(ctx.f1.f64);
    };
    const double first = toLoudness(fromDecibels), last = toLoudness(toDecibels), one = Real(kOne);
    const double way = Single(last - first);
    if (shape == 0)
        loudness = Single(way * part + first);
    else
    {
        // The square root goes fast first; from the other side it goes slowly first
        const bool grows = first < last;
        double curve;
        if (shape == 1)
            curve = Single(std::sqrt(grows ? part : Single(one - part)));
        else
            curve = Single(one - Single(std::sqrt(grows ? Single(one - part) : part)));
        loudness = Single(way * curve + first);
    }
    ctx.f1.f64 = loudness;
    const uint32_t decibels = Call(ctx, base, gain_to_decibels);
    return Call(ctx, base, decibels_clamp, decibels);
})

// Gives points to the places where an AI character could stand to shoot: which one is the best?
//   In:  r4 what matters: +20, +24 how close, +93, +1984 a direction {x, y, z} to prefer, +2000 how far to the side; r5 how many
//        places; r6 the places, 136 bytes each: +0 the place, +12 position, +24 distance, +64 direction, +76 in use, +77 too far
//        to the side, +88 and +92 points, +96
//   Out: nothing
// (name unconfirmed)
H3_REPLACE_INT(8255F920, firing_positions_score, {
    const uint32_t given = ctx.r3.u32, wishes = ctx.r4.u32, places = ctx.r6.u32;
    const int32_t count = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    // Runs a step for each place that is still in use
    auto each = [&](auto step) {
        for (int32_t i = 0; i < count; ++i)
            if (const uint32_t place = places + uint32_t(i) * 136; Load8(place + 76) != 0)
                step(place);
    };

    // The closer the better, up to a distance
    if (Real(wishes + 24) > zero)
        each([&](uint32_t place) {
            double points = Single(Single(one - Single(Real(place + 24) / Real(wishes + 24))) * Real(0x82026480));
            StoreFloat(place + 88, Single(Real(place + 88) + (points > zero ? points : zero)));
        });

    // How far is each to the side? The place itself says in which direction it looks
    if (Load8(wishes + 2000) != 0)
        each([&](uint32_t place) {
            const double angle = Real(Load32(place) + 36);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_sine);
            const double first = Single(ctx.f1.f64);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_cosine);
            const double second = Single(ctx.f1.f64);
            double side = Single(Real(place + 64) * second + Single(Real(place + 72) * zero));
            side = Single(Real(place + 68) * first + side);
            if (!(side > Real(wishes + 2004)))
                return;
            // Too far: not at all, or only a note
            Store8(place + 77, 1);
            if (Load8(wishes + 20) == 0)
                Store8(place + 76, 0);
        });

    // The further in one direction the better (or the worse, +1985)
    if (Load8(wishes + 1984) != 0)
    {
        auto along = [&](uint32_t place) {
            double sum = Single(Real(place + 20) * Real(wishes + 1996) + Single(Real(place + 12) * Real(wishes + 1988)));
            return Single(Real(wishes + 1992) * Real(place + 16) + sum);
        };
        // From where to where do the places go?
        const double largest = Real(kLargest);
        double least = largest, most = Real(0x82022024);
        bool any = false;
        each([&](uint32_t place) {
            const double value = along(place);
            if (value < least)
                least = value;
            if (value > most)
                most = value;
            any = true;
        });
        const double range = Single(most - least);
        if (any && range > Real(0x8203385C) && range < largest)
            each([&](uint32_t place) {
                double part = ClampToUnit(Single(Single(along(place) - least) / range));
                if (Load8(wishes + 1985) == 0)
                    part = Single(one - part);
                StoreFloat(place + 88, Single(part * Real(0x8202B100) + Real(place + 88)));
            });
    }

    // Fewer points for places without something (+96)
    if (Load8(wishes + 93) != 0)
        each([&](uint32_t place) {
            if (Load8(place + 96) == 0)
                StoreFloat(place + 92, Single(Real(place + 92) - Real(0x82024264)));
        });
    return given;
})

// Lets an AI character choose what to do next in a fight, and wait when too many of its friends run ahead already.
//   In:  r3 character; r4 which part of its behavior (16 bits); r5 passed on
//   Out: r3 what was chosen, or -1
// (name from the game's own list of behaviors: "engage")
H3_REPLACE_INT(82532F40, behavior_engage_decide, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    const int32_t slot = int16_t(ctx.r4.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t chosen = Call(ctx, base, actor_behavior_choose_child, handle, ctx.r4.u32, ctx.r5.u32);
    // It has something to do, and sees its target: the wait is over
    if (int16_t(chosen) != -1 && Load32(actor + 1196) != kNone)
    {
        const int32_t seen = Byte(TlsElement(ctx, kProps, Load32(actor + 1196), 60) + 28);
        if (seen == 1 || seen == 2)
            Store16(actor + 1064, 0);
    }
    Call(ctx, base, actor_update_steady_fire_flag, handle);
    // Bit 3: this kind never holds back
    const uint32_t habits = Call(ctx, base, actor_get_engage_properties, handle);
    if (habits != 0 && (Load32(habits) & 8) != 0)
    {
        Store8(actor + 1630, 1);
        return chosen;
    }
    // The state of this part of its behavior; +36 = holds back
    const uint32_t state = slot >= 0 && slot < 8 ? actor + 116 + uint32_t(Short(actor + 628 + uint32_t(slot) * 2)) : 0;
    const uint32_t squad = Load32(actor + 108), target = Load32(actor + 1196);
    // Only on foot, in a squad and with a target
    const bool can = (Load32(actor + 1720) & 1) == 0 && squad != kNone && Load8(actor + 825) == 0 &&
                     Load32(actor + 904) == kNone && target != kNone;
    if (!can)
        Store8(state + 36, 0);
    else if (Load8(actor + 60) != 0)
    {
        const uint32_t place = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, target, 60));
        const bool holds = Load8(state + 36) != 0;
        // The direction to the target. Whoever holds back does so until it is closer than usual
        constexpr uint32_t kMuch = 0x820242D8;
        const double close = Real(holds ? kMuch : 0x82022C0C);
        GuestFrame frame(ctx, base, 128);
        const uint32_t direction = frame.Address(0);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(direction + i, Single(Real(place + 4 + i) - Real(actor + 856 + i)));
        Call(ctx, base, vector3d_normalize, direction);
        if (!(ctx.f1.f64 > close))
            Store8(state + 36, 0);
        else
        {
            // Of all friends nearby that run towards something (behavior 25), how far is the first one ahead?
            const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
            double ahead = Real(0x82058980);
            bool any = false;
            uint32_t next = Load32(TlsElement(ctx, kActorSquads, squad, 264) + 32);
            while (next != kNone)
            {
                const uint32_t friendHandle = next, other = Actor(ctx, friendHandle);
                next = Load32(other + 112);
                if (other == actor || Load32(other + 904) != kNone)
                    continue;
                if (int16_t(Call(ctx, base, actor_find_behavior_depth, friendHandle, 25u)) == -1)
                    continue;
                double dx = Single(Real(other + 856) - Real(actor + 856)), dy = Single(Real(other + 860) - Real(actor + 860));
                double dz = Single(Real(other + 864) - Real(actor + 864));
                if (!(Single(dx * dx + Single(dz * dz + Single(dy * dy))) < Real(0x82024440)))
                    continue;
                any = true;
                double along = Single(dx * x + Single(dz * z + Single(dy * y)));
                if (along > ahead)
                    ahead = along;
            }
            // Hold back when none is far enough ahead; keep holding back until one is
            if (any && (holds ? !(ahead < Real(kMuch)) : !(ahead > Real(0x820009E0))))
                Store8(state + 36, 1);
        }
    }
    Store8(actor + 1628, Load8(state + 36) | Load8(actor + 1628));
    return chosen;
})

// A box in the level that pushes away what is in it. In which direction does it push a point, and how strongly?
//   In:  r3 settings: +8 which box, +10 bits, +12 how far inside the push is strongest; r4 the point, which is moved out when
//        bit 1 is set; r5 where to put how strongly; r6 the direction; r7 whether it also pushes up and down; r8 where to put
//        whether the point was moved
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820D3998, box_push_away, {
    const uint32_t settings = ctx.r3.u32, point = ctx.r4.u32, strengthOut = ctx.r5.u32, direction = ctx.r6.u32;
    const uint32_t movedOut = ctx.r8.u32, level = Load32(kScenario);
    // Two directions of the box, or three
    const uint32_t axes = (ctx.r7.u32 & 0xFF) != 0 ? 2 : 3;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    const bool moves = (Load16(settings + 10) >> 1 & 1) != 0;
    // Nothing yet
    StoreFloat(strengthOut, zero);
    Store8(movedOut, 0);
    Copy(direction, kZeroVector, 12);
    double reach = Real(settings + 12);
    if (!(reach > zero))
        reach = one;
    // Which box of the level (68 bytes each)?
    const int32_t index = Short(settings + 8);
    if (index < 0 || index >= int32_t(Load32(level + 608)))
        return settings;
    GuestFrame frame(ctx, base, 160);  // where the box is: +0 scale, +4 its three directions, +40 its corner
    const uint32_t place = frame.Address(0);
    uint32_t result = Call(ctx, base, attachment_get_world_matrix, Load32(level + 612) + uint32_t(index) * 68, place);
    if (!True(result))
        return result;
    // How large is it in each direction?
    const uint32_t sizes = Load32(level + 612) + uint32_t(Short(settings + 8)) * 68 + 48;
    const double x = Single(Real(point) - Real(place + 40)), y = Single(Real(point + 4) - Real(place + 44));
    const double z = Single(Real(point + 8) - Real(place + 48)), full = Real(0x820242D4);
    double strongest = zero;
    for (uint32_t i = 0; i < axes; ++i)
    {
        const uint32_t axis = place + 4 + i * 12;
        const double along = Single(Real(axis) * x + Single(Real(axis + 8) * z + Single(Real(axis + 4) * y)));
        // Near the first side?
        if (!(along > reach))
        {
            const double push = Single(PushPart(Single(reach - along), reach) * full);
            MoveAlong(direction, axis, push);
            if (push > strongest)
                strongest = push;
            if (moves && along < zero)
            {
                Store8(movedOut, 1);
                MoveAlong(point, axis, -along);
            }
        }
        // Near the opposite side?
        const double size = Real(sizes + i * 4);
        if (along < Single(size - reach))
            continue;
        const double push = Single(Single(one - PushPart(Single(size - along), reach)) * full);
        MoveAlong(direction, axis, -push);
        if (push > strongest)
            strongest = push;
        if (!moves || !(along > Real(sizes + i * 4)))
            continue;
        const double back = Single(Real(sizes + i * 4) - along);
        Store8(movedOut, 1);
        MoveAlong(point, axis, back);
    }
    result = Call(ctx, base, vector3d_normalize, direction);
    StoreFloat(strengthOut, strongest);
    return result;
})

// Gives one of the numbers that a flying or driving object's animations and sounds can follow, as a part of its most.
//   In:  r3 how fast it turns or moves in three directions; r4 object; r5 which number: 14 how fast it moves, 555, 556 one of the
//        directions, 558 the fastest of all; r6 where to put it, 0 to 1
//   Out: r3 = 1 when there is such a number
// (name unconfirmed)
H3_REPLACE_INT(820EEB00, object_get_motion_part, {
    const uint32_t speeds = ctx.r3.u32, object = ctx.r4.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The most that the object's tag allows, for each direction a pair of numbers
    const uint32_t limits = Load32(TagData(Load32(Data(ctx, object))) + 812);
    uint32_t found = 1;
    // A number as a part of its most, unless that is almost nothing
    auto partOf = [&](uint32_t speed, uint32_t limit) {
        if (Real(limit) > Real(kAlmostNothing))
            StoreFloat(out, Single(Real(speed) / Real(limit)));
    };
    switch (int32_t(ctx.r5.u32))
    {
    case 14:
    {
        GuestFrame frame(ctx, base, 64);
        const uint32_t velocity = frame.Address(0);
        Call(ctx, base, object_get_relative_velocities, object, 0u, velocity, 0u, 0u);
        // How fast it goes, whatever the direction, times a fixed number
        const double x = Real(velocity), y = Real(velocity + 4), z = Real(velocity + 8);
        const double speed = Single(std::sqrt(Single(z * z + Single(y * y + Single(x * x)))));
        StoreFloat(out, Single(speed * Real(0x82000AD0)));
        break;
    }
    case names::kThrust:
        partOf(speeds, limits);
        break;
    case names::kHover:
        partOf(speeds + 8, limits + 32);
        break;
    case names::kEngineRpm:
    {
        // The largest of all limits, and the largest of all speeds
        double most = LargerSize(LargerSize(Real(limits + 16), Real(limits + 20)), LargerSize(Real(limits), Real(limits + 4)));
        most = LargerSize(LargerSize(Real(limits + 32), Real(limits + 36)), most);
        if (most > Real(0x8203AA78))
            StoreFloat(out, Single(LargerSize(Real(speeds), LargerSize(Real(speeds + 4), Real(speeds + 8))) / most));
        break;
    }
    default:
        found = 0;
    }
    // Never less than 0 or more than 1
    StoreFloat(out, ClampToUnit(Real(out)));
    return found;
})

// Notes that something in a cache is used now, and asks for it to be loaded if it isn't there.
//   In:  r3 the user of the cache: +8 its entries (8 bytes each), +60 one bit for each that was used, +68 the cache, +93 switched
//        on, +96; r4 which entry; r5 1 = the one in the second half; r6 where the list of used ones of the other half is; r7
//        passed on; r8 a byte: may anything be loaded now? It is set to 0 when that is no longer so
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82140DE8, cache_entry_use, {
    const uint32_t user = ctx.r3.u32, given = ctx.r4.u32, others = ctx.r6.u32, passed = ctx.r7.u32, mayLoad = ctx.r8.u32;
    uint32_t result = user;
    const uint32_t enabled = Load8(user + 93);
    if (enabled == 0)
        return result;
    // A handle has the entry's number below, and above it the same turned around, so that a wrong one is noticed
    const bool upper = ctx.r5.u32 == 1;
    uint32_t check = ~(given >> 16) & 0xFFFF;
    check = upper ? check | 0x8000 : check & 0x7FFF;
    const uint32_t handle = check << 16 | (((given << 1) & 0x1FFFE) + (upper ? 0 : 1));
    const uint32_t entries = Load32(user + 8);
    result = Call(ctx, base, datum_try_and_get, entries, handle);
    if (result == 0)
        return 0;
    const uint32_t index = handle & 0xFFFF, entry = Load32(entries + 68) + index * 8;
    const uint32_t opposite = 0x80000000 | ((~(handle >> 16) & 0x7FFF) << 16) | (handle >> 1 & 0x7FFF);
    // Describe it for the functions that are called
    GuestFrame frame(ctx, base, 96);
    const uint32_t use = frame.Address(0);
    Store8(use + 9, enabled);
    Store32(use, handle);
    Store32(use + 20, Load32(user + 76));
    Store32(use + 12, user + 80);
    Store8(use + 8, handle >> 31);
    Store32(use + 16, entry);
    Store32(use + 4, opposite);
    // Bit 5: in use at all
    const uint32_t bits = Load8(entry + 2);
    if ((bits & 0x20) == 0)
        return result;
    // The block that holds its content (20 bytes): not loaded yet when its state is 0 or 1 and nothing says that it stays away
    // (bit 1)
    auto notLoaded = [&]() {
        const uint32_t blocks = Load32(Load32(Load32(user + 68)));
        const uint32_t block = Element(blocks, Load32(entry + 4), 20);
        return Load8(block + 3) <= 1 && (Load8(block + 2) & 2) == 0;
    };
    // Bits 1 and 2: it needs that content
    bool ask = (bits & 6) != 0 && (Load8(entry + 3) == 0 || notLoaded()) && Load8(mayLoad) != 0;
    if (ask && Load8(user + 96) != 0)
    {
        // Is there still room?
        const uint32_t queue = Load32(Load32(Load32(user + 68)) + 24);
        ask = int32_t(Load32(queue + 60)) < int32_t(Load32(queue + 32));
    }
    if (ask)
    {
        if (Load8(entry + 3) == 0)
            Store8(entry + 3, 1);
        result = Call(ctx, base, cache_block_request, Load32(Load32(user + 68)), Load32(entry + 4), passed);
        // Nothing more now if that one is still not there
        Store8(mayLoad, notLoaded() ? 0 : 1);
    }
    // Is it there and good? Then note that it was used, here and in the other half
    result = Call(ctx, base, record_flags_predicate, use);
    if (True(result))
    {
        SetBit(Load32(user + 60), index, true);
        SetBit(Load32(Load32(others) + 36), opposite & 0xFFFF, true);
    }
    const uint32_t id = Load32(entry + 4), cache = Load32(Load32(user + 68));
    if (id == kNone)
        return result;
    // Remember when its content was used last
    const uint32_t block = Element(Load32(cache), id, 20);
    const int32_t kind = Short(block + 6);
    if ((kind == 1 || kind == 3) && Load32(block + 16) != 0 && Load8(block + 3) >= 3)
    {
        const uint32_t clock = Load32(cache + 12);
        Store32(Element(Load32(clock + 112), id, 24) + 20, Load32(clock + 68));
    }
    return result;
})

// Works out the space that a light or a picture is thrown into, such as that of a flashlight: a cone or a box.
//   In:  r3 position; r4 where it points to; r5 the direction in which it looks; r6 up; r8 the picture's tag, or -1; r9 settings
//        and results: +0 kind (0 a ball), +4 first distance, +8 size, +12 angle, +16, +20 last distance, +24 .. the results; f1
//        scale
//   Out: nothing
// (name unconfirmed)
H3_REPLACE_INT(8217C6B0, projected_light_describe, {
    const uint32_t position = ctx.r3.u32, aim = ctx.r4.u32, looks = ctx.r5.u32, up = ctx.r6.u32, tag = ctx.r8.u32;
    const uint32_t light = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double scale = ctx.f1.f64, half = Real(kHalf), zero = Real(kZero), one = Real(kOne);
    const uint32_t cone = light + 56;
    if (int16_t(Load32(light)) == 0)
    {
        // A ball: only its sizes, and the larger one of them
        StoreFloat(light + 60, Single(Real(light + 4) * scale));
        StoreFloat(light + 64, Single(Real(light + 8) * scale));
        const double first = Real(light + 60), second = Real(light + 64);
        StoreFloat(light + 68, first > second ? first : second);
    }
    else
    {
        // From the position to where it points, and how much of that is straight ahead
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(cone + 4 + i, Single(Real(aim + i) - Real(position + i)));
        double ahead = Single(Real(cone + 8) * Real(looks + 4));
        ahead = Single(Real(cone + 12) * Real(looks + 8) + ahead);
        ahead = Single(Real(cone + 4) * Real(looks) + ahead);
        StoreFloat(cone + 16, ahead);
        if (std::fabs(ahead) < Real(kAlmostNothing) || ahead < zero)
        {
            // To the side or backwards: take the direction in which it looks
            Copy(cone + 4, looks, 12);
            StoreFloat(cone + 16, one);
        }
        // Make it as long as one step straight ahead
        const double step = Single(one / Real(cone + 16));
        for (uint32_t i = 4; i <= 12; i += 4)
            StoreFloat(cone + i, Single(Real(cone + i) * step));
        // The size to the side. A picture that isn't a square makes the other one longer or shorter
        double size = Real(light + 8);
        if (tag != kNone)
        {
            const uint32_t picture = Load32(TagData(tag) + 100);
            size = Single(Single(Single(double(Short(picture + 6))) / Single(double(Short(picture + 4)))) * size);
        }
        StoreFloat(cone + 28, size);
        // The angle can't be nothing, nor half a turn. How much wider does it get with each step?
        const double least = Real(0x82000AC4), most = Real(0x820587CC);
        double angle = Real(light + 12);
        if (!(angle > least))
            angle = least;
        else if (!(angle < most))
            angle = most;
        ctx.f1.f64 = Single(angle * half);
        Call(ctx, base, game_tan);
        const double widens = Single(ctx.f1.f64);
        size = Real(cone + 28);
        StoreFloat(cone + 20, widens);
        StoreFloat(cone + 24, Single(size * widens));
        // How large is it at the beginning, and at the end?
        StoreFloat(cone + 32, Real(light + 4));
        StoreFloat(cone + 36, Single(size * Real(light + 4)));
        StoreFloat(cone + 44, Single(Real(light + 20) * scale));
        StoreFloat(cone + 40, Single(Real(light + 16) * scale));
        const double far = Real(cone + 44);
        StoreFloat(cone + 48, Single(Real(cone + 20) * far + Real(cone + 32)));
        StoreFloat(cone + 52, Single(Real(cone + 24) * far + Real(cone + 36)));
        // And where is the end?
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(cone + 56 + i, Single(Real(cone + 4 + i) * far + Real(position + i)));
    }
    // The direction to the side stands on both others
    const double lx = Real(looks), ly = Real(looks + 4), lz = Real(looks + 8), ux = Real(up), uy = Real(up + 4), uz = Real(up + 8);
    StoreFloat(light + 36, Single(uy * lx - Single(ux * ly)));
    StoreFloat(light + 28, Single(uz * ly - Single(lz * uy)));
    StoreFloat(light + 32, Single(lz * ux - Single(uz * lx)));
    StoreFloat(light + 40, zero);
    Copy(light + 44, position, 12);
    if (Load32(light) == 1 && Real(cone + 20) > Real(kAlmostNothing))
    {
        // A cone: put its tip so far back that it has the first size at the position
        const double back = Single(Single(Real(light + 4) / Real(cone + 20)) * half);
        StoreFloat(light + 40, back);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(light + 44 + i, Single(Real(cone + 4 + i) * -back + Real(position + i)));
    }
    Store8(light + 24, 1);
    return position;
})

// Prepares the message that starts a sound around a listener (such as wind or birds), or at a place of its own.
//   In:  r3 the sound that plays again and again: +16 its tag, +28 how much louder, +32; r4 which source (292 bytes each); r5
//        the message
//   Out: r3 = 1 when there is something to start
// (name unconfirmed)
H3_REPLACE_INT(821F9748, looping_sound_make_start_message, {
    const uint32_t looping = ctx.r3.u32, handle = ctx.r4.u32, message = ctx.r5.u32, sound = message + 12;
    const uint32_t source = Element(Load32(kLoopingSoundTable), handle, 292);
    ppc::FlushModeOff flushModeOff(ctx);
    // Begin with what the source says about its sound
    Call(ctx, base, memory_copy, sound, source + 16, 76u);
    const uint32_t tag = TagData(Load32(looping + 16));
    Store8(sound + 2, 0);
    StoreFloat(sound + 8, Single(Real(looping + 28) + Real(sound + 8)));
    // What kind of class does it have?
    const uint32_t classes = Load32(Load32(kSoundTags) + 4);
    Store32(message + 8, 16);
    Store32(message + 4, Load8(classes + uint32_t(Short(tag + 4)) * 3 + 1) == 0 ? 2 : 0);

    GuestFrame frame(ctx, base, 96);  // where it is: three floats and one more number
    const uint32_t place = frame.Address(0);
    constexpr uint32_t kNoPlace = 0x8203AAA8, kPlaceName = 0x82036114;
    uint32_t starts = 0;
    if ((Load8(source + 19) & 0xF0) == 16)
    {
        // It has a place already
        starts = 1;
        Store8(sound + 3, 0x10 | (Load8(sound + 3) & 0xF));
        Call(ctx, base, cone_random_velocity, looping, place);
        Store32(place + 12, Load32(looping + 32));
        Call(ctx, base, sound_source_from_sound, handle, Load32(looping + 16), place, sound);
        Store32(message + 88, handle);
        Store32(message, 47);
        Store32(message + 96, kPlaceName);
        Copy(message + 100, place, 16);
        Store16(message + 148, 16);
    }
    else if (const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals); Short(players + 180) > 0)
    {
        // Choose one of the players at this console by chance: begin at the first one, and go on that many times
        int32_t steps = int16_t(NextRandomBelow(h3::hooks::LocalRandomSeedAddress(), Short(players + 180)));
        uint32_t player = kNone;
        for (uint32_t i = 0; i < 4 && player == kNone; ++i)
            if (Load32(players + 184 + i * 4) != kNone)
                player = i;
        for (; steps > 0; --steps)
            player = Call(ctx, base, user_next_with_player, player);
        const uint32_t listener = Load32(kSoundSystem) + player * 80 + 172;
        if (Load8(listener + 10) != 0)
        {
            starts = 1;
            Store8(sound + 3, 0x10 | (Load8(sound + 3) & 0xF));
            // A place near that listener
            Call(ctx, base, cone_random_velocity, looping, place);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(sound + 12 + i, Single(Real(listener + 52 + i) + Real(place + i)));
            Copy(place, sound + 12, 12);
            Store32(place + 12, Load32(looping + 32));
            Call(ctx, base, sound_source_from_sound, handle, Load32(looping + 16), place, sound);
            // It doesn't move and points nowhere
            Copy(sound + 52, listener + 4, 4);
            Copy(sound + 24, kNoPlace, 16);
            Copy(sound + 40, kNoPlace - 24, 12);
            Store32(message, 2095);
            Store32(message + 88, handle);
            Store32(message + 96, kPlaceName);
            Copy(message + 100, place, 16);
            Store16(message + 148, 16);
        }
    }
    // Bit 7: it belongs to a sound that plays again and again. The lower half of a byte becomes the same as the upper one
    Store16(sound, Load16(sound) | 0x80);
    const uint32_t kinds = Load8(sound + 3);
    Store8(sound + 3, (kinds & 0xF0) | kinds >> 4);
    return starts;
})

// Chooses one of several things by chance, such as what a character says.
//   In:  r3 state: +24 one bit for each that is possible, +26 those that came already; r4 the things: +10 bits (4 = don't repeat
//        until all have come), +16 how many, +20 the list, 36 bytes each: +28 how likely
//   Out: r3 which one, or -1
// (name unconfirmed)
H3_REPLACE_INT(8255B280, choice_pick_by_chance, {
    const uint32_t state = ctx.r3.u32, things = ctx.r4.u32, seed = TlsSlot(ctx, kRandomSeed);
    const int32_t count = int32_t(Load32(things + 16)), possible = Short(state + 24);
    if (count <= 0 || possible <= 0)
        return kNone;
    // Takes one of those that are allowed, all equally likely; -1 when there is none
    auto pick = [&](auto allowed) {
        int32_t number = 0;
        for (int32_t i = 0; i < count; ++i)
            number += allowed(i) ? 1 : 0;
        number = int16_t(number);
        if (number <= 0)
            return int32_t(-1);
        int32_t left = int16_t(NextRandomBelow(seed, number));
        for (int32_t i = 0; i < count; ++i)
            if (allowed(i) && left-- == 0)
                return i;
        return int32_t(-1);
    };
    auto isPossible = [&](int32_t i) { return (ShiftBit(uint32_t(i)) & uint32_t(possible)) != 0; };
    if ((Load16(things + 10) & 0x10) != 0)
    {
        // One that hasn't come yet. When all have, forget that and try again
        for (uint32_t attempt = 0; attempt < 2; ++attempt)
        {
            const uint32_t came = uint32_t(Short(state + 26));
            const int32_t chosen = pick([&](int32_t i) { return isPossible(i) && (came & ShiftBit(uint32_t(i))) == 0; });
            if (chosen != -1)
                return uint32_t(chosen);
            Store16(state + 26, 0);
        }
        return kNone;
    }
    // By how likely each is
    ppc::FlushModeOff flushModeOff(ctx);
    auto weight = [&](int32_t i) { return Real(Load32(things + 20) + uint32_t(i) * 36 + 28); };
    double sum = Real(kZero);
    for (int32_t i = 0; i < count; ++i)
        if (isPossible(i))
            sum = Single(weight(i) + sum);
    // Nothing says how likely: all the same
    if (!(sum > Real(kZero)))
        return uint32_t(pick(isPossible));
    // A point on a line where each has a piece as long as it is likely
    const double point = Single(NextRandomUnit(seed) * sum);
    double end = Real(kZero);
    for (int32_t i = 0; i < count; ++i)
        if (isPossible(i))
        {
            end = Single(weight(i) + end);
            if (!(point > end))
                return uint32_t(i);
        }
    return kNone;
})
