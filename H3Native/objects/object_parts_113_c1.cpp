// More small functions from many places: scripted movements, players in an actor's way, damage, the network, scripts, input
// in the menus, choosing which sound has to stop, boarding vehicles, memory, the display's measures, contacts.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208B370, controller_get_output_user);
H3_GAME_FUNCTION(8208B418, output_user_count_clamped);
H3_GAME_FUNCTION(8208C9A8, menu_pages_give_controller);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AB278, script_thread_run);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B56D0, unit_has_enemy_rider);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820B6938, actor_choose_next_behavior);
H3_GAME_FUNCTION(820B7B98, actor_command_script_is_busy);
H3_GAME_FUNCTION(820C3870, actor_get_cover_properties);
H3_GAME_FUNCTION(820D10F0, way_get_distance_to_object);
H3_GAME_FUNCTION(820D4560, hs_thread_cursor_reset);
H3_GAME_FUNCTION(820D45D0, hs_thread_array_cursor_next);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D4E10, hs_thread_waits_for_command_scripts);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820D5140, actor_find_command_script);
H3_GAME_FUNCTION(820D5218, object_lists_collect_garbage);
H3_GAME_FUNCTION(820D63F8, game_time_timer_update);
H3_GAME_FUNCTION(820D7A80, ai_target_pick);
H3_GAME_FUNCTION(820D7D58, unit_aim_at_target);
H3_GAME_FUNCTION(820D8058, unit_set_aiming_and_looking);
H3_GAME_FUNCTION(820F58A8, sorted_list_find);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82101748, sorted_list_insert);
H3_GAME_FUNCTION(821018A0, datum_new_at_index);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(82104E90, havok_body_get_property_2004);
H3_GAME_FUNCTION(82104F30, object_update_contacts);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(8210FB00, eased_movement_get_part);
H3_GAME_FUNCTION(82119CD8, game_state_read_at_56);
H3_GAME_FUNCTION(82119D60, game_state_read_at_60);
H3_GAME_FUNCTION(82122F80, network_session_update);
H3_GAME_FUNCTION(821238A8, network_connections_update);
H3_GAME_FUNCTION(82126978, file_transfers_update);
H3_GAME_FUNCTION(82126AC8, simulation_view_flush);
H3_GAME_FUNCTION(82131060, screen_get_rectangle);
H3_GAME_FUNCTION(821364B0, hud_get_number);
H3_GAME_FUNCTION(82137AA8, recording_use_ended);
H3_GAME_FUNCTION(8219F6E8, game_state_write_at_56);
H3_GAME_FUNCTION(8219F780, game_state_write_at_60);
H3_GAME_FUNCTION(821EC740, datum_initialize);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);
H3_GAME_FUNCTION(82286E08, cache_delete_entry);
H3_GAME_FUNCTION(822FA1E0, sound_channel_end);
H3_GAME_FUNCTION(82353AC8, vehicle_get_turret_physics_state);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(824095C0, shared_things_apply_changes);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(82489AF0, widget_takes_controller);
H3_GAME_FUNCTION(8251B100, actor_could_use_seat);
H3_GAME_FUNCTION(8251B1D8, vehicle_gun_reaches_target);
H3_GAME_FUNCTION(8252A618, behavior_choose_from_list);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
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

    // An element of the data array at `array`, `size` bytes each.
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

    // The record of an AI character: 2700 bytes each
    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    // Copies 8 bytes. Reads everything first, so that both places may overlap
    void Copy8(uint32_t to, uint32_t from)
    {
        uint32_t high = Load32(from), low = Load32(from + 4);
        Store32(to, high);
        Store32(to + 4, low);
    }

    // Copies 12 bytes, usually x, y and z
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

    void ClearBit(uint32_t words, int32_t bit)
    {
        // >> 5 picks the word (32 bits in each), & 31 the bit
        uint32_t word = words + uint32_t(bit >> 5) * 4;
        Store32(word, Load32(word) & ~(1u << (bit & 31)));
    }

    // The object that a physics body belongs to, or 0
    uint32_t OwnerOf(uint32_t body)
    {
        // A byte says how far before or after this its owner's data is
        return Load8(body + 24) == 1 ? body + uint32_t(int32_t(int8_t(Load8(body + 16)))) : 0;
    }

    // Whether a game runs
    bool GameRuns(uint32_t game)
    {
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }
}

// Moves a biped that is controlled by a script or a cutscene.
//   In:  r3 {+32 which place of the level it goes to, or -1}; r4 biped
//   Out: r3 = 1, or 0 when it isn't controlled
// (name unconfirmed)
H3_REPLACE_INT(820D7948, recorded_animation_apply, {
    uint32_t animation = ctx.r3.u32, unit = ctx.r4.u32, data = Data(ctx, unit);
    // Flag 0x80: it is controlled
    if ((Load16(data + 1096) & 0x80) == 0)
        return 0;
    // Not on a client: the host tells it how it moves
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kClient)
    {
        int32_t place = int32_t(Load32(animation + 32));
        // There is no such place: end it. 0xFF7F is all bits except 0x80
        if (place != -1 && (place < 0 || place >= int32_t(Load32(Load32(kScenario) + 608))))  // the level's definition (the "scenario")
        {
            Store32(animation + 32, kNone);
            Store16(data + 1096, Load16(data + 1096) & 0xFF7F);
            return 0;
        }
        Call(ctx, base, ai_target_pick, animation, unit);
        Call(ctx, base, unit_aim_at_target, animation, unit);
    }
    // Two flags of the movement have another place there
    uint32_t flags = Load16(data + 1096), control = Load32(data + 392) & ~0xC0000u;
    Store32(data + 392, control | ((flags & 0x100) != 0 ? 0x40000 : 0) | ((flags & 0x200) != 0 ? 0x80000 : 0));
    Call(ctx, base, unit_set_aiming_and_looking, unit, data + 1896, data + 1896);
    return 1;
})

