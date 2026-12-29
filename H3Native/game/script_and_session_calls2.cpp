// More small functions: script functions, the network session, sounds, animations and the menus ("widgets").
//
// How script functions work is explained at the top of script_and_session_calls.cpp.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "game/start_status.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/network_names.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace life_cycle = h3::native::life_cycle;

H3_GAME_FUNCTION(82081E90, map_get_load_state);
PPC_EXTERN_FUNC(sub_82082070);  // csstrncpy
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
PPC_EXTERN_FUNC(sub_821380E0);  // voice_stop
H3_GAME_FUNCTION(82140AA8, hash_table_find_triple_key);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821F54C8, file_thread_ask_for_start);
H3_GAME_FUNCTION(821F5D50, map_names_are_same);
H3_GAME_FUNCTION(8221E0F0, resource_chain_find_or_add);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);
H3_GAME_FUNCTION(82251F00, physics_object_set_moving);
H3_GAME_FUNCTION(8225E680, static_heap_initialize);
H3_GAME_FUNCTION(822870A0, keyed_table_find);
H3_GAME_FUNCTION(8228E8C0, animation_choose);
H3_GAME_FUNCTION(822BA2C8, volume_contains_objects_of_list);
PPC_EXTERN_FUNC(sub_822BA420);  // objects_can_see_object
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
PPC_EXTERN_FUNC(sub_82315408);  // inflate_codes_into_window
PPC_EXTERN_FUNC(sub_82315B70);  // inflate_codes
PPC_EXTERN_FUNC(sub_82316A00);  // inflate_make_codes
PPC_EXTERN_FUNC(sub_82316DC0);  // inflate_make_distance_codes
H3_GAME_FUNCTION(8235B190, vehicle_test_seat);
H3_GAME_FUNCTION(8235B280, object_is_occupied_by);  // vehicle_test_seat_list
H3_GAME_FUNCTION(8237E9A8, unit_holster_weapon);
H3_GAME_FUNCTION(823B5238, active_session_get_film);
H3_GAME_FUNCTION(8246CBE0, lobby_get_start_status);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(82482A48, triple_value_get);
PPC_EXTERN_FUNC(sub_824926A8);  // picture_file_get_name
PPC_EXTERN_FUNC(sub_82505EB0);  // squad_starting_location_find_object
H3_GAME_FUNCTION(82507CB8, ai_reference_count);
H3_GAME_FUNCTION(82507EC0, ai_task_body_count_get);
H3_GAME_FUNCTION(8250F640, task_get_distance_to_squad);
H3_GAME_FUNCTION(82568CC0, actor_can_turn_to_direction);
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

    // Evaluates the arguments and returns the value call(arguments) has.
    template <typename Value>
    uint32_t ScriptCall(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate, h3::native::GuestFunction finish, Value&& call)
    {
        // Without the arguments, return 0 and come back later
        uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, evaluate, ctx.r3.u32, thread, ctx.r5.u32);
        return arguments != 0 ? Call(ctx, base, finish, thread, call(arguments)) : 0u;
    }

    // A script value's first bytes hold a bool or a s16.
    uint32_t ScriptBool(uint32_t value) { return value << 24; }
    uint32_t ScriptShort(uint32_t value) { return value << 16; }
}

// The script function "not": turns true into false and false into true.
// (name from the game's own list of script functions)
H3_REPLACE_INT(822BC1C0, script_not, {
    return ScriptCall(ctx, base, script_arguments_evaluate, hs_thread_return, [&](uint32_t arguments) {
        return ScriptBool(Load8(arguments) == 0 ? 1 : 0);
    });
})

// A script function that gives how many actors of a task (one of the things a squad can be told to do) have died, as 16
// bits.
// (name from the game's own list of script functions)
H3_REPLACE_INT(822C67B0, script_ai_body_count, {
    return ScriptCall(ctx, base, script_arguments_evaluate, hs_thread_return, [&](uint32_t arguments) {
        return ScriptShort(Call(ctx, base, ai_task_body_count_get, Load32(arguments)));
    });
})

