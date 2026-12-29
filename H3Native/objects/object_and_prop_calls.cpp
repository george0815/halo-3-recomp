// More small functions from many places: what groups of actors know, squads, the simulation's queue of updates, damage,
// textures, beams of light, network saves, paths, effects, seats.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820844F0, active_session_find);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820A1150, clusters_find_connected);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820C17E8, object_limit_direction);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E84A8, object_animation_find);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820EDDC0, animation_graph_sound_get);
H3_GAME_FUNCTION(82156D30, visible_shape_test_ball);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(82177870, device_copy_to_texture);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(82234688, effect_begin_playing);
H3_GAME_FUNCTION(82260F70, object_hit_by_thing);
H3_GAME_FUNCTION(82261998, object_damage_by_speed);
H3_GAME_FUNCTION(82261D50, object_collect_unit_tree);
H3_GAME_FUNCTION(822B7480, beam_update_lengths);
H3_GAME_FUNCTION(822FBBA0, effect_color_block_get);
H3_GAME_FUNCTION(822FCBB8, animation_get_bone_matrix);
H3_GAME_FUNCTION(82300598, script_values_refresh);
H3_GAME_FUNCTION(82300688, hud_cached_values_set_source);
H3_GAME_FUNCTION(82302918, node_masks_combine);
H3_GAME_FUNCTION(82302A30, aiming_animation_apply);
H3_GAME_FUNCTION(82350678, weapon_set_magazine_state);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(823C5EF0, user_statistics_ask);
H3_GAME_FUNCTION(823C6A10, user_record_refresh);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823D1660, session_parameters_get_player_limit);
H3_GAME_FUNCTION(82400DF8, player_report_add);
H3_GAME_FUNCTION(824039B0, found_games_measure);
H3_GAME_FUNCTION(82403B60, file_download_update);
H3_GAME_FUNCTION(82404028, found_games_check_times);
H3_GAME_FUNCTION(82404160, found_games_sort_by_fit);
H3_GAME_FUNCTION(824084B8, user_statistics_query_get_state);
H3_GAME_FUNCTION(8245F090, texture_describe_largest);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(8248A608, widget_update_tree);
H3_GAME_FUNCTION(8248A820, widget_update_movements);
H3_GAME_FUNCTION(8248B298, widget_is_loaded);
H3_GAME_FUNCTION(8248B310, widget_children_are_loaded);
H3_GAME_FUNCTION(825018A0, actor_forget_prop);
H3_GAME_FUNCTION(825051F0, actor_set_wish_15);
H3_GAME_FUNCTION(8250DF90, squad_candidate_append);
H3_GAME_FUNCTION(82511550, squad_set_task);
H3_GAME_FUNCTION(82554200, target_update_watchers);
H3_GAME_FUNCTION(82557150, prop_reference_new);
H3_GAME_FUNCTION(82557338, prop_reference_attach_to_actor);
H3_GAME_FUNCTION(8256CFB0, actor_steer_toward);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258E090, memory_copy);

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
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        if (Load8(kLifeCycle) == 0)  // the network games: whether there are any, +88 the first
            return 0;
        uint32_t session = Load32(kLifeCycle + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // The system's clock, or the held one while its flag is on.
    uint32_t ClockNow(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction clock)
    {
        // A fixed time can be set for a whole frame, so that everybody sees the same
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, clock);  // whether the time is stopped; +4 the time then
    }
}

// Works out how much a clump (a group of actors near each other) matters: as much as the most important thing it
// knows.
//   In:  r3 clump {+28 the first thing it knows, +52 the result, +56 ticks to wait}
//   Out: r3 is what the last function left, or the clump
// (name unconfirmed)
H3_REPLACE_INT(825543D8, actor_clump_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, clump = TlsElement(ctx, tls::kClumps, handle, 264), result = handle;
    double greatest = Real(0x8202251C);  // 0.0
    bool any = false;
    // Look at each one again, and remember the largest
    for (uint32_t prop = Load32(clump + 28); prop != kNone;)
    {
        uint32_t element = TlsElement(ctx, tls::kProps, prop, 196), next = Load32(element + 28);
        result = Call(ctx, base, target_update_watchers, handle, prop);
        double value = Real(element + 16);
        if (value > greatest)
        {
            greatest = value;
            any = true;
        }
        prop = next;
    }
    // It knows nothing that matters: 1
    StoreFloat(clump + 52, any ? greatest : Real(0x820221FC));
    // One tick less to wait
    if (Short(clump + 56) > 0)
        Store16(clump + 56, Load16(clump + 56) - 1);
    return result;
})