// Works out how far away the nearest player is that an actor would walk into. It then slows down or walks around.
//   In:  r3 actor {+856 where it is, +1416 the result}; r4 its way {+80 direction, +108, +116 whether it moves}
//   Out: r3 = 0, or as it came
// (name unconfirmed)
H3_REPLACE_INT(820D0FB8, actor_update_player_in_path, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kOne = 0x820221FC;  // 1.0
    uint32_t handle = ctx.r3.u32, path = ctx.r4.u32, actor = Actor(ctx, handle);
    // Begin with 0: nobody
    StoreFloat(actor + 1416, Real(kOne + 800));
    if (Load8(path + 116) == 0 || Load32(actor + 20) == kNone)
        return handle;
    double farthest = Real(kOne - 2920), nearest = farthest, one = Real(kOne);
    uint32_t argument = Load32(path + 108);
    GuestFrame frame(ctx, base, 96);
    // Set up a cursor over all players on the stack
    uint32_t place = frame.Address(0), iterator = frame.Address(20);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, tls::kPlayers));
    for (uint32_t player = Call(ctx, base, data_iterator_next, iterator); player != 0; player = Call(ctx, base, data_iterator_next,
        iterator))
    {
        uint32_t unit = Load32(player + 40);
        if (unit == kNone)
            continue;
        Call(ctx, base, object_get_origin, unit, place);
        // By Pythagoras
        double x = Single(Real(place) - Real(actor + 856)), z = Single(Real(place + 8) - Real(actor + 864)),
            y = Single(Real(place + 4) - Real(actor + 860));
        double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        // How far can it go before it touches this one? The answer is in f1
        Call(ctx, base, way_get_distance_to_object, path, path + 80, argument, unit);
        if (ctx.f1.f64 > Single(distance - one) && nearest > distance)
            nearest = distance;
    }
    // There was one
    if (!(nearest == farthest))
        StoreFloat(actor + 1416, nearest);
    return 0;
})

// Gives how strongly a kind of damage hurts somebody, by who does it and who gets it. The globals have a table for
// that.
//   In:  r3 and r4 two keys (the general kind and the special one); r5 and r6 two more
//   Out: f1 = the factor
// (name unconfirmed)
H3_REPLACE_FLOAT(820F5770, game_globals_get_damage_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCompare = 0x82337698;  // the function that compares two entries
    const uint32_t keys[] = {ctx.r3.u32, ctx.r4.u32}, secondKeys[] = {ctx.r5.u32, ctx.r6.u32};
    double scale = Real(0x820221FC);  // 1.0
    // One of the campaign's options (a skull) has a second table
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals), options = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
    uint32_t table = Load32(Load32(kGameGlobalsTag) + 216) + ((options & 0x80) != 0 ? 12 : 0);
    GuestFrame frame(ctx, base, 96);
    for (uint32_t key : keys)
    {
        Store32(frame.Address(0), key);
        // Find the key. The table is sorted; 0x82337698 is the function that compares two entries
        uint32_t index = Call(ctx, base, sorted_list_find, frame.Address(0), Load32(table + 4), Load32(table), 16u, kCompare, 0u);
        if (index == kNone)
            continue;
        uint32_t entry = Load32(table + 4) + index * 16;
        for (uint32_t second : secondKeys)
        {
            Store32(frame.Address(4), second);
            index = Call(ctx, base, sorted_list_find, frame.Address(4), Load32(entry + 8), Load32(entry + 4), 8u, kCompare, 0u);
            if (index != kNone)
                // All that are found are multiplied
                scale = Single(Real(Load32(entry + 8) + index * 8 + 4) * scale);
        }
    }
    return float(scale);
})

// Does the network's work for a frame: receives, goes on with all sessions, and sends.
//   In:  nothing
//   Out: r3 = the time, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82122E40, network_update, {
    if (Load8(kNetworkIsReady) == 0)
        return ctx.r3.u32;
    // It is being worked on. Hold the clock, so that all of it happens at the same time
    Store8(kNetworkIsReady + 1, 1);
    Store8(kClockIsHeld, 1);
    Store32(kClockIsHeld + 4, Call(ctx, base, system_milliseconds));
    // The three sessions
    for (uint32_t i = 0; i < 3; ++i)
        Call(ctx, base, network_session_update, Load32(kNetworkMessageGates + 12) + i * 0x68378);
    Call(ctx, base, network_connections_update, Load32(kNetworkMessageGates + 8));
    if (Load8(kSimulation + 3) == 0)
    {
        uint32_t world = Load32(kSimulation + 20), kind = Load32(world + 8);
        // In a match for which this console is the host
        if (kind != h3::native::simulation_world::kNone && True(Call(ctx, base, game_in_progress)) && kind == h3::native::simulation_world::kDistributedHost)
            Call(ctx, base, shared_things_apply_changes, Load32(world + 4) + 4248);
    }
    Call(ctx, base, file_transfers_update);
    Call(ctx, base, simulation_view_flush, Load32(kNetworkMessageGates));
    // Let the clock go on
    Store8(kClockIsHeld, 0);
    uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(kClockIsHeld + 4, now);
    Store8(kNetworkIsReady + 1, 0);
    return now;
})

