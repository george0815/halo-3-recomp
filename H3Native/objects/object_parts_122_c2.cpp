// More small functions from many places: what a player presses, firing points, animations, downloaded levels, sounds, saved
// games, signing in, scripts, falling, carrying things, broken glass.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208A6F0, user_texts_update);
H3_GAME_FUNCTION(8208AD68, online_need_get_state);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AB6C8, hs_reference_get_address);
H3_GAME_FUNCTION(820ABA10, script_value_convert);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820B70F0, actor_task_evaluate);
H3_GAME_FUNCTION(820D2AA8, actor_choose_next_step);
H3_GAME_FUNCTION(820D6D80, animations_step);
H3_GAME_FUNCTION(820DA3D8, object_follow_early_mover);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820ED738, object_play_animation);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820F82A8, quaternion_from_vectors);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820FAA18, sound_data_request);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FE1F0, quaternion_multiply);
H3_GAME_FUNCTION(8211A2E8, interpolator_start);
H3_GAME_FUNCTION(82137AA8, recording_use_ended);
H3_GAME_FUNCTION(82139880, sound_set_listeners);
H3_GAME_FUNCTION(82139A40, sound_set_surroundings);
H3_GAME_FUNCTION(8213D6D0, voice_add_sound_piece);
H3_GAME_FUNCTION(8213F958, visibility_region_collect);
H3_GAME_FUNCTION(821F6C58, random_seed_make);
H3_GAME_FUNCTION(821F7968, looping_sound_find);
H3_GAME_FUNCTION(821FC7D0, sound_flag_5_applies_to_object);
H3_GAME_FUNCTION(821FCA20, sound_source_initialize);
H3_GAME_FUNCTION(821FCB08, sound_start_tracked);
H3_GAME_FUNCTION(821FCBD8, sound_source_find_output_user);
H3_GAME_FUNCTION(821FCD08, sound_play_at_side);
H3_GAME_FUNCTION(821FCE88, sound_play_of_weapon);
H3_GAME_FUNCTION(8220E4E8, shared_queue_clear);
H3_GAME_FUNCTION(8225A7D0, physics_wake_objects_in_box);
H3_GAME_FUNCTION(8228E7A8, animation_find);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(82320948, main_thread_heap3_mapped_unlocked);
H3_GAME_FUNCTION(82353DB8, animation_advance);
H3_GAME_FUNCTION(8236E968, biped_crouch_step_get);
H3_GAME_FUNCTION(82473B48, first_person_weapon_find);
H3_GAME_FUNCTION(8247E968, user_apply_controls);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824A3FC0, marketplace_go_to_step);
H3_GAME_FUNCTION(824A5158, player_profile_begin_reading);
H3_GAME_FUNCTION(824A52A8, profile_storage_begin_writing);
H3_GAME_FUNCTION(824FCD58, command_script_ask_orders);
H3_GAME_FUNCTION(825484D8, actor_command_script_is_done);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }
    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The havok component (144 bytes) of an object (+160) in 0x828C425C's array.
    uint32_t HavokBody(uint32_t data)
    {
        return Element(Load32(kPhysicsBodies), Load32(data + 160), 144);  // the physics bodies, 144 bytes each
    }
}

// Packs what a player does (jump, shoot, crouch...) for a saved film: each flag gets another place.
//   In:  r3 the flags, in the upper half of the 64 bits
//   Out: r3 = the film's bits
// (name unconfirmed)
H3_REPLACE_INT(8209EFA0, unit_control_flags_pack, {
    // The original leaves its argument on the stack
    Store64(ctx.r1.u32 + 16, ctx.r3.u64);
    uint32_t flags = uint32_t(ctx.r3.u64 >> 32), result = ((flags >> 7) & 2) | 1;
    // From which bit, to which flag
    constexpr uint32_t kMoves[][2] = {{6, 4}, {7, 8}, {18, 16}, {9, 32}, {10, 64}, {19, 128}, {20, 256}, {21, 1024}};
    for (const uint32_t* move : kMoves)
    {
        if (((flags >> move[0]) & 1) != 0)
            result |= move[1];
    }
    return result;
})