// Takes something an actor knows out of its list.
//   In:  r3 prop reference {+8 actor, +36 next, +40 previous}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82557508, actor_prop_unlink, {
    uint32_t prop = ctx.r3.u32, actor = Actor(ctx, Load32(prop + 8)), previous = Load32(prop + 40), handle;
    // What points at it: the one before, or the actor when it is the first
    uint32_t link = previous == kNone ? actor + 100 : TlsElement(ctx, tls::kPropReferences, previous, 60) + 36;
    handle = Load32(link);
    Store32(link, Load32(prop + 36));
    // Join its two neighbours
    uint32_t next = Load32(prop + 36);
    if (next != kNone)
        Store32(TlsElement(ctx, tls::kPropReferences, next, 60) + 40, Load32(prop + 40));
    uint32_t result = Call(ctx, base, actor_forget_prop, Load32(prop + 8), handle);
    // It belongs to nobody now
    Store32(prop + 8, kNone);
    Store32(prop + 40, kNone);
    Store32(prop + 36, kNone);
    return result;
})

// Gives why the group in the lobby can't start a game.
//   In:  nothing
//   Out: r3 = 0 (it can), 7 (too many players) or 18 (not ready)
// (name unconfirmed)
H3_REPLACE_INT(823B0980, network_squad_get_start_error, {
    // Without a group nothing is in the way
    uint32_t session = EstablishedSession();
    if (session == 0)
        return 0;
    // In matchmaking the server decides when the game begins
    if (True(Call(ctx, base, life_cycle_is_matchmaking)))
        return 18;
    // How many may play, and how many are there?
    int32_t limit = int32_t(Call(ctx, base, session_parameters_get_player_limit, session));
    return int32_t(Load32(session + 4552)) > limit ? 7u : 0u;
})

// Adds the update of a tick to the queue of those that wait to be played.
//   In:  r3 queue {+5036 first, +5040 last, +5028 and +5032 counts}; r4 update (5288 bytes); r5 more about it (12
//        bytes)
//   Out: r3 = 1, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(823BF3D8, simulation_queue_add_update, {
    uint32_t queue = ctx.r3.u32, update = ctx.r4.u32, metadata = ctx.r5.u32;
    // Take memory for a copy
    uint32_t entry = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), 5320u);
    if (entry == 0)
        return 0;
    // Hang it behind the last one, or make it the first
    uint32_t last = Load32(queue + 5040);
    Store32(last == 0 ? queue + 5036 : last + 5316, entry);
    Store32(entry, 0);
    Copy12(entry + 5292, metadata);
    Store32(entry + 5316, 0);
    // One entry more, in both counts
    uint32_t counts[] = {Load32(queue + 5028), Load32(queue + 5032)};
    Store32(queue + 5040, entry);
    Store32(queue + 5028, counts[0] + 1);
    Store32(queue + 5032, counts[1] + 1);
    // Copy the update itself into the entry
    Call(ctx, base, memory_copy, entry + 4, update, 5288u);
    Store32(queue + 5020, 0);
    // The tick of the newest update
    Store32(queue + 5024, Load32(update));
    return 1;
})

// Goes on with the files that are being fetched from Xbox Live.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82403448, online_files_update, {
    // Flag 1: it is in use
    if ((Load8(kFoundGames + 8) & 1) == 0)
        return ctx.r3.u32;
    uint32_t result = Call(ctx, base, found_games_check_times);
    // One step for each download
    for (int32_t i = 0; i < int32_t(Load32(kFoundGames + 44)); ++i)
    {
        Call(ctx, base, file_download_update, kFoundGames, uint32_t(i));
        result = Call(ctx, base, found_games_measure, kFoundGames, uint32_t(i));
    }
    // Flag 2: somebody waits until all is there
    if ((Load8(kFoundGames + 8) & 2) == 0)
        return result;
    uint32_t kind = Load32(kFoundGames);
    result = kind == 0 ? 1u : kind == 1 ? Call(ctx, base, found_games_sort_by_fit) : 0u;
    if (True(result))
        Store8(kFoundGames + 8, Load8(kFoundGames + 8) & ~2u);
    return result;
})

// Updates an element of the menu and all that is inside it.
//   In:  r3 element; r4 time
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8248A608, widget_update_tree, {
    uint32_t widget = ctx.r3.u32, time = ctx.r4.u32;
    // First the children; the function calls itself for each. Texts (8) don't need it
    for (uint32_t child = Call(ctx, base, triple_value_get, widget + 28); child != 0; child = Call(ctx, base, triple_value_get, child + 40))
    {
        if (Load32(child + 8) != 8)
            Call(ctx, base, widget_update_tree, child, time);
    }
    Call(ctx, base, widget_update_movements, widget, time);
    // Is everything it needs loaded?
    uint32_t isLoaded = Call(ctx, base, widget_is_loaded, widget);
    if (!True(isLoaded))
        return isLoaded;
    isLoaded = Call(ctx, base, widget_children_are_loaded, widget);
    if (!True(isLoaded))
        return isLoaded;
    // Kinds 3, 4 and 7 remember that they are ready to be shown
    uint32_t type = Load32(widget + 8);
    if (type == 3 || type == 4)
        Store8(widget + 304, 1);
    else if (type == 7 && Load8(widget + 316) != 0)
        Store8(widget + 317, 1);
    return isLoaded;
})

