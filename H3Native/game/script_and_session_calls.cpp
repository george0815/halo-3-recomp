// Small functions from the scripts, the network session, the menus ("widgets"), effects and actors.
//
// Script functions: the levels are scripted in a language of their own. When a script calls something like
// "objects_distance_to_object", the game runs a function with three arguments: r3 which script function it is, r4 the
// script's thread, r5 whether this is the first call. The function first has to work out its arguments, which can take
// several calls; until then it returns 0. When it has them, it hands the answer to hs_thread_return.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820857A8, resources_update_needed);
H3_GAME_FUNCTION(82087DD8, state_find_changes);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(820952D8, menu_session_find);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820DF8C0, animation_state_move_to_frame);
H3_GAME_FUNCTION(820EDA90, animation_part_frame);
H3_GAME_FUNCTION(8210B210, biped_update_on_ground);
H3_GAME_FUNCTION(8210EE80, biped_check_fall);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
PPC_EXTERN_FUNC(sub_82120488);  // object_list_item_at
H3_GAME_FUNCTION(82146870, effect_get_location_progress);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(8221D6C0, block_unload_resources);
H3_GAME_FUNCTION(82237AF0, beam_update);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);
H3_GAME_FUNCTION(822AC8E0, cache_block_release);
H3_GAME_FUNCTION(822BA710, object_list_distance_to_object);
PPC_EXTERN_FUNC(sub_822BA858);  // object_list_distance_to_flag
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(824858D8, menu_screen_remove_part);
H3_GAME_FUNCTION(825065E0, ai_reference_get_object_list);
PPC_EXTERN_FUNC(sub_82511AF8);  // ai_task_status
H3_GAME_FUNCTION(82511FB0, ai_task_living_count_get);
H3_GAME_FUNCTION(8251A9D8, actor_consider_vehicle_seat);
H3_GAME_FUNCTION(82559FA0, actor_leave_moving_cover);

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
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kZero = 0x8202251C;  // 0.0

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    constexpr uint32_t kOne = 0x820221FC;  // 1.0

    // A session (+0x679F8) is established or on its way out.
    bool SessionIsEstablished(uint32_t session)
    {
        // The state of a session: 4 to 9 is a game that runs, or is just ending
        uint32_t state = Load32(session + 0x679F8);
        return state >= 4 && state < 10;
    }

    // The values that a script gives to a function, or 0 while it still has to work them out. A table says how
    // many there are and of which type
    uint32_t ScriptArguments(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate, uint32_t function, uint32_t thread, uint32_t first)
    {
        // Look up the script function in the table of all of them
        uint32_t definition = Load32(0x8273E758 + uint32_t(int32_t(int16_t(uint16_t(function))) * 4));
        return Call(ctx, base, evaluate, thread, uint32_t(Load16(definition + 12)), definition + 14, first);
    }

    uint32_t FloatBits(float value)
    {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }
}

// Builds the matrix for something attached to a parent, from its angles and its position.
//   In:  r3 transform {+68 position, +80 and +84 two angles}; r4 the parent's matrix; r5 where to put the result
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82239C80, transform_matrix_build, {
    uint32_t transform = ctx.r3.u32, parent = ctx.r4.u32, out = ctx.r5.u32;
    // The two angles, and 0 for the third
    ctx.f1.f64 = Real(transform + 80);
    ctx.f2.f64 = Real(transform + 84);
    ctx.f3.f64 = Real(kZero);
    Call(ctx, base, matrix4x3_from_angles, out);
    // A matrix has its position at +40
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(out + 40 + i, Load32(transform + 68 + i));
    // Then multiply it by the parent's
    return Call(ctx, base, matrix4x3_multiply, parent, out, out);
})