// Looks for games in the local network, and forgets those that don't answer any more.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(820905F8, session_tracker_update, {
    if (Load8(kLocalSearch + 12) == 0)
        return ctx.r3.u32;
    uint32_t last = Load32(kLocalSearch + 16), result = ClockNow(ctx, base, system_milliseconds);
    // Every 2 seconds ask everybody: "who has a game?"
    if (int32_t(result - last) > 2000)
    {
        GuestFrame frame(ctx, base, 96);
        uint32_t message = frame.Address(0), address = frame.Address(16);
        for (uint32_t i = 0; i < 16; i += 4)
            Store32(message + i, 0);
        Store16(address + 18, 4);
        Store16(message, 7);
        // To all addresses, port 1001
        Store32(address, kNone);
        Store16(address + 16, 1001);
        Copy8(message + 8, kLocalSearch + 24);
        Call(ctx, base, view_add_message, Load32(kLocalSearch + 8), address, 2u, 16u, message);
        result = ClockNow(ctx, base, system_milliseconds);
        Store32(kLocalSearch + 16, result);
    }
    // Not heard of for 4 seconds: empty its place
    for (int32_t i = 0; i < int32_t(Load32(kLocalSearch + 32)); ++i)
    {
        uint32_t found = Load32(kLocalSearch + 36) + uint32_t(i) * 5120;
        // This place is empty
        if (Load8(found) == 0)
            continue;
        // When was it heard of the last time, in milliseconds?
        uint32_t heard = Load32(found + 4);
        result = ClockNow(ctx, base, system_milliseconds);
        if (int32_t(result - heard) <= 4000)
            continue;
        result = Call(ctx, base, memory_fill, found, 0u, 5120u);
        Store8(kLocalSearch + 13, 1);
    }
    return result;
})

// For scripts: compares two values ("=" and "!=").
//   In:  r3 which of the two functions; r4 the script's thread; r5 whether it has just begun
//   Out: r3 is what sub_820AB8A0<hs_thread_return> left, or 0 while the values are not known yet
// (name unconfirmed)
H3_REPLACE_INT(820AB760, hs_evaluate_equality, {
    uint32_t function = ctx.r3.u32, thread = ctx.r4.u32, isFirstTime = ctx.r5.u32, element = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
    uint32_t nodes = Load32(Load32(kScriptNodes) + 68);  // the kinds of states, 24 bytes each
    auto node = [&](uint32_t handle) { return nodes + (handle & 0xFFFF) * 24; };
    // The expression it works on, and the type of its first argument
    uint32_t call = node(Load32(element + uint32_t(Short(element + 16)) + 36));
    uint32_t type = Load16(node(Load32(node(Load32(call + 16)) + 8)) + 4);
    GuestFrame frame(ctx, base, 48);
    uint32_t value = frame.Address(0);
    Store16(value + 2, type);
    Store16(value, type);
    uint32_t arguments = Call(ctx, base, script_arguments_evaluate, thread, 2u, value, isFirstTime);
    if (arguments == 0)
        return 0;
    // A table says how many bytes each type has
    int32_t size = Short(0x820341C8 + uint32_t(int32_t(int16_t(type))) * 2);
    Store32(value, 0);
    bool same = true;
    // Compare byte by byte
    for (int32_t i = 0; i != size && same; ++i)
        same = Load8(arguments + uint32_t(i)) == Load8(arguments + 4 + uint32_t(i));
    // Function 14 is "not the same"
    Store8(value, (int16_t(function) == 14 ? !same : same) ? 1 : 0);
    return Call(ctx, base, hs_thread_return, thread, Load32(value));
})

// Lets two counters go down slowly that slow somebody down who leaves games all the time (or votes too often).
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed; what they count is a guess)
H3_REPLACE_INT(82119B98, online_activity_countdowns_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t isPlayback = Call(ctx, base, game_is_playback);
    // Not while a saved film is played
    if (True(isPlayback))
        return isPlayback;
    constexpr uint32_t kSettings = kNetworkSettings + 4880;  // the network connections
    uint32_t now = Call(ctx, base, system_milliseconds);
    // The two counters are kept in the player's profile
    int32_t first = int32_t(Call(ctx, base, game_state_read_at_56)), second = int32_t(Call(ctx, base, game_state_read_at_60));
    isPlayback = uint32_t(second);
    uint32_t elapsed = now - Load32(kLastBetrayal);
    // Is it time for one less?
    if (first > 0 && int32_t(elapsed) >= 0 && elapsed > Load32(kSettings))
    {
        Store32(kLastBetrayal, now);
        --first;
        isPlayback = Call(ctx, base, game_state_write_at_56, uint32_t(first));
        // Low enough: take the notice away for all four players
        if (Single(double(first)) < Real(kSettings + 8))
        {
            for (uint32_t i = 0; i < 4; ++i)
            {
                Store8(kUserSettings + i * 28 + 7, 0);
                isPlayback = Call(ctx, base, user_send_looks, i);
            }
        }
    }
    if (second > 0 && now - Load32(kLastBetrayal + 4) > Load32(kSettings + 4))
    {
        Store32(kLastBetrayal + 4, now);
        isPlayback = Call(ctx, base, game_state_write_at_60, uint32_t(second - 1));
    }
    // And something else that ends after 10 seconds
    int32_t started = int32_t(Load32(kLastBetrayal + 12));
    if (started > 0 && int32_t(now - uint32_t(started)) >= 10000)
        Store32(kLastBetrayal + 12, 0);
    Store32(kLastBetrayal + 8, now);
    return isPlayback;
})