// Does damage to an object and to all that belongs to it: a vehicle and those who sit in it.
//   In:  r3 damage; r4, r5, r9, r10 passed on; r6 object; r8 only for the first one; f1 to f3 how much; two more
//        arguments on the stack: kind, and whether to push them as well
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82260E70, object_tree_damage, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, object = ctx.r6.u32, first = ctx.r8.u32, d = ctx.r9.u32, e = ctx.r10.u32;
    const double reals[] = {ctx.f1.f64, ctx.f2.f64, ctx.f3.f64};
    // The last two arguments are on the caller's stack
    uint32_t kind = Load16(ctx.r1.u32 + 86), collide = Load8(ctx.r1.u32 + 103);  // stack arguments
    GuestFrame frame(ctx, base, 2192);
    // Make a list on the stack
    uint32_t list = frame.Address(16);
    Store32(list, 0);
    uint32_t result = Call(ctx, base, object_collect_unit_tree, object, list);
    for (int32_t i = 0; i < int32_t(Load32(list)); ++i)
    {
        uint32_t entry = list + 4 + uint32_t(i) * 4;
        // The function has more arguments than registers; the rest go over the stack
        Store16(frame.Address(6), kind);  // stack argument
        ctx.f1.f64 = reals[0];
        ctx.f2.f64 = reals[1];
        result = Call(ctx, base, object_hit_by_thing, a, b, c, Load32(entry), 0u, i == 0 ? first : 0u, d, e);
        // Only when they are to be pushed too
        if (collide == 0)
            continue;
        Store32(frame.Address(4), e);  // stack argument
        ctx.f1.f64 = reals[0];
        ctx.f2.f64 = reals[2];
        ctx.f3.f64 = reals[1];
        result = Call(ctx, base, object_damage_by_speed, a, c, Load32(entry), 0u, kind, 0u, 0u, result);
    }
    return result;
})

// Copies the finished picture from the GPU's own memory into a texture (the Xbox 360 draws in a small fast memory).
//   In:  r3 address of the texture; r4 which picture and how
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(824505B0, rasterizer_resolve_texture, {
    uint32_t reference = ctx.r3.u32, flags = ctx.r4.u32, texture = Load32(reference);
    GuestFrame frame(ctx, base, 96);
    uint32_t description = frame.Address(32);
    // Two formats need the colours made darker
    if (texture != 0 && texture != kNone && True(Call(ctx, base, texture_describe_largest, texture, 0u, description)))
    {
        uint32_t format = Load32(description);
        if (format == 0x1A20015A || format == 0x2D22AB9F)
            flags |= 0xEC000000;
    }
    texture = Load32(reference);
    // The function has more arguments than registers; the rest go over the stack
    Store32(frame.Address(20), 0);  // stack arguments
    Store32(frame.Address(12), 0);
    ctx.f1.f64 = Real(0x820221FC);  // 1.0
    return Call(ctx, base, device_copy_to_texture, Load32(kGraphicsDevice), flags, 0u, texture != kNone ? texture : 0u, 0u, 0u, 0u, 0u);
})

// Whether the game that a lobby is about to play has teams.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82479DE0, session_has_teams, {
    // Not in a lobby of one's own: ask the session (matchmaking)
    if (!True(Call(ctx, base, life_cycle_is_matchmaking)))
    {
        uint32_t kind = Call(ctx, base, network_session_get_mode);
        if (kind != 2 && kind != 3)
            return 0;
        uint32_t session = Call(ctx, base, active_session_get_rules);
        return session != 0 ? Load8(session + 260) & 1 : 0u;
    }
    GuestFrame frame(ctx, base, 272);
    // Get the lobby's state, and keep a copy of it
    uint32_t status = frame.Address(0), hasTeams = 0;
    Call(ctx, base, session_describe_state, status);
    Call(ctx, base, memory_copy, kSearchDescription, status, 248u);
    // In matchmaking only the last states before the game know it
    uint32_t kind = Load32(status);
    if (kind == 0)
        hasTeams = Load8(kSearchDescription - 148);
    else if (Load8(status + 77) != 0)
        hasTeams = kind == 4 || (kind == 5 && Load8(status + 76) != 0) ? 1 : 0;
    Store8(kSearchDescription - 148, hasTeams);
    return hasTeams;
})