// Gives how bright a camera's picture is made.
//   In:  r3 camera {+12 exposure of its own, +348 how much light there is}
//   Out: f1 = the factor for all colours
// (name unconfirmed)
H3_REPLACE_FLOAT(8244CCB8, exposure_scale_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t camera = ctx.r3.u32, exposure = objects::TlsSlot(ctx, tls::kScriptedExposure);
    // A script can fade between the camera's exposure and one of its own (+16); +12 says how far that fade is
    double part = Real(exposure + 12), value = Single(Real(exposure + 16) * part);
    value = Single(Single(Real(kOne) - part) * Real(camera + 12) + value);
    // Exposure is counted in stops: each one doubles the light. So the factor is 2 to the power of the difference
    uint64_t two = uint64_t(Load32(0x82001258)) << 32 | Load32(0x8200125C);  // 2.0; 0.0
    std::memcpy(&ctx.f1.f64, &two, sizeof(two));
    ctx.f2.f64 = Single(Real(camera + 348) - Single(value + Real(exposure + 8)));
    Call(ctx, base, game_pow);
    return float(ctx.f1.f64);
})

// Whether an object, or what it is attached to in the end, is what the player looks through or from: the own character or the
// vehicle that
// it sits in. Those are always drawn with all details.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82469228, object_is_watched, {
    uint32_t object = kNone;
    uint32_t steps = 0;
    // Go up from parent to parent until there is none
    for (uint32_t parent = ctx.r3.u32; parent != kNone; parent = Load32(Data(ctx, object) + 16))
    {
        // Too many: they must be going round in a circle. Let the original function handle it
        if (++steps > 256)
            return std::nullopt;
        object = parent;
    }
    // player_find_watched_object keeps those two here: the object, and what carries it
    return object == Load32(0x827374FC) || object == Load32(0x82737500) ? 1u : 0u;
})

// Gives the text to show for a string id, in the player's language.
//   In:  r3 string id, or NONE; r4 where to put the text (16 bits per letter)
//   Out: r3 = 1 when there is one, else 0 and an empty text
// (name unconfirmed)
H3_REPLACE_INT(824835A0, string_id_get_text, {
    uint32_t id = ctx.r3.u32, out = ctx.r4.u32;
    // An empty text, in case we don't find any
    Store16(out, 0);
    if (id == kNone)
        return 0;
    // The menus' definition has a list of all texts
    uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
    if (globals == 0 || Load32(globals + 28) == kNone)
        return 0;
    return Call(ctx, base, text_list_read, Load32(globals + 28), id, out);
})

// Gives the byte at +48 of the simulation's world, which only counts for some kinds of it (see types/network_names.h).
//   In:  r3 the world {+8 its kind}
//   Out: r3 = the byte, or 0 for the other kinds
// (name unconfirmed)
H3_REPLACE_INT(8239F290, simulation_world_flag_get, {
    uint32_t kind = Load32(ctx.r3.u32 + 8);
    bool known = kind == 2 || kind == 4 || kind == 5 || kind == 6 || kind == 8;
    return known ? Load8(ctx.r3.u32 + 48) : 0u;
})

// Whether a session's game is on and it is the one that runs here.
//   In:  r3 owner {+12 session}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823D8C30, session_is_established_host, {
    uint32_t session = Load32(ctx.r3.u32 + 12);
    return SessionIsEstablished(session) && True(Call(ctx, base, session_is_host, session)) ? 1u : 0u;
})

// Whether a widget reacts to any button.
//   In:  r3 widget {+104 64 flags}
//   Out: r3 = 1 when any of the flags 6, 8, 12, 13, 33 and 35 is on, else 0
// (name unconfirmed)
H3_REPLACE_INT(82486918, widget_takes_input, {
    // 0x3140 is flags 6, 8, 12 and 13; 0xA is 33 and 35 (the upper half of the 64 flags comes first in memory)
    return (Load32(ctx.r3.u32 + 108) & 0x3140) != 0 || (Load32(ctx.r3.u32 + 104) & 0xA) != 0 ? 1u : 0u;
})

// Finds which of the 15 map files that the game keeps on the hard disk is the one of a certain map.
//   In:  r3 the map; map_name_make_path (821F5CA8) gives its path
//   Out: r3 = the file's number (0 to 2 are always mainmenu.map, shared.map and campaign.map), or NONE
// (name unconfirmed)
H3_REPLACE_INT(821F56E0, map_file_find, {
    GuestFrame buffer(ctx, base, 304);
    // Room for the name on the stack; it starts empty
    uint32_t name = buffer.Address(0);
    Store8(name, 0);
    Call(ctx, base, map_name_make_path, ctx.r3.u32, name);
    // Compare it with each entry's name (12304 bytes each). 0 means that they are equal
    for (uint32_t i = 0; i < 15; i++)
        if (Call(ctx, base, csstricmp, name, kLevelCopyPaths + i * 12304) == 0)
            return i;
    return kNone;
})