// Lets an actor choose what to do next: what a script commands, or what its own list of behaviors says.
//   In:  r3 actor {+1352 to +1357 the present ones, +2692 command script}; r4 kind; r5 where to put details
//   Out: r3 = the behavior, or -1
// (name from the game's own list of behaviors: "activity")
H3_REPLACE_INT(820B6570, behavior_activity_decide, {
    uint32_t handle = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32, actor = Actor(ctx, handle);
    // Fill in what is known
    Store8(out + 12, 5);
    Store8(out + 13, 9);
    Store16(out + 16, Load16(actor + 1352));
    Store16(out + 18, Load16(actor + 1354));
    uint32_t squad = Load32(actor + 2692), point = 0xFFFE;
    Store8(actor + 1625, 1);
    GuestFrame frame(ctx, base, 80);
    // A script comes first
    if (squad != kNone && True(Call(ctx, base, actor_command_script_is_done, handle)))
    {
        Call(ctx, base, actor_task_evaluate, handle, Load32(actor + 2692), frame.Address(0), out);
        uint32_t found = Load16(frame.Address(0));
        if (found != 2)
            point = found;
    }
    // 0xFFFE (-2) means "go on", so ask its own list then
    if (point != 0xFFFE)
        return point;
    uint32_t result = Call(ctx, base, actor_choose_next_step, handle, kind, out);
    if (int16_t(result) != -1)
        return result;
    actor = Actor(ctx, handle);
    // There is nothing to do: forget the present ones
    for (uint32_t i = 1352; i < 1358; i += 2)
        Store16(actor + i, 0xFFFF);
    return result;
})

// Begins to mix an object's present pose into the next animation, so that it doesn't jump.
//   In:  r3 animation state {+104 how far, +108 end, +114 flags}; r5 how many bones; r6 where to keep the pose; r7
//        the pose; f1 seconds
//   Out: r3 = 1, or 0 when it isn't needed
// (name unconfirmed)
H3_REPLACE_INT(82120F60, animation_begin_interpolation, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t state = ctx.r3.u32 + 104, count = ctx.r5.u32, to = ctx.r6.u32, from = ctx.r7.u32;
    const double time = ctx.f1.f64, none = Real(0x8202251C);  // 0.0
    if (int32_t(count) <= 0 || !(time > none))
        return 0;
    double end = Real(state + 4);
    uint32_t flags = Load16(state + 10);
    // One is running that takes longer: leave it alone
    if (end != none && (flags & 2) == 0)
    {
        // With flag 1 the time counts up to the end, without it down to 0
        double left = (flags & 1) != 0 ? Single(end - Real(state)) : Real(state);
        if (left > time)
            return 0;
    }
    StoreFloat(state, none);
    StoreFloat(state + 4, none);
    Store16(state + 10, 0);
    // Keep the pose: 32 bytes for each bone (<< 5 multiplies by 32)
    Call(ctx, base, memory_copy_fast, to, from, count << 5);
    ctx.f1.f64 = time;
    Call(ctx, base, interpolator_start, state, 1u);
    return 1;
})

// Finds which level comes after another one in a downloaded campaign.
//   In:  r3 the campaign's id; r4 the level
//   Out: r3 = the next level, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820845A8, content_list_find_part, {
    uint32_t id = ctx.r3.u32, part = ctx.r4.u32, result = kNone;
    // The list isn't ready
    if (Load8(kCampaigns + 1794) == 0 || id == kNone || part == kNone)
        return kNone;
    // Lock number 22, so that no other thread changes the list
    Call(ctx, base, lock_take, 22u);
    GuestFrame frame(ctx, base, 64);
    // Set up a cursor over the list on the stack
    uint32_t iterator = frame.Address(4), item;
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, Load32(kCampaigns));
    // Go through the list until there is one with this number
    while ((item = Call(ctx, base, data_iterator_next, iterator)) != 0 && Load32(item + 4) != id)
        ;
    if (item != 0)
    {
        // Found: at which of its 64 places is the part?
        uint32_t i = 0;
        while (i < 64 && Load32(item + 392 + i * 4) != part)
            ++i;
        // The last one has none after it
        if (i < 63)
            result = Load32(item + 396 + i * 4);
    }
    Call(ctx, base, lock_release, 22u);
    return result;
})