// Has an actor go along with the player if it should.
//   In:  r3 actor {+48 squad, +833 whether it follows, +1178 how busy it is}
//   Out: r3 is what the last function left, or the actor
// (name unconfirmed)
H3_REPLACE_INT(82503700, actor_check_follow, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), squad = Load32(actor + 48), result = handle;
    if (Load8(actor + 833) == 0)
        return result;
    if (squad != kNone)
    {
        uint32_t element = TlsElement(ctx, tls::kSquads, squad, 176);
        result = Call(ctx, base, objective_task_reference_valid, element);
        if (True(result))
        {
            // Its squad has a task; that one's flag 4 says "stay here"
            uint32_t zone = Load32(objects::TlsSlot(ctx, tls::kObjectives) + 68) + Load16(element + 96) * 10;
            int32_t point = int16_t(Load16(zone + 2) + Load16(element + 98));
            if ((Load16(objects::TlsSlot(ctx, tls::kTaskRecords) + uint32_t(point) * 56 + 10) & 4) != 0)
                return result;
        }
    }
    // Too busy
    if (Short(actor + 1178) >= 9)
        return result;
    return Call(ctx, base, actor_set_wish_15, handle, 0u);
})

// Gathers the squads that can take over other tasks: when an AI objective gives its tasks out again.
//   In:  r3 objective; r4 time; r5 answers (8 bytes for each task); r6 the tasks, one bit each; r7 and r8 the list
//   Out: r3 is what the last function left, or the objective
// (name unconfirmed)
H3_REPLACE_INT(8250EB78, objective_gather_squads, {
    uint32_t objective = ctx.r3.u32, time = ctx.r4.u32, answers = ctx.r5.u32, bits = ctx.r6.u32, a = ctx.r7.u32, b = ctx.r8.u32, result = objective;
    // Go through the squads of this objective; each knows the next one
    for (uint32_t squad = uint32_t(Short(TlsElement(ctx, tls::kObjectives, objective, 10) + 4)); squad != kNone;)
    {
        uint32_t element = TlsElement(ctx, tls::kSquads, squad, 176), next = uint32_t(Short(element + 168));
        uint32_t index = uint32_t(Short(element + 98));
        // Is its task one of them? >> 5 picks the word (32 bits in each), & 31 the bit
        if ((Load32(bits + uint32_t(int32_t(index) >> 5) * 4) & (1u << (index & 31))) != 0 && Load8(answers + index * 8 + 6) == 0)
        {
            Call(ctx, base, squad_set_task, squad, objective, time, 1u);
            result = Call(ctx, base, squad_candidate_append, squad, 1u, answers, a, b);
        }
        squad = next;
    }
    return result;
})

// Puts a beam of light into the list of see-through things to draw, if it can be seen.
//   In:  r3 beam {+12 which part, +16 place, +28 radius}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822B7730, beam_submit, {
    uint32_t beam = ctx.r3.u32, location = TlsElement(ctx, tls::kBeams, Load32(beam + 16), 48);
    ctx.f1.f64 = Real(beam + 28);
    // Is it in the picture at all? Test a ball around it
    uint32_t result = Call(ctx, base, visible_shape_test_ball, Load32(kViewNotesPlace) + 160, location + 20);
    if (result == 0)
        return 0;
    // From the place to the system, and from that to the definition
    uint32_t system = TlsElement(ctx, tls::kBeamSystems, Load32(location + 8), 44);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(system + 16)) + 4) + Load32(beam + 12) * 520;
    ctx.f1.f64 = ctx.f2.f64 = Real(0x8202251C);  // 0.0
    // 0x822B7600 is the function that will draw it when it is its turn
    return Call(ctx, base, see_through_list_add, location + 20, 0u, 0u, uint32_t(Load8(definition + 58)), 0x822B7600u, beam, kNone);
})