// Lets a cache of loaded resources do its work for one tick.
//   In:  r3 cache {+108 its state, +208 what it holds}
//   Out: r3 = 1 when what it holds has changed, else 0
// (name unconfirmed)
H3_REPLACE_INT(8221DD50, resource_cache_tick, {
    uint32_t state = ctx.r3.u32 + 108, held = ctx.r3.u32 + 208;
    GuestFrame buffer(ctx, base, 48);
    // sub_820857A8 says on the stack whether anything has changed
    uint32_t changed = buffer.Address(0);
    Store8(changed, 0);
    Call(ctx, base, resources_update_needed, state, changed, held);
    if (Load8(state + 92) != 0)
        Store8(state + 92, 0);
    // Count the ticks
    Store32(state + 88, Load32(state + 88) + 1);
    uint32_t result = Load8(changed);
    // Tell the others about the change
    if (result != 0)
        Call(ctx, base, state_find_changes, state, held);
    return result;
})

// Gives where a marker of an effect is. A marker is a named place on an object, such as the end of a gun's barrel.
//   In:  r3 effect {+48 its object}; r4 marker {+2 bone, +12 matrix}; r5 where a new matrix can go
//   Out: r3 = the matrix
// (name unconfirmed)
H3_REPLACE_INT(822360E0, effect_marker_get_matrix, {
    uint32_t effect = ctx.r3.u32, marker = ctx.r4.u32, out = ctx.r5.u32, node = Load16(marker + 2);
    // It isn't attached to a bone: its own matrix is right already
    if (node == 0xFFFF || Load32(effect + 48) == kNone)
        return marker + 12;
    // Otherwise multiply it by the bone's matrix
    GuestFrame buffer(ctx, base, 80);
    Call(ctx, base, effect_get_node_matrix, effect, node, buffer.Address(0));
    Call(ctx, base, matrix4x3_multiply, buffer.Address(0), marker + 12, out);
    return out;
})

// Finds which console ("peer") in a session a machine is.
//   In:  r3 the session's members; r4 machine, or NONE
//   Out: r3 = the peer's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(823C9C08, session_find_peer_of, {
    uint32_t membership = ctx.r3.u32, machine = ctx.r4.u32;
    if (machine == kNone)
        return kNone;
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, membership);
    // Go through the peers that are there, one bit for each; every one has 12 bytes from +19072
    while (peer != kNone && Load32(membership + 19072 + peer * 12) != machine)
        peer = Call(ctx, base, bit_vector16_next_set, membership, peer);
    return peer;
})

// Whether all consoles in a session are fully connected.
//   In:  r3 the session's members
//   Out: r3 = 1 when all are in state 8 (280 bytes each), else 0
// (name unconfirmed)
H3_REPLACE_INT(823CC8B0, session_peers_are_established, {
    uint32_t membership = ctx.r3.u32;
    for (uint32_t peer = Call(ctx, base, bit_vector16_first_set, membership); peer != kNone;
         peer = Call(ctx, base, bit_vector16_next_set, membership, peer))
        if (Load32(membership + peer * 280 + 76) != 8)
            return 0;
    return 1;
})

// Whether the group's session is there and running.
//   In:  r3 address of a word that gets the session
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246DD68, squad_session_is_ready, {
    // First ask for the session, then look at its state
    uint32_t holder = ctx.r3.u32;
    return True(Call(ctx, base, menu_session_find, holder)) && SessionIsEstablished(Load32(holder)) ? 1u : 0u;
})

// Removes those of a window's screens that are finished with their closing animation.
//   In:  r3 window {+224 to +236 four screens}
//   Out: r3 is what the last removal left
// (name unconfirmed)
H3_REPLACE_INT(82486030, window_dispose_finished, {
    uint32_t window = ctx.r3.u32, result = window;
    // In the original's order. The byte at +304 says that a screen is done
    for (uint32_t slot : {232u, 224u, 236u, 228u})
        if (uint32_t screen = Load32(window + slot); screen != 0 && Load8(screen + 304) != 0)
            result = Call(ctx, base, menu_screen_remove_part, window, screen);
    return result;
})