// Gives what the lobby is set to: campaign, multiplayer, Forge, theater...
//   In:  nothing
//   Out: r3 = the mode, 0 when it isn't known
// (name unconfirmed)
H3_REPLACE_INT(8208D9C8, network_get_game_mode, {
    uint32_t mode = Load32(0x8280A6C0);
    // Without the network, what was set here counts
    if (Load8(kLifeCycle) == 0)  // the network games: whether there are any, +88 the first
        return mode;
    uint32_t session = Load32(kLifeCycle + 88);
    if (session == 0 || Load32(session + 0x679F8) == 0 || mode != 0)
        return mode;
    if (EstablishedSession() == 0)
        return 0;
    uint32_t own = session + 20232 + 0x60910, group = session + 20232 + 0x60A10;
    // Is this console the host? Then it knows it itself
    bool host = Load32(session + 40) != kNone && Load32(session + 19092) == Load32(session + 44);
    if (host && (Load32(own + 40) & 1) != 0)
        return Load32(own + 48 + 92);
    // Otherwise what the host has told
    if ((Load32(group + 40) & 1) == 0 || Load32(group + 48 + 8) != 0)
        return 0;
    return Load32(group + 48 + 92) == 1 ? 1u : 0u;
})

// Gives the next press of a button for the menus.
//   In:  r3 manager; r4 which controller, or 255 for any; r5 where to put which player, or 0
//   Out: r3 = the event, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208C860, event_manager_get_input, {
    uint32_t manager = ctx.r3.u32, controller = ctx.r4.u32, out = ctx.r5.u32;
    if (out != 0)
        Store32(out, 4);
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    // In the main menu there is only one list for all (4)
    if (GameRuns(game) && Load32(game + 16) == 3)
        return Call(ctx, base, menu_pages_give_controller, manager, controller, 4u);
    // In a game: first the list for all...
    uint32_t event = Call(ctx, base, menu_pages_give_controller, manager, 255u, 4u), user = 0;
    if (event != 0)
        return True(Call(ctx, base, widget_takes_controller, event, controller)) ? event : 0u;
    // ... then the player's own
    if (controller == 255)
    {
        // Any controller: ask one player after the other, and take the first event
        for (user = 0; user < 4; ++user)
        {
            event = Call(ctx, base, menu_pages_give_controller, manager, 255u, user);
            if (event != 0)
                break;
        }
        if (event == 0)
            return 0;
    }
    else
    {
        // Which player uses this controller?
        user = Call(ctx, base, controller_get_output_user, controller);
        event = Call(ctx, base, menu_pages_give_controller, manager, controller, user);
    }
    // Tell the caller which player it was
    if (out != 0)
        Store32(out, user);
    return event;
})

// Finds a sound that has to stop so that a new one can play, when there are too many of its kind.
//   In:  r3 the new sound; r4 the channels that could be used; r5 how many
//   Out: r3 = channel, or -1
// (name unconfirmed)
H3_REPLACE_INT(8213B968, sound_find_channel_to_steal, {
    uint32_t list = ctx.r4.u32, sounds = Load32(kPlayedSounds), own = Element(sounds, ctx.r3.u32, 192), found = kNone;
    int32_t count = int16_t(ctx.r5.u32), oldest = 0;
    if (count <= 0)
        return kNone;
    // Its class says for how long a sound may not be stopped (152 bytes for each class)
    uint32_t soundClass = uint32_t(int32_t(int8_t(Load8(objects::RawTagAddress(Load32(own + 12)) + 2)))) * 152;
    uint32_t time = Load32(Load32(kSoundSystem) + 168), globals = Load32(kGameGlobalsTag), channels = Load32(kSoundChannels);
    uint32_t classes = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        uint32_t index = Load16(list + uint32_t(i) * 2);
        uint32_t other = Element(sounds, Load32(channels + uint32_t(int32_t(int16_t(index))) * 36), 192);
        // How long has this one been playing?
        int32_t age = int32_t(time - Load32(other + 148));
        int32_t limit = int32_t(Load32(Load32(objects::RawTagAddress(Load32(classes + 12)) + 4) + soundClass + 4));
        // Long enough, and longer than the others; or the new one is more important; or only the new one belongs to
        // an object
        if ((age >= limit && age > oldest) || int8_t(Load8(own + 168)) > int8_t(Load8(other + 168)) ||
            (Load32(other + 16) == kNone && Load32(own + 16) != kNone))
        {
            found = index;
            oldest = age;
        }
    }
    return found;
})