// Keeps a chopper (a brute's bike) from falling over: its big wheel works like a spinning top. The faster it spins, the more the
// chopper's rolling to the side is slowed down.
//   In:  r3 {+4 how fast the wheel spins}; r4 vehicle; r5 {+8 how it is turned}
//   Out: r3 is what the last function left, or as it came
// (name after what it does; the kind of vehicle is known from vehicle_step, 0x820F1B88, and from its tag)
H3_REPLACE_INT(82378AF8, chopper_damp_roll, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t wheel = ctx.r3.u32, object = ctx.r4.u32, rotation = ctx.r5.u32 + 8;
    uint32_t definition = Load32(objects::RawTagAddress(Load32(Data(ctx, object))) + 884);
    // How fast the engine can turn at most. Without that there is nothing to do
    double fastest = Real(definition + 24);
    if (!(std::fabs(fastest) > Real(0x8203AA78)))  // 0.001
        return wheel;
    double step = Single(Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) / fastest), amount = Single(std::fabs(Real(wheel + 4)) * step);
    // +108: the "gyroscopic damping" of its tag
    double scale = Single(-(amount * Real(definition + 108) - Real(0x820221FC)));  // 1.0
    GuestFrame frame(ctx, base, 48);
    uint32_t velocity = frame.Address(0);
    // How does it turn now, seen from the vehicle itself? Slow down only the first number (rolling over), and turn it back
    Call(ctx, base, object_get_velocities, object, 0u, velocity);
    Call(ctx, base, matrix4x3_inverse_transform_vector, rotation, velocity, velocity);
    StoreFloat(velocity, Single(Real(velocity) * scale));
    Call(ctx, base, matrix4x3_transform_vector, rotation, velocity, velocity);
    return Call(ctx, base, object_set_velocities_and_wake, object, 0u, velocity);
})

// Whether all other consoles have caught up, so that the game can go on.
//   In:  r3 world {+8 kind, +24 state}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823BF610, simulation_players_are_ready, {
    uint32_t world = ctx.r3.u32, kind = Load32(world + 8);
    namespace worlds = h3::native::simulation_world;
    // In these kinds and states nobody has to be waited for
    if (worlds::IsClient(kind) || Load32(world + 24) != 4 || kind == worlds::kLocal || kind == worlds::kLocalFilm)
        return 1;
    GuestFrame frame(ctx, base, 32);
    uint32_t found = frame.Address(0), iterator = frame.Address(8);
    // Go through the connections of two kinds (20 is bits 2 and 4)
    Store32(iterator, 20);
    Store32(iterator + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, iterator, found)))
    {
        if (Load8(Load32(found) + 124) == 0)
            return 0;
    }
    return 1;
})

// Tries again to read or write players' data on Xbox Live after it has failed.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(823C6108, network_saves_retry, {
    uint32_t result = ctx.r3.u32;
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t save = kNetworkSavesUsers + i * 2336, waiting = save + 52, state = Load32(save + 48);
        // Only those in state 1 or 4
        if (Load8(save) == 0 || (state != 1 && state != 4))
            continue;
        result = Call(ctx, base, user_statistics_query_get_state, i);
        bool waits = Load8(waiting) != 0;
        // Its connection isn't ready: remember to wait
        if (result == 1)
        {
            if (!waits)
                Store8(waiting, 1);
            continue;
        }
        if (waits)
            Store8(waiting, 0);
        // A guest has no data of their own: they are done. (The upper bits of a guest's id are special)
        uint32_t id = Load16(save + 8);
        if ((id & 0xF) == 9 && (id & 0xC0) != 0)
        {
            Store32(save + 48, 3);
            Store32(save + 60, 0);
            result = Call(ctx, base, user_record_refresh, i);
        }
        else
        {
            Call(ctx, base, user_statistics_ask, i);
            // Note when it was tried
            result = ClockNow(ctx, base, system_milliseconds);
            Store32(save + 56, result);
        }
    }
    return result;
})

// Gives in which direction a place to shoot from looks, by the first two of its points.
//   In:  r3 zone; r4 which area (204 bytes each); r5 where to put the direction
//   Out: r3 = 1, or 0 when there are no points
// (name unconfirmed)
H3_REPLACE_INT(82510E20, scenario_path_get_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    int32_t list = int16_t(ctx.r3.u16), index = int16_t(ctx.r4.u16);
    uint32_t out = ctx.r5.u32;
    uint32_t paths = 0, path = 0;
    for (;; index = Short(path + 146))
    {
        // None of them has any
        if (index == -1)
            return 0;
        if (paths == 0)
            paths = Load32(Load32(Load32(kScenario) + 1824) + uint32_t(list * 20) + 12);  // the level's definition (the "scenario")
        path = paths + uint32_t(index * 204);
        if (int32_t(Load32(path + 192)) > 0)
            break;
    }
    // The two points (16 bytes each)
    uint32_t points = Load32(path + 196);
    GuestFrame frame(ctx, base, 64);
    uint32_t from = frame.Address(0), to = frame.Address(16);
    Call(ctx, base, ai_point_get_world_position, points, from);
    Call(ctx, base, ai_point_get_world_position, points + 16, to);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + i, Single(Real(to + i) - Real(from + i)));
    // Make it one long. f1 is the old length: 0 when the two are the same
    Call(ctx, base, vector3d_normalize, out);
    return ctx.f1.f64 > Real(0x8202251C) ? 1u : 0u;  // 0.0
})