// A script function that gives how many actors of a squad (or another AI reference) are alive, as 16 bits.
// (name from the game's own list of script functions)
H3_REPLACE_INT(822C65E0, script_ai_living_count, {
    return ScriptCall(ctx, base, script_arguments_evaluate, hs_thread_return, [&](uint32_t arguments) {
        return ScriptShort(Call(ctx, base, ai_reference_count, Load32(arguments), 0u, 0u, 0u));
    });
})

// A script function: is one of a list of objects inside a volume? Volumes are boxes that the level's author has placed.
// (name from the game's own list of script functions)
H3_REPLACE_INT(822BC908, script_volume_test_objects, {
    return ScriptCall(ctx, base, script_arguments_evaluate, hs_thread_return, [&](uint32_t arguments) {
        return ScriptBool(Call(ctx, base, volume_contains_objects_of_list, uint32_t(Load16(arguments)), Load32(arguments + 4), 0u));
    });
})

// A script function: does somebody of a list sit in a certain seat of a vehicle?
// (name from the game's own list of script functions)
H3_REPLACE_INT(822C2760, script_vehicle_test_seat_list, {
    return ScriptCall(ctx, base, script_arguments_evaluate, hs_thread_return, [&](uint32_t arguments) {
        return ScriptBool(Call(ctx, base, object_is_occupied_by, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8)));
    });
})

// A script function: does a unit sit in a certain seat of a vehicle?
// (name from the game's own list of script functions)
H3_REPLACE_INT(822C27E0, script_vehicle_test_seat, {
    return ScriptCall(ctx, base, script_arguments_evaluate, hs_thread_return, [&](uint32_t arguments) {
        return ScriptBool(Call(ctx, base, vehicle_test_seat, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8)));
    });
})

// Gives what kind of session the present one is (local network, Xbox Live...).
//   In:  nothing
//   Out: r3 = the kind, or NONE when no game is on
// (name unconfirmed)
H3_REPLACE_INT(823B3110, network_session_get_class, {
    // The network code isn't up
    if (Load8(kLifeCycle) == 0)
        return kNone;
    uint32_t session = Load32(kLifeCycle + 88);
    return Load32(session + 0x679F8) != 0 && SessionIsEstablished(session) ? Load32(session + 24) : kNone;
})

// Gives which text to show for what the group's leader is doing.
//   In:  r3 party
//   Out: r3 = the text's number, or 0 for none
// (name unconfirmed)
H3_REPLACE_INT(823D16C8, party_status_get_text_index, {
    uint32_t party = ctx.r3.u32;
    // The state isn't known
    if ((Load32(party + 20232 + 168) & 1) == 0)
        return 0;
    uint32_t state = party + 20232 + 128 + 44;  // its valid flag is the one tested
    // Each kind of game has its own message (the numbers are those of the original)
    switch (Load32(state + 4))
    {
    case 1:
        return 29;
    case 2:
        return 28;
    case 3:
        return 18;
    // Another kind: a message only when this byte isn't 0
    default:
        return Load8(state + 12) != 0 ? 7u : 0u;
    }
})

// Gives back one of the two large buffers that shared_buffer_take lends to somebody who needs a lot of memory for a short time.
//   In:  r3 where the buffer's address is
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8250C960, shared_buffer_release, {
    constexpr uint32_t kBuffers = 0x82897E00;  // buffers, 12 bytes each; the first byte says whether it is free
    uint32_t release = ctx.r3.u32, buffer = Load32(release);
    bool left = false;
    // Free that buffer, and see whether any other is still in use
    for (uint32_t slot = kBuffers; slot < kBuffers + 24; slot += 12)
    {
        if (Load8(slot) != 0 && Load32(slot + 4) == buffer)
            Store8(slot, 0);
        left = left || Load8(slot) != 0;
    }
    if (left)
        return release;
    // None is in use any more: give the memory back too
    uint32_t wereReady = Load8(kSharedBuffersAreReady);
    Store8(kSharedBuffersAreReady + 1, 0);
    return wereReady != 0 ? Call(ctx, base, static_heap_initialize) : release;
})