// Each tick of a piece of scenery: lets its animation go on.
//   In:  r3 object
//   Out: r3 = 1 when something moves, else 0
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820EC248, scenery_update, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), result = 0, block = Load16(data + 336);
    // It has animations
    if (block != 0xFFFF)
    {
        uint32_t state = data + uint32_t(int32_t(int16_t(block)));
        // 0x820EBB20 is called for each event (a footstep, a sound)
        Call(ctx, base, animations_step, state, 0x820EBB20u, object, 0u, 0u, 0u);
        if (True(Call(ctx, base, animation_state_keyframes_enabled, state)))
        {
            uint32_t animation = 0;
            if (Load16(state + 10) < 0x8000)
                animation = Call(ctx, base, animation_graph_get_animation, objects::RawTagAddress(Load32(state)), Load32(state + 8));
            // More than one frame: it moves, so keep the object awake
            if (Short(animation + 16) > 1)
            {
                Call(ctx, base, object_family_wake, object);
                result = 1;
            }
        }
    }
    if (((Load32(data + 172) >> 20) & 1) != 0 && ((Load32(data + 4) >> 8) & 1) != 0)
        Call(ctx, base, object_follow_early_mover, object);
    return result;
})

// Gives a voice (one of the sounds that can play at once) the next piece it will play.
//   In:  r3 voice; r4 sound; r5 which piece
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8213AE18, sound_voice_queue_permutation, {
    uint32_t sound = ctx.r4.u32, permutation = ctx.r5.u32, data = Load32(Load32(kSoundTags) + 152);
    uint32_t entry = data + (Load32(sound + 8) + uint32_t(int32_t(int16_t(permutation)))) * 20;
    uint32_t voice = Load32(kSoundChannels) + uint32_t(int32_t(int16_t(ctx.r3.u16))) * 36, waiting = Load32(voice + 32);
    // Another one was waiting: drop it
    if (waiting != 0)
    {
        Call(ctx, base, recording_use_ended, data + (Load32(waiting + 8) + uint32_t(Short(voice + 26))) * 20);
        Store16(voice + 26, 0xFFFF);
    }
    Call(ctx, base, voice_add_sound_piece, kSoundPlaces + uint32_t(Short(voice + 12)) * 32, entry);
    uint32_t result = Call(ctx, base, sound_data_request, kNone, entry, 2u);
    // It is busy: this one waits
    if (Load32(voice + 28) != 0)
    {
        Store32(voice + 32, sound);
        Store16(voice + 26, permutation);
        return result;
    }
    // It is free: this one plays now
    Store32(voice + 28, sound);
    Store16(voice + 24, permutation);
    StoreFloat(voice + 16, Real(0x8202251C));  // 0.0
    return result;
})

// Starts to write a saved game, when all is ready for it.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8213F858, saved_game_write_pending, {
    uint32_t state = Load32(kDataLoader), kind = Load32(kScenarioTagNumber);
    // Saving is off, or nothing is ready, or nobody wants to
    if (Load8(0x8272F782) == 0 || Load8(state + 0x2ADC9) == 0 || kind == kNone)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 16720);
    uint32_t message = frame.Address(16), header = frame.Address(0);
    // Fill in the record about it on the stack; 0x82000D30 is the C++ object's table of functions
    Store32(message + 4, kind);
    Store32(message + 20, 0);
    Store32(message + 8472, 0);
    Store32(message + 16668, 0);
    Store32(message, 0x82000D30);
    // Which console this is and when, as the game wrote it down at the start
    Store32(message + 8, Load32(kGameGlobalsTagNumber));
    Store32(message + 12, Load32(kZoneSet));
    Store8(message + 16, Load8(0x8319A40C));
    // Empty the first text
    Call(ctx, base, memory_fill, message + 24, 0u, 256u);
    Store32(header + 4, 0);
    Store32(header, state + 624);
    // Hand it to the thread that writes it
    uint32_t result = Call(ctx, base, visibility_region_collect, state + 0x2AD00, state + 624 != 0 ? header : 0u, message);
    Store8(0x8319A40C, 0);
    return result;
})

// Starts something a player at this console has asked for, such as signing in.
//   In:  r3 request {+0 flags, +4 and +8 results, +12 user}; r4 slot
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8208A590, user_request_start, {
    uint32_t request = ctx.r3.u32, slot = ctx.r4.u32, user = kConsoleUsers + Load32(request + 12) * 2512;
    // Signed in, but not online
    if (True(Call(ctx, base, user_is_signed_in, user)) && !True(Call(ctx, base, user_is_online_guest, user))
        && (Load32(request) & 0x100) == 0)
    {
        uint32_t flags = Load32(request);
        Store32(request + 4, 0);
        Store32(request + 8, 0);
        // The flags say which way
        if ((flags & 0x40) == 0)
        {
            Call(ctx, base, user_texts_update, request);
            if ((Load32(request) & 0x20) != 0)
                Call(ctx, base, profile_storage_begin_writing, slot, request);
        }
        else
            Call(ctx, base, player_profile_begin_reading, slot, request);
    }
    uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, user);
    // Signed in, or a guest (flag 4)
    if ((True(isSignedIn) || (Load16(user) & 4) != 0) && (Load32(request) & 0x80) != 0)
        return Call(ctx, base, user_apply_controls, request);
    return isSignedIn;
})