// Sets two numbers that change how strong or large an effect is.
//   In:  r3 effect; r4 its definition, to be sure; f1 and f2 the numbers; r7 1 to use them at once
//   Out: r3 = 1, or 0 when the effect is gone
// (name unconfirmed)
H3_REPLACE_INT(8223B560, effect_system_set_scales, {
    uint32_t handle = ctx.r3.u32, tag = ctx.r4.u32, array = objects::TlsSlot(ctx, tls::kEffects), index = handle & 0xFFFF;
    bool now = True(ctx.r7.u32);
    double scales[] = {ctx.f1.f64, ctx.f2.f64};
    if (handle == kNone || int32_t(index) >= int32_t(Load32(array + 56)))
        return 0;
    uint32_t system = Load32(array + 68) + Load32(array + 36) * index;
    // The upper half of a handle has to be the element's number, or it is an old handle
    int32_t salt = Short(system);
    if (salt == 0 || salt != int32_t(handle) >> 16 || Load32(system + 8) != tag)
        return 0;
    // Flag 0x800: it has such numbers
    uint32_t flags = Load32(system + 4) | 0x800;
    Store32(system + 4, flags);
    // The next function sends some old bytes of the stack: give it the same stack as the original
    GuestFrame frame(ctx, base, 48);  // sub_82234688 sends what is on the stack
    if (now || (flags & 0x22) != 0)
        Call(ctx, base, effect_begin_playing, handle);
    StoreFloat(system + 76, scales[0]);
    StoreFloat(system + 80, scales[1]);
    return 1;
})

// Updates all beams of an effect.
//   In:  r3 effect {+20 the first place, +24 flags}; f1 seconds
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822B6DC0, beam_system_update_beams, {
    uint32_t effect = ctx.r3.u32;
    double delta = ctx.f1.f64;
    GuestFrame frame(ctx, base, 144);
    // The beams' numbers can depend on others (age, distance, ...). A record on the stack keeps those that are known
    uint32_t state = frame.Address(0);
    StoreFloat(state + 56, Real(0x8202251C));  // 0.0
    Store32(state, 0);
    Store32(state + 4, 0);
    Store32(state + 8, 0);
    Store32(state + 60, 2048);
    Store32(state + 64, Load32(0x828C442C));
    uint32_t result = Call(ctx, base, hud_cached_values_set_source, state, effect);
    // For each place...
    for (uint32_t handle = Load32(effect + 20); handle != kNone;)
    {
        uint32_t location = TlsElement(ctx, tls::kBeams, handle, 48);
        if (location != Load32(state + 4))
        {
            Store32(state + 4, location);
            result = Call(ctx, base, script_values_refresh, state, 0u);
        }
        // ... update each beam there
        for (uint32_t beam = Load32(location + 12); beam != kNone;)
        {
            uint32_t element = TlsElement(ctx, tls::kBeamsSecond, beam, 52);
            ctx.f1.f64 = delta;
            result = Call(ctx, base, beam_update_lengths, element, 0u, state);
            beam = Load32(element + 4);
        }
        handle = Load32(location + 4);
    }
    Store16(effect + 24, Load16(effect + 24) | 8);
    return result;
})

// Plays an animation's sounds and effects for a moment.
//   In:  r3 channel {+0 graph, +8 animation}; r4, r8 to r10 passed on; f1 to f3 times
//   Out: r3 is what the last function left, or the channel
// (name unconfirmed)
H3_REPLACE_INT(822FB790, animation_channel_sample, {
    uint32_t channel = ctx.r3.u32, owner = ctx.r4.u32, mask = ctx.r8.u32, events = ctx.r9.u32, out = ctx.r10.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    // Nothing plays
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
        return channel;
    uint32_t animation = Call(ctx, base, animation_graph_sound_get, objects::RawTagAddress(Load32(channel)), Load32(channel + 8));
    if (animation == 0)
        return 0;
    GuestFrame frame(ctx, base, 128);
    uint32_t both = frame.Address(16);
    // Which bones does it move? Only the events for those count
    uint32_t known = Call(ctx, base, effect_color_block_get, channel);
    if (!True(Call(ctx, base, node_masks_combine, known, mask, both)))
        both = 0;
    // The function has more arguments than registers; the rest go over the stack
    Store32(frame.Address(4), out);  // stack argument
    ctx.f1.f64 = f1;
    ctx.f2.f64 = f2;
    ctx.f3.f64 = f3;
    return Call(ctx, base, aiming_animation_apply, Load32(channel), owner, events, 0u, 0u, animation, 0u, both);
})