// Whether an actor can get into a vehicle.
//   In:  r3 actor; r4 vehicle; r5 1 to look at the seats, too; r6 1 to look at the way there, too
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B5580, actor_can_board_vehicle, {
    uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, seats = ctx.r5.u32, way = ctx.r6.u32, actor = Actor(ctx, handle);
    // It sits in it already: no need to look at the way
    if (Load32(actor + 904) == vehicle)
        way = 0;
    // It is destroyed, or enemies are in it
    if ((Load32(Data(ctx, vehicle) + 276) & 4) != 0 || True(Call(ctx, base, unit_has_enemy_rider, vehicle, uint32_t(Short(actor + 32)))))
        return 0;
    if (True(way) && !True(Call(ctx, base, actor_could_use_seat, handle, vehicle)))
        return 0;
    // Kind 5 is a turret: is it any use against the target?
    if (True(seats) && Call(ctx, base, vehicle_get_physics_type, vehicle) == 5
        && !True(Call(ctx, base, vehicle_gun_reaches_target, handle, vehicle, Load32(actor + 1196)))) return 0;
    // Its squad's task can forbid it
    uint32_t squad = Load32(actor + 48);
    if (squad == kNone)
        return 1;
    uint32_t point = Call(ctx, base, objective_task_get, TlsElement(ctx, tls::kSquads, squad, 176));
    return point == 0 || (Load16(point + 2) & 4) == 0 ? 1u : 0u;
})

// Takes a free element of an array, but only one within a range of numbers.
//   In:  r3 array; r4 first number; r5 how many; r6 1 to empty it
//   Out: r3 = the element's handle, or NONE when all are taken
// (name unconfirmed)
H3_REPLACE_INT(820F7848, data_array_new_in_range, {
    uint32_t array = ctx.r3.u32, clear = ctx.r6.u32;
    int32_t index = int32_t(ctx.r4.u32), end = int32_t(ctx.r4.u32 + ctx.r5.u32), used = int32_t(Load32(array + 56));
    auto word = [&](int32_t bit) { return Load32(array + 72) + uint32_t(bit >> 5) * 4; };
    // The first one whose bit isn't set. >> 5 picks the word (32 bits in each), & 31 the bit
    while (index < (end < used ? end : used) && (Load32(word(index)) & (1u << (index & 31))) != 0)
        ++index;
    if (index >= end || index == -1)
        return kNone;
    uint32_t element = Load32(array + 68) + Load32(array + 36) * uint32_t(index);
    // Take it, and count
    Store32(word(index), Load32(word(index)) | (1u << (index & 31)));
    Store32(array + 60, Load32(array + 60) + 1);
    if (int32_t(Load32(array + 56)) <= index)
        Store32(array + 56, uint32_t(index) + 1);
    if (True(clear))
    {
        Call(ctx, base, memory_fill, element, 0u, Load32(array + 36));
        // The next number for the handle's upper half: from 0x8000 to 0xFFFE, then again from the start
        if (Load16(array + 66) == 0xFFFF)
            Store16(array + 66, 0x8000);
        Store16(element, Load16(array + 66));
        Store16(array + 66, Load16(array + 66) + 1);
    }
    else
        Call(ctx, base, datum_initialize, array, element);
    // The handle: that number above, the element's number below
    return uint32_t(Load16(element)) << 16 | uint32_t(index);
})

// Starts something that goes from 0 to 1, or back, in a certain time (zooming, for example).
//   In:  r3 {+0 how far, +4 time, +10 1 when it goes back}; r4 1 to go back; f1 time
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8211A2E8, interpolator_start, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t state = ctx.r3.u32, result = state;
    bool falling = True(ctx.r4.u32);
    double time = ctx.f1.f64, zero = Real(0x8202251C), least = Real(0x8202251C + 9200);  // 0.0
    if (time > least)
    {
        double old = Real(state + 4);
        bool running = !(old == zero);
        // It does so already
        if (running && (ctx.r4.u32 & 0xFF) == uint32_t(Load16(state + 10) & 1) && ppc::Abs(Single(time - old)) < least)
            return result;
        double value = falling ? zero : time;
        // It did the other one: begin from where it is now, so that nothing jumps
        if (running)
        {
            Call(ctx, base, eased_movement_get_part, state);
            value = Single(ctx.f1.f64 * time);
        }
        StoreFloat(state, value);
        StoreFloat(state + 4, time);
        Store16(state + 10, falling ? 1 : 0);
        result = Call(ctx, base, game_time_timer_update, state);
        if (True(result))
            return result;
    }
    // Without any time it is done at once
    StoreFloat(state, zero);
    StoreFloat(state + 4, zero);
    Store16(state + 10, 0);
    return result;
})

// Whether a script still has to wait because the actors it has given orders to aren't done.
//   In:  r3 the script's thread {+8 when it goes on; -3 means "when they are done", +32 which actors}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820D4E10, hs_thread_waits_for_command_scripts, {
    uint32_t thread = ctx.r3.u32, element = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
    if (Load32(element + 8) != 0xFFFFFFFD || Load32(element + 32) == 0)
        return 0;
    GuestFrame frame(ctx, base, 144);
    // Go through these actors
    uint32_t iterator = frame.Address(0);
    Call(ctx, base, ai_reference_search_begin, Load32(element + 32), iterator);
    while (Call(ctx, base, squad_actors_iterator_next, iterator) != 0)
    {
        uint32_t script = Call(ctx, base, actor_find_command_script, Load32(iterator), thread, 0u);
        // This one doesn't do anything for this script
        if (script == kNone)
            continue;
        // It can do three things at once (moving, looking, ...), a swarm's only one (44 bytes each)
        uint32_t parts = TlsElement(ctx, tls::kCommandScripts, script, 392), count = Load8(Actor(ctx, Load32(iterator)) + 7) != 0 ? 1 : 3;
        for (uint32_t i = 0; i < count; ++i)
        {
            if ((Load8(parts + i * 44 + 37) & 2) != 0
                && True(Call(ctx, base, actor_command_script_is_busy, Load32(iterator), script, 1u << i))) return 1;
        }
    }
    return 0;
})