// Looks up a value in the table of TLS 576.
//   In:  r3 key
//   Out: r3 = the value, or NONE
// (name unconfirmed: what the table is for isn't known)
H3_REPLACE_INT(82562630, area_find_value, {
    uint32_t table = objects::TlsSlot(ctx, tls::kActorFiringPositions), entry = Call(ctx, base, keyed_table_find, table, ctx.r3.u32);
    if (entry == 0)
        return kNone;
    GuestFrame buffer(ctx, base, 32);
    // The value is copied by its size (+40 of the table), and starts as NONE for the case that it has less than 4
    // bytes
    uint32_t value = buffer.Address(0);
    Store32(value, kNone);
    Call(ctx, base, memory_copy, value, entry + 12, Load32(table + 40));
    return Load32(value);
})

// Whether a game (no matchmaking) is about to begin, or runs.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246DAD8, life_cycle_game_is_running, {
    // Ask what the lobby does, and the life cycle if the network code runs (see types/network_names.h)
    uint32_t mode = Call(ctx, base, lobby_get_start_status, 0u, 0u);
    uint32_t state = Load8(kNetworkIsReady) != 0 && Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + life_cycle::kState) : 0;
    return mode == h3::native::game::start_status::kCountdownRuns || state == life_cycle::kInGame || state == life_cycle::kStartGame ? 1u : 0u;
})

// Compares two widgets to find which one is drawn first.
//   In:  r3 and r4 widgets {+0 order, +8 depth, +12 layer}
//   Out: r3 = 1, 0 or -1
// (name unconfirmed)
H3_REPLACE_INT(824829C0, widget_compare_depth, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // The depth decides, unless both are almost the same
    double depths[] = {Real(a + 8), Real(b + 8)};
    if (std::fabs(Single(depths[0] - depths[1])) > Real(0x8202490C))  // 0.0001
        return depths[0] < depths[1] ? 1u : depths[0] > depths[1] ? kNone : 0u;
    // Then the layer, and then the order in which they were made
    int32_t layers[] = {int32_t(Load32(a + 12)), int32_t(Load32(b + 12))};
    int32_t orders[] = {int32_t(Load32(a)), int32_t(Load32(b))};
    if (layers[0] != layers[1])
        return layers[0] > layers[1] ? 1u : kNone;
    return orders[0] < orders[1] ? 1u : orders[0] > orders[1] ? kNone : 0u;
})

// Tells how far a squad is from a task (see task_get_distance_to_squad), and works it out only once for each pair of the two.
//   In:  r3 to r7 what task_get_distance_to_squad needs: r3 the objective, r4 the task, r5 the squad, r6 how many are wanted, r7 the
//        counts of the tasks; r8 the table of distances; r9 which of them are known
//   Out: f1 = the distance
// (name unconfirmed)
H3_REPLACE_FLOAT(8250F880, task_get_distance_to_squad_once, {
    // One number for the pair, as in a table with 100 columns
    uint32_t pair = ((ctx.r5.u32 & 0xFFFF) * 100 + (ctx.r4.u32 & 0xFFFF)) & 0xFFFF;
    uint32_t value = ctx.r8.u32 + pair * 4, known = ctx.r9.u32 + (pair >> 5) * 4, bit = 1u << (pair & 31);
    // We know it already. (>> 5 picks the word, 32 bits in each, and & 31 the bit in it)
    if ((Load32(known) & bit) != 0)
        return objects::LoadFloat(value);
    // Work it out and remember it
    Call(ctx, base, task_get_distance_to_squad);
    StoreFloat(value, ctx.f1.f64);
    Store32(known, Load32(known) | bit);
    return float(ctx.f1.f64);
})