// Adds a contact to a list, for sounds and dust when objects hit each other.
//   In:  r3 list; r4 which entry (20 bytes each); r5 which group (52 bytes each); r6 contact
//   Out: r3 is what the last function left, or the list
// (name unconfirmed)
H3_REPLACE_INT(8233DFF8, contact_batch_fill, {
    uint32_t batch = ctx.r3.u32, index = ctx.r4.u32, place = ctx.r5.u32, contact = ctx.r6.u32, result = batch;
    uint32_t group = batch + place * 52, entry = batch + (index + 21) * 20;
    // Where, to which group it belongs, and how strong
    Store32(entry, Load32(contact + 36));
    Store32(entry + 4, Load32(contact + 40));
    uint32_t z = Load32(contact + 44);
    Store32(entry + 12, place);
    Store32(entry + 8, z);
    StoreFloat(entry + 16, Real(contact + 84));
    // The first one of its group: note what they have in common, and in which areas of the level they are
    if (Load32(group + 20) == 0)
    {
        Store32(group, Load32(contact));
        Copy12(group + 4, contact + 8);
        Store8(group + 16, Load8(contact + 136));
        Copy12(group + 24, contact + 36);
        Store16(group + 36, Load16(contact + 32));
        Store16(group + 38, Load16(contact + 34));
        ctx.f1.f64 = Real(0x82026484);  // 1.5
        result = Call(ctx, base, clusters_find_connected, uint32_t(Load16(group + 36)), group + 24, contact + 8, 4u, group + 40, 0u);
        Store32(group + 48, result);
    }
    Store32(group + 20, Load32(group + 20) + 1);
    return result;
})

// Sets a weapon back to how it is when it is new: its triggers, its barrels, and what it is doing.
//   In:  r3 weapon
//   Out: r3 is what sub_820E2C20<object_wake> left
// (name unconfirmed)
H3_REPLACE_INT(8234EA98, weapon_reset, {
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = objects::RawTagAddress(Load32(data));
    // The triggers (12 bytes each from +540, which is 45 times 12)
    for (int32_t i = 0; i < int32_t(Load32(definition + 1104)); ++i)
    {
        uint32_t trigger = data + uint32_t(i + 45) * 12;
        Store8(trigger, 0);
        Store16(trigger + 4, 0);
    }
    // The barrels
    for (int32_t i = 0; i < int32_t(Load32(definition + 1092)); ++i)
        Call(ctx, base, weapon_set_magazine_state, weapon, uint32_t(i), 0u);
    // The object may have been moved in memory: get its address again
    data = Data(ctx, weapon);
    Store16(data + 628, kNone);
    Store16(data + 630, kNone);
    StoreFloat(data + 632, Real(0x8202251C));  // 0.0
    Store32(data + 624, kNone);
    Store32(data + 636, kNone);
    Store32(data + 640, 0);
    return Call(ctx, base, object_wake, weapon);
})

// Works out where a unit will be after an animation, such as climbing into a vehicle.
//   In:  r3 unit; r4 name; r5 and r7 passed on; r6 1 for its own mode; r8 where to put the matrix
//   Out: r3 = 1, or 0 when there is no such animation
// (name unconfirmed)
H3_REPLACE_INT(82361D58, unit_get_animation_end, {
    uint32_t unit = ctx.r3.u32, name = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r7.u32, out = ctx.r8.u32;
    // 226 is "any"
    uint32_t mode = True(ctx.r6.u32) ? 1 : 226;
    GuestFrame frame(ctx, base, 112);
    uint32_t chosen = frame.Address(16);
    // The function has more arguments than registers; the rest go over the stack
    Store32(frame.Address(4), chosen);  // stack argument
    uint32_t data = Data(ctx, unit), state = data + uint32_t(Short(data + 336));
    Store16(chosen, kNone);
    Store16(chosen + 2, kNone);
    Call(ctx, base, object_animation_find, state, name, mode, 1u, a, b, frame.Address(48), frame.Address(32));
    if (Short(chosen + 2) < 0)
        return 0;
    // From the object to its model, and from that to the skeleton
    uint32_t model = Load32(objects::RawTagAddress(Load32(objects::RawTagAddress(Load32(data)) + 64)) + 12);
    ctx.f1.f64 = Real(0x8202251C);  // 0.0
    Call(ctx, base, animation_get_bone_matrix, Load32(state + 124), Load32(chosen), 0u, model != kNone ? objects::RawTagAddress(model) : 0u,
        out);
    return 1;
})