// Chooses the measures for the display (HUD) on the screen: by how many players share it, and how wide it is.
//   In:  r3 player at this console
//   Out: r3 = 0 to 7
// (name unconfirmed)
H3_REPLACE_INT(82130F10, chud_get_aspect_layout, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t user = ctx.r3.u32;
    // Not a wide screen
    bool normal = Load32(Call(ctx, base, video_mode_get) + 12) == 0;
    int32_t players = int32_t(Call(ctx, base, output_user_count_clamped));
    uint32_t outputUser = Call(ctx, base, controller_get_output_user, Call(ctx, base, signed_in_user_find, user));
    // Alone, half of the screen, or a quarter. With three players the first one has a half
    uint32_t size = players <= 1 ? 0 : players < 3 || (players == 3 && outputUser == 0) ? 1 : 2;
    // The usual screen: one of these three sizes
    static constexpr uint32_t kNormal[] = {3, 5, 7};
    if (normal)
        return kNormal[size];
    // Otherwise it depends on how wide the picture is. Ask how large the screen is
    GuestFrame frame(ctx, base, 48);
    uint32_t bounds = frame.Address(0);
    Call(ctx, base, screen_get_rectangle, bounds);
    double height = Single(double(Short(bounds + 4))), width = Single(double(Short(bounds + 6)));
    static constexpr uint32_t kNarrow[] = {2, 5, 6};
    static constexpr uint32_t kWide[] = {0, 1, 4};
    // Compare width and height as squares: that saves a square root
    bool narrow = Single(width * width) < Single(Single(height * height) * Real(0x82058984));  // 2.37037
    return narrow ? kNarrow[size] : kWide[size];
})

// Takes a piece of memory in a store for data that can be loaded again: what is in the way there gets thrown out.
//   In:  r3 store {+72 first piece, +112 all pieces (24 bytes each)}; r4 a handle to use, or NONE; r5 one that can
//        go; r6 where {+0 the piece before, +8 address}; r7 size
//   Out: r3 = the piece
// (name unconfirmed)
H3_REPLACE_INT(821015F0, block_heap_take, {
    uint32_t heap = ctx.r3.u32, handle = ctx.r4.u32, spare = ctx.r5.u32, place = ctx.r6.u32, size = ctx.r7.u32;
    // Begin behind the piece before
    uint32_t block = Load32(place) != kNone ? Load32(Element(Load32(heap + 112), Load32(place), 24) + 12) : Load32(heap + 72);
    while (block != kNone)
    {
        uint32_t element = Element(Load32(heap + 112), block, 24), address = Load32(element + 8), next = Load32(element + 12);
        // This one isn't in the way any more
        if (address >= Load32(place + 8) + size || Load32(element + 4) + address <= Load32(place + 8))
            break;
        Call(ctx, base, cache_delete_entry, heap, block, 1u);
        block = next;
    }
    uint32_t blocks = Load32(heap + 112);
    // All numbers for pieces are taken: throw out one that can go
    if (Load32(blocks + 60) == Load32(blocks + 32) && spare != kNone)
    {
        if (Load32(place) == spare)
            Store32(place, Load32(Element(blocks, spare, 24) + 16));
        Call(ctx, base, cache_delete_entry, heap, spare, 1u);
    }
    blocks = Load32(heap + 112);
    // Take a number, and enter the piece
    uint32_t taken = handle == kNone ? Call(ctx, base, datum_new, blocks) : Call(ctx, base, datum_new_at_index, blocks, handle);
    Call(ctx, base, sorted_list_insert, heap, place, size, taken);
    return taken;
})

// The physics calls this when two bodies begin to touch. Tells the one that wants to know.
//   In:  r4 the event {+0 and +4 the two bodies, +8 whose event it is}
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82104CE8, physics_contact_added_callback, {
    uint32_t event = ctx.r4.u32, owners[] = {OwnerOf(Load32(event)), OwnerOf(Load32(event + 4))};
    if (owners[0] == 0 || owners[1] == 0)
        return ctx.r3.u32;
    // To which bodies of the game do they belong, and which part of them is it?
    uint32_t components[] = {Call(ctx, base, havok_body_get_object, owners[0]), Call(ctx, base, havok_body_get_object, owners[1])};
    uint32_t bodies[] = {Call(ctx, base, havok_body_get_index, owners[0]), Call(ctx, base, havok_body_get_index, owners[1])};
    uint32_t own = Load32(event + 8) == owners[0] ? 0 : 1, other = 1 - own;
    uint32_t element = Element(Load32(kPhysicsBodies), components[own], 144);  // the physics bodies, 144 bytes each
    // This one doesn't want to know
    if ((Load32(element + 4) & 1) == 0)
        return bodies[1];
    // What does the other one consist of?
    uint32_t material = Call(ctx, base, havok_body_get_property_2004, owners[other]);
    return Call(ctx, base, object_update_contacts, Load32(element + 32) + bodies[own] * 72, event, material, components[own],
        components[other], bodies[own], bodies[other]);
})