// Asks a script that commands an actor what the actor should do now.
//   In:  r3 actor {+24 swarm}; r4 the script's record; r5 where to put the behavior (2: nothing); r6 details
//   Out: r3 is what the last function left, or the actor
// (name unconfirmed)
H3_REPLACE_INT(820B70F0, actor_task_evaluate, {
    uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, out = ctx.r5.u32, context = ctx.r6.u32, result = actor;
    // As much of the stack as the original takes (144 bytes): something that is called reads there before it writes
    GuestFrame frame(ctx, base, 64);
    // It can command three things at once (moving, looking...), a swarm only one
    uint32_t tasks = TlsElement(ctx, tls::kCommandScripts, script, 392) + 36, count = Load32(Actor(ctx, actor) + 24) == kNone ? 3 : 1;
    Store32(0x8289785C, out);
    Store16(out, 2);
    Store32(0x828974CC, context);
    for (uint32_t i = 0; i < count; ++i)
    {
        uint32_t flags = tasks + i * 44 + 1;
        // It is new: start it
        if ((Load8(flags) & 1) != 0)
        {
            Call(ctx, base, command_script_ask_orders, actor, 1u << i, 0x824FCFB0u, script);
            Store8(flags, Load8(flags) & ~1u);
        }
        // Then let it go on
        result = Call(ctx, base, command_script_ask_orders, actor, 1u << i, 0x824FD0E8u, script);
    }
    return result;
})

// Turns an object's pose along when the object itself is turned, so that nothing jumps.
//   In:  r3 object; r4 the new direction; r5 the old one
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(820E66F8, object_rotate_nodes_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, to = ctx.r4.u32, from = ctx.r5.u32, i = 0;
    const double least = Real(0x8202490C);  // 0.0001
    // The two are almost the same: nothing to do
    while (i < 12 && std::fabs(Single(Real(to + i) - Real(from + i))) < least)
        i += 4;
    if (i == 12)
        return object;
    GuestFrame frame(ctx, base, 48);
    uint32_t rotation = frame.Address(0), data = Data(ctx, object);
    // The rotation between the two
    uint32_t result = Call(ctx, base, quaternion_from_vectors, rotation, from, to);
    uint32_t nodes = data + uint32_t(Short(data + 312));
    // The first bone carries all others. >> 5 divides by 32, the size of a bone
    if (int32_t(uint32_t(Short(data + 310)) >> 5) > 0)
        result = Call(ctx, base, quaternion_multiply, rotation, nodes, nodes);
    if (Load16(Data(ctx, object) + 312) == 0xFFFF)
        return result;
    // The same for the other copy of the pose
    nodes = data + uint32_t(Short(data + 308));
    if (int32_t(uint32_t(Short(data + 306)) >> 5) > 0)
        return Call(ctx, base, quaternion_multiply, rotation, nodes, nodes);
    return result;
})

// Plays a short sound at an object (an "impulse sound" plays once, without a loop).
//   In:  r3 object; r4 sound; r5 marker; r6 point; r7 direction
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820FD160, sound_play_impulse, {
    uint32_t owner = ctx.r3.u32, sound = ctx.r4.u32, marker = ctx.r5.u32, point = ctx.r6.u32, vector = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    uint32_t found = frame.Address(0), place = frame.Address(16);
    Store32(found, kNone);
    // Is it to be heard as the player's own sound?
    bool there = True(Call(ctx, base, sound_source_find_output_user, owner, sound, found));
    uint32_t player = Load32(found);
    if (!there && player != kNone && Call(ctx, base, first_person_weapon_find, player, owner) != kNone)
        return Call(ctx, base, sound_play_of_weapon, player, owner, sound);
    Store8(place + 1, 0);
    Call(ctx, base, sound_source_initialize, sound, owner, marker, point, vector, place);
    // Which set of volumes
    uint32_t scale = True(Call(ctx, base, sound_flag_5_applies_to_object, sound, owner)) ? 0x82035FCC : 0x82035FAC;
    // r8 is what sub_821FC7D0 left (the original never sets it again), r9 NONE, r10 0.
    // The registers have to be filled in by hand: the original passes one on that it never sets
    ctx.r3.u64 = owner;
    ctx.r4.u64 = sound;
    ctx.r5.u64 = 1;
    ctx.r6.u64 = place;
    ctx.r7.u64 = scale;
    ctx.r9.s64 = -1;
    ctx.r10.u64 = 0;
    Call(ctx, base, sound_start_tracked);
    return ctx.r3.u32;
})