// Gives which map the players of a network session have chosen, in some modes.
//   In:  nothing
//   Out: r3 = the map's number (such as 3005, the first level), or NONE
// (name unconfirmed)
H3_REPLACE_INT(824F2C30, session_get_map_id, {
    auto mode = [&] { return Call(ctx, base, network_session_get_mode); };
    // Only in the modes 0, 2, 3 and 4. The original asks again each time
    if (mode() != 2 && mode() != 3 && mode() != 0 && mode() != 4)
        return kNone;
    GuestFrame buffer(ctx, base, 16);
    // The other number is the campaign's, which nobody wants here
    Call(ctx, base, network_session_get_map_ids, buffer.Address(4), buffer.Address(0));
    return True(ctx.r3.u32) ? Load32(buffer.Address(0)) : kNone;
})

// Throws a block out of the memory for the level's data, with all resources that lie in it.
//   In:  r3 cache; r4 the block (20 bytes each)
//   Out: r3 is what sub_822AC8E0<cache_block_release> left
// (name unconfirmed)
H3_REPLACE_INT(822AC868, cache_block_unload, {
    uint32_t state = ctx.r3.u32, index = ctx.r4.u32;
    // In state 3 and up it is loaded: first unload the resources in it
    if (Load8(Element(Load32(state), index, 20) + 3) >= 3)
        Call(ctx, base, block_unload_resources, Load32(Load32(state + 52)), index);
    return Call(ctx, base, cache_block_release, state, index);
})

// Moves an animation to some part of its length, and reports the events (such as footsteps) on the way.
//   In:  r3 channel; r4 passed on; r5 where the events go; r7 data for them; f1 how far, 0 to 1
//   Out: r3 is what sub_820DF8C0 left
// (name unconfirmed)
H3_REPLACE_INT(822FA9F0, animation_channel_advance_to, {
    uint32_t channel = ctx.r3.u32, events = ctx.r5.u32, data = ctx.r7.u32, animation = 0;
    // 0x8000 and up is a negative index: no animation
    if (Load16(channel + 10) < 0x8000)
        animation = Call(ctx, base, animation_graph_get_animation, objects::RawTagAddress(Load32(channel)), Load32(channel + 8));
    // From a part of the length to a frame (in f1)
    Call(ctx, base, animation_part_frame, animation);
    return Call(ctx, base, animation_state_move_to_frame, channel, ctx.r4.u32, events, 0x820EBB20u, data);
})

// Compares two entries of the score board for sorting.
//   In:  r3 and r4 entries {+0 in use, +8 score, +16 time}
//   Out: r3 = -1 when the first comes first, 1 when the second does, 0 when they are the same
// (name unconfirmed)
H3_REPLACE_INT(82494990, score_entry_compare, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Empty ones come last
    if (Load8(a) == 0)
        return Load8(b) != 0 ? 1u : 0u;
    if (Load8(b) == 0)
        return kNone;
    int32_t scores[] = {int32_t(Load32(a + 8)), int32_t(Load32(b + 8))};
    int32_t times[] = {int32_t(Load32(a + 16)), int32_t(Load32(b + 16))};
    // Then the higher score comes first, and with the same score the lower time
    if (scores[0] != scores[1])
        return scores[0] > scores[1] ? kNone : 1u;
    return times[0] < times[1] ? kNone : times[0] > times[1] ? 1u : 0u;
})

// Sets whom an actor talks to.
//   In:  r3 actor {+1452 what it is saying, +1456 whom to, +1460 a count}; r4 the new one
//   Out: r3 is what the last call left
// (name unconfirmed)
H3_REPLACE_INT(8255A1B8, actor_set_conversation_target, {
    uint32_t actor = ctx.r3.u32, target = ctx.r4.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize), result = actor;
    // It is that one already
    if (Load32(data + 1456) == target)
        return actor;
    // End what it is saying now
    if (Load32(data + 1452) != kNone)
        result = Call(ctx, base, actor_leave_moving_cover, actor);
    Store32(data + 1456, target);
    Store16(data + 1460, 0);
    return result;
})