// Tells Xbox Live about the voices of players at other consoles, or something like it.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(824024A0, network_session_report_players, {
    GuestFrame frame(ctx, base, 48);
    uint32_t found = frame.Address(0);
    Store32(found, 0);
    uint32_t result = Call(ctx, base, active_session_find, found);
    if (!True(result))
        return result;
    uint32_t session = Load32(found), state = Load32(session + 0x679F8);
    // Only in a session that runs
    if (state < 4 || state >= 10)
        return result;
    uint32_t peers = session + 32, own = Load32(peers + 19060);
    // The number of the present game, in two halves
    uint32_t id[] = {0, 0};
    if (True(Call(ctx, base, game_in_progress)))
    {
        uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
        id[0] = Load32(game + 24);
        id[1] = Load32(game + 28);
    }
    Store32(found, id[0]);
    Store32(found + 4, id[1]);
    // Go through the players; leave out those at this console
    uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, peers);
    while (player != kNone)
    {
        uint32_t entry = peers + player * 312 + 4528, peer = Load32(entry + 12), count = Load32(entry + 128);
        if (peer != own && count != 0)
            Call(ctx, base, player_report_add, entry + 96, peers + peer * 280 + 40, entry + 232, found, count);
        player = Call(ctx, base, bit_vector16_next_set_4524, peers, player);
    }
    return player;
})

// Gives where an actor looks, from where it is.
//   In:  r3 actor; r4 where to put it
//   Out: r3 is what the last function left
// (name unconfirmed; it works with directions, not with velocities)
H3_REPLACE_INT(8251C5C8, actor_get_velocity, {
    uint32_t out = ctx.r4.u32, actor = Actor(ctx, ctx.r3.u32), object = Load32(actor + 20);
    // It drives: for some vehicles the vehicle's direction counts
    if (Load8(actor + 901) != 0 && Load32(actor + 912) != kNone)
    {
        object = Load32(actor + 912);
        uint32_t header = Header(ctx, object);
        if (Load8(header + 3) == 1 && (Load32(objects::RawTagAddress(Load32(Load32(header + 12))) + 780) & 8) != 0)
            return Call(ctx, base, object_get_orientation, object, out, 0u);
    }
    Copy12(out, Data(ctx, object) + 424);
    return Call(ctx, base, object_limit_direction, object, out, 0u);
})

// Lets a clump (a group of actors near each other) know something new, and with it all of its actors.
//   In:  r3 clump; r4 what (a "prop")
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82557230, actor_clump_add_prop, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t prop = ctx.r4.u32, clump = TlsElement(ctx, tls::kClumps, ctx.r3.u32, 264), element = TlsElement(ctx, tls::kProps, prop, 196);
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Hang it in front of the clump's list
    Store32(element + 28, Load32(clump + 28));
    double least = Real(clump + 48);
    Store32(clump + 28, prop);
    double value = Real(element + 12);
    // Remember the nearest one's distance
    if (least > value)
        StoreFloat(clump + 48, value);
    // Every actor gets a record of its own about it
    for (uint32_t actor = Load32(clump + 32); actor != kNone;)
    {
        uint32_t next = Load32(Actor(ctx, actor) + 112);
        uint32_t reference = Call(ctx, base, prop_reference_new, prop);
        result = reference;
        if (reference != kNone)
        {
            element = TlsElement(ctx, tls::kProps, prop, 196);
            // Hang that one in front of the prop's list
            uint32_t added = TlsElement(ctx, tls::kPropReferences, reference, 60), head = Load32(element + 32);
            // The one that was first gets a link back to the new one
            if (head != kNone)
                Store32(TlsElement(ctx, tls::kPropReferences, head, 60) + 48, reference);
            Store32(added + 44, head);
            Store32(element + 32, reference);
            Store32(added + 12, prop);
            result = Call(ctx, base, prop_reference_attach_to_actor, actor, reference);
        }
        actor = next;
    }
    return result;
})

// Has an actor look where it goes.
//   In:  r3 actor; r4, r5 and r6 passed on
//   Out: r3 is what sub_8256CFB0<actor_steer_toward> left
// (name unconfirmed)
H3_REPLACE_INT(8256D068, actor_move_by_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, actor = Actor(ctx, handle);
    double none = Real(0x8202251C);  // 0.0
    GuestFrame frame(ctx, base, 80);
    uint32_t direction = frame.Address(0);
    bool known = false;
    // A direction is known already: make it flat and one long
    if ((Load32(actor + 1720) & 2) == 0)
    {
        // It wants to look at something: work out where that is
        if (Short(actor + 1512) >= 3)
            known = True(Call(ctx, base, actor_get_direction_to_goal, actor + 1516, handle, 1u, 0u, direction, 0u, 0u));
    }
    else
    {
        StoreFloat(direction + 8, none);
        Store32(direction, Load32(actor + 2068));
        Store32(direction + 4, Load32(actor + 2072));
        Call(ctx, base, vector3d_normalize, direction);
        known = ctx.f1.f64 != none;
    }
    // Otherwise straight ahead
    if (!known)
        Copy12(direction, actor + 940);
    ctx.f1.f64 = none;
    return Call(ctx, base, actor_steer_toward, handle, a, 0u, b, direction, c);
})