// Plays an object's animation 124 on top of the others, from a certain frame.
//   In:  r3 state {+16 frame, +20 the animation}; r4 object; r6 bones; r7 channel; r8 1 to look the animation up
//        again
//   Out: r3 is what the last function left, or the state
// (name unconfirmed)
H3_REPLACE_INT(820ED628, object_start_overlay_animation, {
    uint32_t state = ctx.r3.u32, object = ctx.r4.u32, nodes = ctx.r6.u32, channel = ctx.r7.u32, data = Data(ctx, object), result = state;
    // From the object to its model, and from that to the skeleton
    uint32_t animations = data + uint32_t(Short(data + 336)), model = objects::RawTagAddress(Load32(objects::RawTagAddress(Load32(data)) + 64));
    uint32_t graph = objects::RawTagAddress(Load32(model + 12));
    GuestFrame frame(ctx, base, 64);
    // Find it by its name (for how it stands and what it holds now), and keep it
    if (True(ctx.r8.u32))
    {
        result = Call(ctx, base, animation_find, frame.Address(0), animations, names::kCurrent, names::kCurrent, names::kSteering);
        Store16(state + 20, Load16(result));
        Store16(state + 22, Load16(result + 2));
    }
    if (Load16(state + 22) >= 0x8000)
        return result;
    result = Call(ctx, base, object_play_animation, animations, channel, Load32(state + 20), 0u);
    if (!True(result))
        return result;
    // From this frame on, not mixed with others
    ctx.f1.f64 = Real(state + 16);
    ctx.f2.f64 = Real(0x8202251C);  // 0.0
    ctx.f3.f64 = Real(0x820221FC);
    return Call(ctx, base, animation_advance, object, graph, channel, 0u, 0u, 0u, nodes);
})

// Gives where to aim at an object.
//   In:  r3 object; r4 where to put it
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(820B8070, object_get_aim_point, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, object);
    uint32_t type = objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154))));
    GuestFrame frame(ctx, base, 128);
    // A biped, vehicle or giant (bits 0, 1 and 12): its body
    if ((type & 0x1003) != 0)
        return Call(ctx, base, object_get_aim_target_position, object, out);
    // A creature (bit 11): the marker "body"
    if ((type & 0x800) != 0)
    {
        uint32_t result = Call(ctx, base, object_markers_get, object, names::kBody, frame.Address(0), 1u, 0u);
        Copy(out, frame.Address(96), 12);
        return result;
    }
    // A body in the physics: its middle
    if (Load32(data + 16) == kNone && Load32(data + 160) != kNone)
        return Call(ctx, base, object_get_center_of_mass, object, out);
    Copy(out, data + 32, 12);
    return object;
})

// Tells the sound engine where the ears are: where the camera is and how it is turned.
//   In:  r3 {+0 position, +12 direction, +36 up, +52 two sets of settings (24 bytes each)}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82139768, sound_listener_set_from_camera, {
    uint32_t source = ctx.r3.u32, result = 0;
    GuestFrame frame(ctx, base, 288);
    uint32_t matrix = frame.Address(16), four = frame.Address(64);
    // Put the vectors in the order that is wanted there
    Copy(matrix, source, 12);
    Copy(matrix + 12, source + 36, 12);
    Copy(matrix + 24, source + 12, 24);
    // The same for all four possible listeners
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, memory_copy, four + i * 48, matrix, 48u);
    Store32(frame.Address(0), 15);
    Call(ctx, base, sound_set_listeners, kSoundEngine, four, 15u);  // the listeners, as the sound system gets them
    uint32_t stages = Load32(source + 52);
    for (uint32_t i = 0; i < 2; ++i)
        result = Call(ctx, base, sound_set_surroundings, kSoundEffectVoices, i, stages + i * 24);
    return result;
})