// Chooses what an actor does, one level down: a behavior such as "fight" has a list of others ("shoot", "take
// cover").
//   In:  r3 actor {+628 what it does at each level}; r4 level, 0 to 7; r5 passed on
//   Out: r3 = the behavior, -1 for none
// (name unconfirmed)
H3_REPLACE_INT(820B67E0, actor_behavior_choose_child, {
    uint32_t handle = ctx.r3.u32, level = ctx.r4.u32, settings = ctx.r5.u32, actor = Actor(ctx, handle);
    int32_t index = int16_t(level);
    if (index < 0 || index >= 8)
        return kNone;
    uint32_t state = actor + uint32_t(Short(actor + 628 + uint32_t(index) * 2)) + 116;
    GuestFrame frame(ctx, base, 96);
    uint32_t choice = frame.Address(16);
    // Somebody else may have chosen already; -3 is "nothing at all"
    uint32_t wanted = Call(ctx, base, actor_choose_next_behavior, handle, level, settings, choice);
    if (int16_t(wanted) == -3)
        return kNone;
    // A table says for each behavior and kind of actor which others it can choose from
    uint32_t entry = kBehaviorChildLists + uint32_t(Short(Actor(ctx, handle) + 4) + Short(state) * 25) * 4;
    uint32_t children = kAllBehaviorChildren + uint32_t(Short(entry)) * 4, known = Load16(choice);
    uint32_t count = known == 0xFFFF ? uint32_t(int32_t(int8_t(Load8(entry + 2)))) : Load16(state + 2);
    // The function has more arguments than registers; the rest go over the stack
    Store32(frame.Address(4), choice + 2);  // stack argument
    uint32_t result = Call(ctx, base, behavior_choose_from_list, handle, children, 0u, count, state, settings, known, choice);
    int32_t chosen = Short(choice);
    // Take what the list says, unless something else is wanted more
    if ((int16_t(wanted) == -1 && chosen > 0) || chosen > 1)
    {
        Store16(state + 2, Load16(choice + 2));
        return result;
    }
    return wanted;
})

// Whether an actor should attack at close range because its enemy has come too near. Then not again for some time.
//   In:  r3 actor {+720 when it last did, +1196 target}
//   Out: r3 = 27 (the behavior), or -1
// (name from the game's own list of behaviors: "proximity_melee")
H3_REPLACE_INT(820D2028, impulse_proximity_melee, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), target = Load32(actor + 1196);
    if (target == kNone || True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return kNone;
    // How near is too near, and how long does it wait? The character says it; the wait also depends on the
    // difficulty
    uint32_t properties = Call(ctx, base, actor_get_cover_properties, handle), delay = Call(ctx, base, actor_get_charge_properties, handle);
    double wait = Real(0x8202251C);  // 0.0
    if (delay != 0)
    {
        uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
        Call(ctx, base, game_difficulty_get_real_value, 21u, Load32(game + 16) == 1 ? uint32_t(Short(game + 332)) : 1u);
        wait = Single(ctx.f1.f64 * Real(delay + 24));
    }
    if (properties == 0)
        return kNone;
    uint32_t reference = TlsElement(ctx, tls::kPropReferences, target, 60);
    // It doesn't see it well enough, or it is too far away
    if (int8_t(Load8(reference + 30)) < 0x20 || !(Real(reference + 52) < Real(properties + 60)))
        return kNone;
    if (Load32(Call(ctx, base, prop_reference_position, reference) + 68) != kNone)
        return kNone;
    uint32_t last = Load32(actor + 720);
    if (last == kNone)
        return behaviors::kMeleeCharge;
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // How long ago was the last time?
    double passed = Single(Single(double(int32_t(Load32(time + 12) - last))) * Real(time + 8));
    return passed > wait ? behaviors::kMeleeCharge : kNone;
})

// Finds out who is to blame for damage that an object does: which player, which object, which team.
//   In:  r3 object, or NONE; r4 where to put it (12 bytes)
//   Out: the 12 bytes at r4; r3 is only a leftover (the object, what the last function left, or NONE)
// (name unconfirmed)
H3_REPLACE_INT(8210F7E8, unit_get_damage_owner, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, result = object;
    // Nobody
    if (object == kNone)
    {
        Copy12(out, 0x82029720);  // what these three words are when there is nothing
        return result;
    }
    uint32_t data = Data(ctx, object), type = objects::ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154)))));
    // A biped, vehicle or giant
    if ((type & 0x1003) != 0)
    {
        // A vehicle can remember who has pushed it
        if ((type & 2) != 0)
        {
            result = Call(ctx, base, vehicle_get_turret_physics_state, data + 1112, object);
            if (result != 0 && Load8(result + 28) != 0)
            {
                Copy12(out, result + 16);
                return result;
            }
        }
        uint32_t vehicle = Load32(data + 664);
        // Its driver, then: the function calls itself
        if (vehicle != kNone)
            return Call(ctx, base, unit_get_damage_owner, vehicle, out);
        // It has none. The original has just looked at the vehicle's handle in r3, so that is what it leaves there
        result = vehicle;
        if (Load32(data + 364) != kNone || Load32(data + 380) != kNone)
        {
            uint32_t team = Load32(data + 376), player = Load32(data + 380);
            Store32(out + 8, 0);
            Store32(out + 4, object);
            Store8(out + 8, team);
            Store32(out, player);
            return result;
        }
    }
    // Things remember who has thrown or shot them
    Copy12(out, data + 192);
    return result;
})