// A character in a seat stays there: a state of the motor can only end this one from outside. Checks the ground below it.
//   In:  r3 unit
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(8238A458, motor_seated_choose_next, {
    uint32_t unit = ctx.r3.u32;
    GuestFrame buffer(ctx, base, 32);
    Call(ctx, base, biped_update_on_ground, unit, 0u, 0u, 0u, 0u, buffer.Address(0));
    // Does it fall too deep? Not when another console decides about that (+20 of the game globals is 4)
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kClient)
        Call(ctx, base, biped_check_fall, unit);
    return kNone;
})

// Tells how an actor stands to the seat that it wants to get into: where that is, and whether it is near enough.
//   In:  r3 actor {+1364 vehicle, +1374 which seat}; r4 where to put it (44 bytes, see actor_consider_vehicle_seat)
//   Out: r3 = 1 when it worked, 0 when it doesn't want to get in anywhere
// (name unconfirmed)
H3_REPLACE_INT(8251A480, actor_get_seat_to_enter, {
    uint32_t actor = ctx.r3.u32, out = ctx.r4.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    // Start with all zeros
    for (uint32_t i = 0; i < 44; i += 4)
        Store32(out + i, 0);
    uint32_t seat = Load16(data + 1374);
    return seat != 0xFFFF ? Call(ctx, base, actor_consider_vehicle_seat, actor, Load32(data + 1364), seat, 0u, out) : 0u;
})

// Moves a beam of a weapon on by some time, and notes where it is.
//   In:  r3 beam {+4 effect, +8 and +10 which part of it, +24 flags}; f1 seconds that have passed
//   Out: r3 = what sub_82146870<effect_get_location_progress> says
// (name unconfirmed)
H3_REPLACE_INT(822B6D40, beam_system_update_place, {
    uint32_t fade = ctx.r3.u32;
    // Only when time has passed
    if (ctx.f1.f64 > Real(kZero))
        Call(ctx, base, beam_update, fade);
    uint32_t users = Call(ctx, base, effect_get_location_progress, Load32(fade + 4), uint32_t(Load8(fade + 8)), uint32_t(Load16(fade + 10)),
        fade + 28);
    // 0 turns flags 2 and 4 on, 1 turns them off (0xFFF9 is everything but those two), more turns flag 1 off
    uint32_t flags = Load16(fade + 24);
    Store16(fade + 24, users == 0 ? flags | 6 : users == 1 ? flags & 0xFFF9 : flags & 0xFFFE);
    return users;
})

// A script function that turns an AI reference (a squad, for example) into the list of its objects.
// See the top of this file for the arguments of script functions.
// (name from the game's own list of script functions)
H3_REPLACE_INT(822C69D0, script_ai_actors, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, script_arguments_evaluate, ctx.r3.u32, thread, ctx.r5.u32);
    // They aren't worked out yet: come back later
    if (arguments == 0)
        return 0;
    uint32_t value = Call(ctx, base, ai_reference_get_object_list, Load32(arguments));
    return Call(ctx, base, hs_thread_return, thread, value);
})

// The script function "objects_distance_to_object": how far the nearest of some objects is from another one.
// See the top of this file for the arguments of script functions.
// (name from the game's own list of script functions)
H3_REPLACE_INT(822BF9D8, script_objects_distance_to_object, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, script_arguments_evaluate, ctx.r3.u32, thread, ctx.r5.u32);
    // They aren't worked out yet: come back later
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_list_distance_to_object, Load32(arguments), Load32(arguments + 4));
    // An answer has 32 bits. A number with a point is handed over as its bits
    return Call(ctx, base, hs_thread_return, thread, FloatBits(float(ctx.f1.f64)));
})

// A script function that gives how many actors work on a task.
// See the top of this file for the arguments of script functions.
// (name from the game's own list of script functions)
H3_REPLACE_INT(822C6F68, script_ai_task_count, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, script_arguments_evaluate, ctx.r3.u32, thread, ctx.r5.u32);
    // They aren't worked out yet: come back later
    if (arguments == 0)
        return 0;
    uint32_t count = Call(ctx, base, ai_task_living_count_get, Load32(arguments));
    // A 16-bit answer goes into the upper half of the 32 bits
    return Call(ctx, base, hs_thread_return, thread, count << 16);
})