// Ends a script's expression: gives its value to the expression around it.
//   In:  r3 thread {+16 where its stack ends}; r4 value
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820AB8A0, hs_thread_return, {
    uint32_t handle = ctx.r3.u32, value = ctx.r4.u32, thread = TlsElement(ctx, tls::kScriptThreads, handle, 1316);
    // The last frame on the script's own stack, and the expression it works on
    uint32_t top = thread + uint32_t(Short(thread + 16)), node = Element(Load32(kScriptNodes), Load32(top + 36), 24);
    int32_t function = Short(node + 2);
    uint32_t type = 4;
    // A function of the game, or one of the script itself, has a type for its result (4 when unknown)
    if ((Load16(node + 6) & 2) == 0)
        type = Load16(Load32(0x8273E758 + uint32_t(function) * 4));
    else if (function != -1)
        type = Load16(Load32(Load32(kScenario) + 1016) + uint32_t(function) * 52 + 34);  // the level's definition (the "scenario")
    uint32_t place = Load32(thread + uint32_t(Short(top + 50)) + 44);
    uint32_t out = Call(ctx, base, hs_reference_get_address, thread, place), result = out;
    // Turn it into the type the outer expression wants
    if (out != 0)
    {
        result = Call(ctx, base, script_value_convert, handle, type, uint32_t(Load16(node + 4)), value);
        Store32(out, result);
    }
    thread = TlsElement(ctx, tls::kScriptThreads, handle, 1316);
    // Take the frame off the stack
    Store16(thread + 16, Load16(thread + uint32_t(Short(thread + 16)) + 50));
    return result;
})

// Gives how fast a biped's height changes while it crouches down or stands up in the air.
//   In:  r3 biped; r4 where to put it
//   Out: r3 = 1, or 0 when it doesn't change
// (name unconfirmed)
H3_REPLACE_INT(8210B4E0, biped_get_airborne_change, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, definition = objects::RawTagAddress(Load32(Data(ctx, object)));
    // How much does it crouch in this tick? The answer is left in f1
    uint32_t same = Call(ctx, base, biped_crouch_step_get, object);
    const double time = ctx.f1.f64;
    if ((Load32(definition + 908) & 2) != 0)
        return 0;
    // Only in the air, or in state 6 with a certain flag
    if (!True(Call(ctx, base, unit_state_ask_at_28, same)))
    {
        uint32_t data = Data(ctx, object);
        if (Load8(data + 1218) != 6 || (Load32(data + 1224) & 0x10) == 0)
            return 0;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    if (time == Real(0x8202251C))  // 0.0
        return 0;
    // The two heights are in the definition; times ticks per second makes it a speed
    double ticks = double(Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4)), range = Single(Real(definition + 912) - Real(definition + 916));
    StoreFloat(out, Single(Single(range * ticks) * time));
    return 1;
})

// Goes on with something about a player at this console that takes several steps (choosing where to save, for
// example).
//   In:  r3 slot {+0 user, +4 changed, +8 state}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8208AC48, user_slot_update_state, {
    uint32_t slot = ctx.r3.u32, user = kConsoleUsers + Load32(slot) * 2512, before = Load32(slot + 8);
    // Which state comes next? Go there
    uint32_t next = Call(ctx, base, online_need_get_state, slot, user, before), result = next, current = Load32(slot + 8);
    if (current != next)
        result = Call(ctx, base, marketplace_go_to_step, slot, user, current, next);
    uint32_t now = Load32(slot + 8);
    // Count how many are busy
    if ((before == 0) != (now == 0))
        Store32(kUserSlotStates, Load32(kUserSlotStates) + (before == 0 ? 1u : kNone));
    // A memory unit or disk was taken out: start again
    if (Load16(kShopRequest + 6) == 4)
    {
        if (Load32(kShopRequest + 24) == 0)
        {
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kBnetBoughtSubscriptionWaitForDownload, 0u, 0u, Load32(kShopRequest + 8),
                0u, 1u);
        }
        result = Call(ctx, base, shared_queue_clear, kShopRequest);
        Store8(slot + 4, 1);
    }
    // Both states of the slot are 2: go back to an empty slot
    if (Load8(slot + 4) == 0 || Load32(slot + 4148) != 2 || Load32(slot + 16) != 2)
        return result;
    Store32(slot + 4148, 0);
    Store32(slot + 16, 0);
    Store8(slot + 4, 0);
    return result;
})