// Continues a path to another point, if the way there is free.
//   In:  r3 path; r4 the point; r5 1 for the strict test; r6 from where
//   Out: r3 is what sub_82568CC0 answers, or 0 when there is no way
// (name unconfirmed)
H3_REPLACE_INT(82568C40, path_smooth_to, {
    uint32_t path = ctx.r3.u32, to = ctx.r4.u32, exact = ctx.r5.u32, from = ctx.r6.u32;
    GuestFrame buffer(ctx, base, 64);
    uint32_t found = buffer.Address(0);
    // Is there a way?
    if (!True(Call(ctx, base, actor_get_direction_to_goal, from, path, True(exact) ? 3u : 2u, 0u, found, 0u, 0u)))
        return 0;
    return Call(ctx, base, actor_can_turn_to_direction, path, to, exact, found);
})

// Finds the animation an object would play for three names (such as "combat", "rifle", "idle").
//   In:  r3 animation state {+124 graph}; r4, r5 and r6 the names
//   Out: r3 = the animation, or 0
// (name unconfirmed)
H3_REPLACE_INT(8228E838, object_animation_find_entry, {
    uint32_t state = ctx.r3.u32;
    GuestFrame buffer(ctx, base, 32);
    // The answer is a graph and an index, 16 bits each; a negative index means none
    uint32_t id = buffer.Address(0);
    Call(ctx, base, animation_choose, id, state, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
    if (Short(id + 2) < 0)
        return 0;
    return Call(ctx, base, animation_graph_get_animation, objects::RawTagAddress(Load32(state + 124)), Load32(id));
})

// Wakes an object that has come to rest, so that it moves again.
//   In:  r3 object {+160 its physics, +172 flags, +180 how long it has been still}
//   Out: r3 is what the physics function left
// (name unconfirmed)
H3_REPLACE_INT(8231ACF8, object_wake_physics, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), hierarchy = Load32(data + 160), result = object;
    // Its physics part has 144 bytes
    if (hierarchy != kNone)
        result = Call(ctx, base, physics_object_set_moving, Element(Load32(kPhysicsBodies), hierarchy, 144));
    // Flag 0x80, and forget how long it has been still
    Store32(data + 172, Load32(data + 172) | 0x80);
    Store16(data + 180, 0x8000);
    return result;
})

// Lets a unit put its weapon away.
//   In:  r3 unit
//   Out: r3 = 1 or 0: it has nothing in its hand, or can't
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82396430, motor_task_weapon_stow_begin, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    // Which of the four weapons is in its hand? (-1 for none; they are at +608, which is 152 words)
    int32_t slot = int8_t(Load8(data + 602));
    if (slot == -1 || Load32(data + uint32_t(slot + 152) * 4) == kNone)
        return 0;
    return True(Call(ctx, base, unit_holster_weapon, unit, 1u)) ? 1u : 0u;
})

// Looks for a resource in a chain of tables.
//   In:  r3 holder {+4 the first link {table, next link}}; r4, r5 and r6 the three parts of its name
//   Out: r3 = what the table has for it, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8221CBB8, resource_chain_find, {
    uint32_t chain = Load32(ctx.r3.u32 + 4), a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32;
    if (chain == 0)
        return kNone;
    // Look in this table first (16 bytes for each entry)
    uint32_t entries = Load32(chain), index = Call(ctx, base, hash_table_find_triple_key, entries, a, b, c);
    if (index != kNone && Load32(entries + index * 16 + 4) != kNone)
        return Load32(entries + index * 16 + 4);
    // Not here: try the next one in the chain
    uint32_t next = Load32(chain + 4);
    return next != 0 ? Call(ctx, base, resource_chain_find_or_add, next, a, b, c) : kNone;
})