// Lets all scripts that run go on for this tick.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(820D43F0, hs_threads_update, {
    // Scripts are off
    if (Load8(objects::TlsSlot(ctx, tls::kScriptRuntime)) == 0)
        return ctx.r3.u32;
    int32_t now = int32_t(Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    GuestFrame frame(ctx, base, 80);
    uint32_t iterator = frame.Address(0);
    Call(ctx, base, hs_thread_cursor_reset, iterator);
    for (uint32_t handle = Call(ctx, base, hs_thread_array_cursor_next, iterator); handle != kNone; handle = Call(ctx, base,
        hs_thread_array_cursor_next, iterator))
    {
        uint32_t thread = TlsElement(ctx, tls::kScriptThreads, handle, 1316);
        // It waited for actors, and they are done now
        if (Load32(thread + 8) == 0xFFFFFFFD && !True(Call(ctx, base, hs_thread_waits_for_command_scripts, handle)))
            Store32(thread + 8, 0);
        // A script that commands an actor: note which actor and squad, so that it can ask for them
        if (Load8(thread + 28) == 4)
        {
            Store32(kScriptOwner, 0);
            Store32(kScriptOwner + 4, 0);
            // (the original looks the thread up again here)
            uint32_t same = TlsElement(ctx, tls::kScriptThreads, handle, 1316), owner = Load32(same + 32);
            if (uint32_t actor = Load8(same + 28) == 4 ? Call(ctx, base, ai_handle_get_actor, owner) : kNone; actor != kNone)
            {
                Store32(kScriptOwner, owner);
                uint32_t squad = Load32(Actor(ctx, actor) + 48);
                Store32(kScriptOwner + 4, squad != kNone ? (squad & 0xFFFF) | 0x20000000 : 0u);
            }
        }
        // Is it time for it to go on?
        int32_t wake = int32_t(Load32(thread + 8));
        if (wake >= 0 && wake <= now)
            Call(ctx, base, script_thread_run, handle);
        Store32(kScriptOwner, 0);
        Store32(kScriptOwner + 4, 0);
    }
    return Call(ctx, base, object_lists_collect_garbage);
})

// Empties a channel (one of the sounds that can play at once).
//   In:  r3 channel
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(821A76D8, sound_channel_reset, {
    uint32_t result = ctx.r3.u32, channel = Load32(kSoundChannels) + uint32_t(int32_t(int16_t(result))) * 36;
    Store32(channel, kNone);
    // It can hold two pieces: the one that plays and the next one. Give them back
    for (uint32_t i = 0; i < 2; ++i)
    {
        uint32_t sound = Load32(channel + 32 - i * 4);
        if (sound == 0)
            continue;
        uint32_t entry = uint32_t(Short(channel + 26 - i * 2)) + Load32(sound + 8);
        result = Call(ctx, base, recording_use_ended, Load32(Load32(kSoundTags) + 152) + entry * 20);
        Store32(channel + 32 - i * 4, 0);
    }
    // Give back what it had for looping
    if (Short(channel + 12) != -1)
    {
        result = Call(ctx, base, sound_channel_end, kSoundPlaces + uint32_t(Short(channel + 12)) * 32);
        ClearBit(Load32(kSoundSystem) + 96, Short(channel + 12));
    }
    // And its voice
    uint32_t voice = Load32(channel + 4);
    // It has one: the bit for it goes off, so that somebody else can take it
    if (voice != kNone && int16_t(voice) != -1)
        ClearBit(Load32(kSoundSystem) + 124, int16_t(voice));
    // And now the channel is empty
    Store8(channel + 10, 0);
    Store8(channel + 11, 0);
    Store16(channel + 12, kNone);
    Store16(channel + 14, kNone);
    Store32(channel + 4, kNone);
    Store8(channel + 9, 0);
    return result;
})

// Changes the size of an element of the display (HUD) while it is animated.
//   In:  r4 player at this console; r5 the element's state {+2 to +4 which element, +16 width and height}; r6
//        passed on
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82136338, chud_widget_scale_animation, {
    uint32_t result = ctx.r3.u32, user = ctx.r4.u32, state = ctx.r5.u32, input = ctx.r6.u32;
    uint32_t chud = objects::TlsSlot(ctx, tls::kChudUserData) + uint32_t(int8_t(Load8(state + 2)) + int32_t(user * 864)) * 12;
    uint32_t collection = Load32(objects::RawTagAddress(Load32(chud)) + 4) + uint32_t(int32_t(int8_t(Load8(state + 3)))) * 80;
    int32_t index = int8_t(Load8(state + 4)), bitmaps = int32_t(Load32(collection + 56));
    // From the display to the group of elements (80 bytes each), and there to the element: first the pictures (84
    // bytes), then the texts (68 bytes)
    uint32_t widget = index < bitmaps ? Load32(collection + 60) + uint32_t(index) * 84 : Load32(collection + 72) + uint32_t(index - bitmaps) * 68;
    uint32_t functions = Load32(widget + 44) != 0 ? Load32(widget + 48) : 0, kind = kNone;
    // When is it shown? 12 means "as the whole group"
    if (Load32(widget + 20) != 0 && Load32(widget + 24) != 0)
    {
        kind = Load16(Load32(widget + 24));
        if (kind == 12 && Load32(collection + 20) != 0 && Load32(collection + 24) != 0)
            kind = Load16(Load32(collection + 24));
    }
    // Width, then height: each can have a function
    for (uint32_t i = 0; i < 2 && functions != 0; ++i)
    {
        ctx.f1.f64 = Real(state + 16 + i * 4);
        result = Call(ctx, base, hud_get_number, input, uint32_t(Short(functions + 4 + i * 2)), Load32(chud + 8), kind);
        StoreFloat(state + 16 + i * 4, ctx.f1.f64);
    }
    // It loops: begin again at its end
    if ((Load8(widget + 6) & 4) != 0 && Load16(state + 6) == 2)
        Store16(state + 8, 0);
    return result;
})