// Works out where somebody holds an object they carry: the point as seen from both of them.
//   In:  r3 grab {+44 object, +48 the other, +124 point, +136 and +148 results, +176 marker}; r5 and r6 their bones
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82115880, constraint_update_points, {
    uint32_t grab = ctx.r3.u32, marker = ctx.r5.u32, other = ctx.r6.u32;
    GuestFrame frame(ctx, base, 176);
    uint32_t matrix = frame.Address(0), inverse = frame.Address(64);
    uint32_t placeToo = Call(ctx, base, body_part_get_place, HavokBody(Data(ctx, Load32(grab + 44))), marker, matrix);
    // It is held at a marker: take that point
    if (Load16(grab + 176) != 0xFFFF)
    {
        Copy(grab + 124, matrix + 40, 12);
        return placeToo;
    }
    // The inverse matrix leads from the world into the bone
    Call(ctx, base, matrix4x3_inverse, matrix, inverse);
    placeToo = Call(ctx, base, matrix4x3_transform_point, inverse, grab + 124, grab + 136);
    uint32_t second = Load32(grab + 48);
    // There is no other
    if (second == kNone)
        return placeToo;
    Call(ctx, base, body_part_get_place, HavokBody(Data(ctx, second)), other, matrix);
    Call(ctx, base, matrix4x3_inverse, matrix, inverse);
    return Call(ctx, base, matrix4x3_transform_point, inverse, grab + 124, grab + 148);
})

// Gives the middle of an object's body, or of the one it is attached to.
//   In:  r3 object; r4 where to put it
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(8209FCB8, object_get_center_of_mass, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, root = object;
    // Go up to the object that is attached to nothing
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        root = next;
    uint32_t data = Data(ctx, root);
    if (Load32(data + 160) != kNone && True(Call(ctx, base, main_thread_heap3_mapped_unlocked)))
    {
        uint32_t body = HavokBody(data);
        int32_t part = objects::LoadS8(body + 12);
        // Which of its bodies counts?
        if (part >= 0 && part < int32_t(Load32(body + 36)))
        {
            Call(ctx, base, body_get_center, body, uint32_t(part), out);
            return out;
        }
    }
    // It has none: the object's middle point will do
    Copy(out, Data(ctx, root) + 32, 12);
    return out;
})

// Keeps a sound in the cache for as long as somebody needs it.
//   In:  r3 sound, or NONE
//   Out: r3 = its entry, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82129F90, sound_cache_entry_lock, {
    uint32_t id = ctx.r3.u32, cache = Load32(kSoundSystem);  // the sound system: the listeners (80 bytes each) and its time
    // The cache isn't in use
    if (Load8(cache + 152) == 0 || Load8(cache + 153) == 0 || Load8(cache + 154) == 0 || id == kNone)
        return kNone;
    uint32_t handle = Call(ctx, base, looping_sound_find, id);
    // It has no entry yet: make one
    if (handle == kNone)
        handle = Call(ctx, base, datum_new, Load32(kSoundImpulses));  // an array of what is counted, 28 bytes each
    if (handle == kNone)
        return kNone;
    // The count is in the upper 6 bits of the byte: + 4 adds one to it
    uint32_t entry = Element(Load32(kSoundImpulses), handle, 28), state = (Load8(entry + 2) + 4) & 0xFF;
    Store8(entry + 2, state);
    // Not the first one to hold it: all is set up already
    if ((state & 0xFC) != 4)
        return handle;
    // The first one: fill in the entry. The stamp is a number mixed from three clocks, so it is never the same twice
    uint32_t flags = Load8(cache + 160), stamp = Call(ctx, base, random_seed_make);
    Store32(entry + 4, id);
    Store32(entry + 8, stamp);
    Store8(entry + 2, (Load8(entry + 2) & ~2u) | ((~flags << 1) & 2));
    Store8(entry + 3, 1);
    for (uint32_t i = 12; i < 28; i += 4)
        Store32(entry + i, 0);
    return handle;
})