// Whether this console is in matchmaking: from the search for opponents until the end of the match.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823B08F8, life_cycle_is_matchmaking, {
    uint32_t state = Load32(kLifeCycle + life_cycle::kState);
    return Load8(kLifeCycle) != 0 && state >= life_cycle::kMatchmakingStart && state <= life_cycle::kPostMatch ? 1u : 0u;
})

// Empties a session's settings for all 16 players.
//   In:  r3 settings
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823D11F0, parameters_clear, {
    uint32_t parameters = ctx.r3.u32;
    for (uint32_t i = 0; i < 16; i++)
    {
        Store32(parameters + 332 + i * 312, 0);
        // 320 bytes for each player, of which 272 are cleared. Two words are handles, which are NONE when empty
        uint32_t record = parameters + 5056 + i * 320;
        for (uint32_t word = 0; word < 272; word += 4)
            Store32(record + word, word == 232 || word == 236 ? kNone : 0u);
    }
    return parameters;
})

// Whether a player of the group sits at the console that runs the game (the host).
//   In:  r3 player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246C170, squad_player_is_at_host, {
    int32_t player = ctx.r3.s32;
    GuestFrame buffer(ctx, base, 16);
    // The function writes the session's address to the stack
    uint32_t holder = buffer.Address(0);
    Store32(holder, 0);
    if (!True(Call(ctx, base, squad_session_is_ready, holder)))
        return 0;
    uint32_t membership = Load32(holder) + 32;
    // Is there such a player? (>> 5 picks the word, & 31 the bit; the bits begin at word 1131)
    if ((Load32(membership + uint32_t((player >> 5) + 1131) * 4) >> (player & 31) & 1) == 0)
        return 0;
    // Is their console the host's?
    return Load32(membership + 19060) == Load32(membership + uint32_t(player) * 312 + 4540) ? 1u : 0u;
})

// Finds the screen on which a widget is. A screen is a widget of kind 8.
//   In:  r3 the widget
//   Out: r3 = the screen, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248B648, widget_find_own_screen, {
    uint32_t widget = ctx.r3.u32;
    // Go through those above it, and then look at the widget itself
    for (uint32_t child = Call(ctx, base, triple_value_get, widget + 16); child != 0; child = Call(ctx, base, triple_value_get, child + 16))
        if (Load32(child + 8) == 8)
            return child;
    return Load32(widget + 8) == 8 ? widget : 0u;
})

// Gives the text of a map variant's message.
//   In:  r3 which session; r4 where to put it; r5 room there, in letters (1024 at most)
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824C72B0, message_get_text, {
    uint32_t out = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame buffer(ctx, base, 2080);
    // Build it on the stack; empty at first
    uint32_t text = buffer.Address(0);
    Store16(text, 0);
    uint32_t message = Call(ctx, base, active_session_get_film);
    // There is no text in states 0 and 6
    if (message != 0 && Load32(message) != 0 && Load32(message) != 6)
        Call(ctx, base, wchar_string_copy_1024, text, message + 272);
    Call(ctx, base, ustrncpy, out, text, size > 1024 ? 1024u : size);
    return 1;
})

// Stops some music, or takes it off the waiting list.
//   In:  r3 its name
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821F43D0, music_stop, {
    uint32_t name = ctx.r3.u32, state = Call(ctx, base, map_get_load_state);
    // Only while a map is loading or loaded
    if (state != 2 && state != 1)
        return state;
    // Is it the one that is playing?
    if (True(Call(ctx, base, map_names_are_same, name, kLevelCopying + 12616)))
        return Call(ctx, base, file_thread_ask_for_start);
    // Or the one that comes next?
    if (True(Call(ctx, base, map_names_are_same, name, kLevelCopying + 12876)))
        Store32(kLevelCopying + 13132, 0);
    return ctx.r3.u32;
})