// Puts glass that was broken back into its broken state when its part of the level (BSP) is loaded again. The rest
// waits.
//   In:  nothing
//   Out: r3 is what the last function left, or 0
// (name unconfirmed)
H3_REPLACE_INT(820D5EF8, breakable_surfaces_flush, {
    GuestFrame frame(ctx, base, 96);
    // Set up a cursor over all waiting ones on the stack
    uint32_t iterator = frame.Address(4), oldest = kNone, item;
    int32_t least = 0x7FFFFFFF;
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, tls::kActivationRegions));
    while ((item = Call(ctx, base, data_iterator_next, iterator)) != 0)
    {
        uint32_t index = uint32_t(int32_t(objects::LoadS8(item + 36)));
        // Its BSP isn't loaded: leave it, but remember the oldest one
        if ((objects::ShiftBit(index) & Load32(kActiveParts)) == 0)  // which parts of the level are loaded: a bit for each
        {
            int32_t time = int32_t(Load32(item + 4));
            if (time < least)
            {
                oldest = Load32(iterator + 4);
                least = time;
            }
            continue;
        }
        uint32_t bsp = Load32(Load32(kScenario) + 24) + index * 108;  // the level's definition (the "scenario")
        uint32_t definition = bsp != 0 && Load32(bsp + 12) != kNone ? objects::RawTagAddress(Load32(bsp + 12)) : 0;
        if (int32_t(Load8(item + 37)) < int32_t(Load32(definition + 180)))
            Call(ctx, base, physics_wake_objects_in_box, Load32(item + 32), item + 8);
        // It is done
        Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kActivationRegions), Load32(iterator + 4));
    }
    if (oldest == kNone)
        return 0;
    uint32_t array = objects::TlsSlot(ctx, tls::kActivationRegions);
    // More than 96 are waiting: drop the oldest
    if (int32_t(Load32(array + 60)) <= 96)
        return array;
    return Call(ctx, base, datum_delete, array, oldest);
})

// Plays up to three sounds of an impact.
//   In:  r3 the three sounds; r4 point; r5 and r6 direction; r7 {whose}; r8 object; f1 how loud
//   Out: r3 = 1 when there was any, else 0
// (name unconfirmed)
H3_REPLACE_INT(82122958, sound_play_three_at_point, {
    uint32_t sounds = ctx.r3.u32, point = ctx.r4.u32, direction = ctx.r6.u32, owner = ctx.r7.u32, player = ctx.r8.u32,
        played = 0;
    const double scale = ctx.f1.f64, step = Real(0x820334A8);  // 0.01
    GuestFrame frame(ctx, base, 144);
    uint32_t found = frame.Address(0), place = frame.Address(32);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        for (uint32_t i = 0; i < 12; i += 4)
            // A little away from the surface
            StoreFloat(place + i, Single(Real(direction + i) * step + Real(point + i)));
    }
    Call(ctx, base, node_rotation_from_direction, place, direction);
    Store32(place + 40, Load32(owner));
    // It doesn't move
    Copy(place + 28, 0x8203AA90, 12);  // (0, 0, 0)
    for (uint32_t i = 0; i < 3; ++i)
    {
        uint32_t sound = Load32(sounds + i * 4);
        if (sound == kNone)
            continue;
        Store32(found, kNone);
        bool world = True(Call(ctx, base, sound_source_find_output_user, player, sound, found));
        ctx.f1.f64 = scale;
        // For everybody, or only for the player it belongs to
        if (world)
            Call(ctx, base, sound_start_at_place, sound, place);
        else
            Call(ctx, base, sound_play_at_side, Load32(found), player, sound, 0u, place);
        played = 1;
    }
    return played;
})

// Writes down what a unit does from now on, in one of its four slots. Whatever used the same parts of the body has to stop.
//   In:  r3 unit; r4 which slot; r5 the slots that play an animation together, one bit each; r6 which channels (parts of the
//        body);
//        r7 the task; r8 the action
//   Out: r3 = the slot {+0 task, +4 action, +8 state of the motor, +12, +24 channels, +26 in use}
// (name unconfirmed)
H3_REPLACE_INT(820DD7A8, motor_slot_begin, {
    uint32_t object = ctx.r3.u32, index = ctx.r4.u32, bits = ctx.r5.u32, flags = ctx.r6.u32, task = ctx.r7.u32, action = ctx.r8.u32;
    uint32_t data = Data(ctx, object), slots = data + uint32_t(Short(data + 354)), owner = data + uint32_t(Short(data + 358));
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t slot = slots + i * 28;
        // One that uses the same channel has to stop
        if (Load32(slot) != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0 && (Load16(slot + 24) & flags) != 0)
            Call(ctx, base, motor_slot_interrupt, object, slot, (bits & (1u << i)) == 0 ? 1u : 0u);
    }
    uint32_t slot = slots + index * 28, on = Load32(owner);
    Store32(slot, task);
    Store32(slot + 4, action);
    Store32(slot + 8, on);
    // It is in use now, unless there is no task
    Store8(slot + 26, 1);
    Store16(slot + 24, flags);
    Store8(slot + 12, 0);
    if (task == kNone || on == kNone)
        Store8(slot + 26, 0);
    return slot;
})
