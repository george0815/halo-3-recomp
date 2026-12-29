// Functions for the things that all consoles of a network game share, for addresses in the network, and for the states a session goes
// through.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208F688, network_get_own_address);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(82244308, match_statistics_begin);
H3_GAME_FUNCTION(82247650, statistics_note_winner);
H3_GAME_FUNCTION(8239EAC0, list16_initialize);
H3_GAME_FUNCTION(823A03F8, simulation_begin_film);
H3_GAME_FUNCTION(823A0680, connection_get_numbers);
H3_GAME_FUNCTION(823A0E00, network_get_local_address);
H3_GAME_FUNCTION(823A15A0, address_get_number);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A2E38, session_setting_ask);
H3_GAME_FUNCTION(823AEFA0, entities_mark_new);
H3_GAME_FUNCTION(823AF2C0, simulation_queue_add_game_event);
H3_GAME_FUNCTION(823B0658, simulation_queue_add_new_things);
H3_GAME_FUNCTION(823B6D48, simulation_view_allocate);
H3_GAME_FUNCTION(823BC948, simulation_world_begin);
H3_GAME_FUNCTION(823BCC90, simulation_world_reset);
H3_GAME_FUNCTION(823BCDE8, simulation_world_end);
H3_GAME_FUNCTION(823BD5A0, simulation_delete_all_views);
H3_GAME_FUNCTION(823BD618, simulation_slot_begin);
H3_GAME_FUNCTION(823BF4A8, simulation_find_view);
H3_GAME_FUNCTION(823D3088, connections_measure_end);
H3_GAME_FUNCTION(823D4C08, match_watcher_begin);
H3_GAME_FUNCTION(823D5920, match_watcher_find_console);
H3_GAME_FUNCTION(823D7040, simulation_view_disconnect);
H3_GAME_FUNCTION(823D81F0, simulation_view_give_up);
H3_GAME_FUNCTION(823DCC78, measurements_get_typical);
H3_GAME_FUNCTION(823DD1C0, address_is_set);
H3_GAME_FUNCTION(824102E0, machine_players_construct);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826099E8, XNetCreateKey);
H3_GAME_FUNCTION(82609A18, XNetXnAddrToInAddr);
H3_GAME_FUNCTION(82609A48, XNetInAddrToXnAddr);
H3_GAME_FUNCTION(82609A80, XNetConnect);
H3_GAME_FUNCTION(82609A90, XNetGetConnectStatus);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace game_events = h3::native::game_events;
    namespace simulation_world = h3::native::simulation_world;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    // The states in which a session can be, and their objects {+0 the functions, .., +8 its number, +12 the manager of all states, +16 (byte),
    // .., +40 what only this state has}
    enum OwnPart { kOwnNothing, kOwnByte, kOwnHalf, kOwnHalfAt44, kOwnWord };  // what of its own part is set to 0 at the start
    struct SessionState
    {
        uint32_t place, functions;
        OwnPart own;
    };
    constexpr SessionState kSessionStates[] = {
        {0x82F1AC18, 0x82001098, kOwnNothing},          // none
        {0x82F1AC40, 0x8204440C, kOwnNothing},          // pre-game: in the lobby
        {0x82F1AC78, 0x8204443C, kOwnNothing},          // start-game
        {0x82F1ACA8, 0x8204446C, kOwnByte},             // in-game
        {0x82F1ACE8, 0x82044484, kOwnHalfAt44},         // end-game-write-stats
        {0x82F1AD18, 0x8204449C, kOwnByte},             // leaving
        {kStateJoining, 0x820444B4, kOwnByte},          // joining
        {0x82F1AD80, 0x820444CC, kOwnByte},             // matchmaking-start
        {0x82F1ADC8, 0x820444FC, kOwnByte},             // matchmaking-find-match-client
        {kStateFindMatch, 0x82044514, kOwnByte},        // matchmaking-find-match
        {kStateFindAndAssemble, 0x8204452C, kOwnByte},  // matchmaking-find-and-assemble-match
        {kStateAssembleMatch, 0x82044544, kOwnByte},    // matchmaking-assemble-match
        {0x82F24218, 0x82044424, kOwnByte},             // matchmaking-select-host
        {0x82F24250, 0x820444E4, kOwnWord},             // matchmaking-arbitration
        {0x82F24410, 0x8204455C, kOwnByte},             // matchmaking-prepare-map
        {0x82F24448, 0x82044454, kOwnByte},             // in-match
        {0x82F24488, 0x82044574, kOwnHalf},             // end-match-write-stats
        {0x82F244B8, 0x8204458C, kOwnHalf},             // post-match
    };

    constexpr uint32_t kName1 = 0x8203BD3C;  // "none"
    constexpr uint32_t kName2 = 0x820442C0;  // "pre-game"
    constexpr uint32_t kName3 = 0x820442CC;  // "matchmaking-select-host"
    constexpr uint32_t kName4 = 0x820442E4;  // "start-game"
    constexpr uint32_t kName5 = 0x820442F0;  // "in-match"
    constexpr uint32_t kName6 = 0x820442FC;  // "in-game"
    constexpr uint32_t kName7 = 0x82044304;  // "end-game-write-stats"
    constexpr uint32_t kName8 = 0x8204431C;  // "leaving"
    constexpr uint32_t kName9 = 0x82044324;  // "joining"
    constexpr uint32_t kName10 = 0x8204432C;  // "matchmaking-start"
    constexpr uint32_t kName11 = 0x82044340;  // "matchmaking-arbitration"
    constexpr uint32_t kName12 = 0x82044358;  // "matchmaking-find-match-client"
    constexpr uint32_t kName13 = 0x82044378;  // "matchmaking-find-match"
    constexpr uint32_t kName14 = 0x82044390;  // "matchmaking-find-and-assemble-match"
    constexpr uint32_t kName15 = 0x820443B4;  // "matchmaking-assemble-match"
    constexpr uint32_t kName16 = 0x820443D0;  // "matchmaking-prepare-map"
    constexpr uint32_t kName17 = 0x820443E8;  // "end-match-write-stats"
    constexpr uint32_t kName18 = 0x82044400;  // "post-match"
    constexpr uint32_t kPartFunctions1 = 0x82044918;  // the functions of a part of a view, when nothing is left of it
    constexpr uint32_t kPartFunctions2 = 0x82044938;  // the same for the second part
    constexpr uint32_t kPartFunctions3 = 0x8204495C;  // the same for the third part
    constexpr uint32_t kPartFunctions4 = 0x82044980;  // the same for the fourth part
    constexpr uint32_t kTransportClose = 0x823A0DE8;  // the function that closes the network
    constexpr uint32_t kOwnPart1 = 0x827FC374;  // a part of it
    constexpr uint32_t kOwnPart2 = 0x827FC378;  // another part of it
    constexpr uint32_t kOwnCopy2 = 0x827FC3B4;  // a copy of the second part
    constexpr uint32_t kFlag2 = 0x82808562;  // a switch of the network game
    constexpr uint32_t kInvitedGames = 0x82F17960;  // a list of 16 games
}

// Forgets the memory for the network game at the end of the game.
H3_REPLACE_INT(8239F410, simulation_entities_dispose, {
    // The list of shared things has its own place in this thread's storage
    if (TlsSlot(ctx, tls::kNetworkEntities) != 0)
        Store32(tls::kNetworkEntities + Load32(ctx.r13.u32), 0);
    // The rest only if the network game was prepared at all
    if (Load8(kSimulation) == 0)
        return ctx.r3.u32;
    Store32(kSimulationWorld, 0);
    Store32(kSimulationWatcher, 0);
    Store32(kSimulationTypes, 0);
    Store8(kSimulation, 0);
    return ctx.r3.u32;
})

// Prepares the network game for a new level: empties the list of things, begins the film, and connects world, watcher and distributor.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8239F458, simulation_entities_initialize_for_new_map, {
    const uint32_t argument1 = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(kLevelIsKept) != 0)
        return argument1;
    Store8(TlsSlot(ctx, tls::kNetworkEntities) + 41, 1);
    // Nothing waits to be sent
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kNetworkEntities));
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kNetworkEntities));
    Store8(kSimulationLostEvents, 0);
    Store8(kSimulationIsConnected, 0);
    Store8(kFlag2, 0);
    Store8(kSimulationRoundIsOver, 0);
    Call(ctx, base, simulation_begin_film);
    const uint32_t gameKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Films are made of matches only (4 and 5: a client or the host of one)
    const uint32_t mayRecord = (Signed8(gameKind) - 4) <= 1 ? 1u : 0u;
    uint32_t writer = 0;
    // Is this match filmed?
    if (True(mayRecord))
    {
        const uint32_t isFilm = Call(ctx, base, game_is_playback);
        if (!True(isFilm))
            writer = Load32(kSimulationMemory);
    }
    // What this console knows about all others
    Call(ctx, base, simulation_world_begin, Load32(kSimulationWorld), Signed8(gameKind), SignedShort(TlsSlot(ctx, kGame) + 320), 1u,
        Load32(kSimulationTypes), Load32(kSimulationWatcher), writer);
    const uint32_t watcher = Load32(kSimulationWatcher);
    const uint32_t world = Load32(kSimulationWorld);
    // Connect the watcher, which reports what goes on, with the world, and empty it
    Store32(watcher + 12, 0);
    Store32(watcher + 4, world);
    Store32(watcher + 8, 0);
    Store8(watcher + 5109, 0);
    Store32(watcher + 16, kNone);
    Store32(watcher + 20, kNone);
    Store32(watcher + 24, kNone);
    Store32(watcher + 28, 0);
    Store32(watcher + 32, kNone);
    // Nobody has joined yet
    Call(ctx, base, memory_fill, watcher + 36, 0u, 96u);
    Store8(watcher + 132, 0);
    Call(ctx, base, machine_players_construct, watcher + 136);
    Store32(watcher + 5008, 0);
    Call(ctx, base, memory_fill, watcher + 5012, 0u, 96u);
    Store8(watcher + 5108, 1);
    Call(ctx, base, match_watcher_begin, Load32(kSimulationWatcher));
    const uint32_t left = Call(ctx, base, match_statistics_begin);
    Store8(kSimulationIsStarting, 1);
    return left;
})

// Ends the network game when a level is left, notes the winner if nobody has yet, and closes the film.
//   Out: r3 = a leftover
H3_REPLACE_INT(8239F5B0, simulation_entities_dispose_from_old_map, {
    const uint32_t before = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Nothing is noted yet in any of the 16 places
    FillWords(kVoiceStopTimes, kNone, 16);
    if (Load8(kLevelIsKept) != 0)
        return before;
    // Who watches the match has nothing to watch any more
    const uint32_t watcher = Load32(kSimulationWatcher);
    if (const uint32_t connected = Load32(watcher + 8); connected != 0)
    {
        Store32(connected + 44, 0);
        Store32(connected + 48, kNone);
        Store32(watcher + 8, 0);
    }
    Store32(watcher + 12, 0);
    Store32(watcher + 4, 0);
    Store8(watcher + 5109, 0);
    // Forget the other consoles
    Call(ctx, base, simulation_world_end, Load32(kSimulationWorld));
    uint32_t answer = Call(ctx, base, game_engine_is_running);
    if (True(answer))
    {
        // Who has won? (If the match wasn't finished, the statistics aren't complete)
        if (Load8(kKeepsStatistics) != 0)
            Store8(kKeepsStatistics, 0);
        answer = kMatchStatistics;
        if (Load8(kStatisticsAreDone) == 0)
        {
            Store8(kStatisticsAreBroken, 1);
            Store8(kStatisticsAreDone, 1);
            answer = Call(ctx, base, statistics_note_winner);
        }
    }
    if (Load8(kLevelIsKept) == 0)
        Store8(TlsSlot(ctx, tls::kNetworkEntities) + 41, 0);
    if (Load8(kSimulationIsFilmed) != 0)
    {
        answer = Call(ctx, base, film_file_close);
        Store8(kSimulationIsFilmed, 0);
    }
    Store8(kSimulationIsEnding, 0);
    return answer;
})

// Begins the shared world anew, for example because another host's world is taken over: empties it, tells all consoles to
// begin the level again, and counts the shared things once more.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8239F6C0, simulation_restart_world, {
    const uint32_t argument1 = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    // It was begun just now: once is enough
    if (Load8(kSimulationIsStarting) != 0)
    {
        Store8(kSimulationIsStarting, 0);
        return argument1;
    }
    const uint32_t world = Load32(kSimulationWorld);
    // Until it is ready again, nothing is sent from it
    Store8(kSimulationIsEnding, 1);
    const uint32_t left = Call(ctx, base, simulation_world_reset, world);
    const uint32_t kind = Load32(Load32(kSimulationWorld) + 8);
    // Whoever decides the steps says what happens. (Consoles that only repeat steps, and films, get it that way, too)
    if (!simulation_world::RepeatsSteps(kind))
    {
        Call(ctx, base, simulation_queue_add_game_event, game_events::kRestart);
        Call(ctx, base, entities_mark_new, frame.Address(0));
        Call(ctx, base, simulation_queue_add_new_things, frame.Address(0));
        return Call(ctx, base, simulation_queue_add_game_event, game_events::kWorldIsReady);
    }
    // For those that repeat steps it is ready at once
    Store8(kSimulationIsEnding, 0);
    return left;
})

// Tells the network game that a player was added.
//   In:  r3 player: the number of the player
//   Out: r3 = a leftover
H3_REPLACE_INT(8239FAA0, simulation_player_added, {
    const uint32_t player = ctx.r3.u32;
    // No network game, or it is stopped
    if (Load8(kSimulation) == 0)
        return player;
    if (Load8(kSimulationIsStopped) != 0)
        return player;
    const uint32_t world = Load32(kSimulationWorld);
    const uint32_t kind = Load32(world + 8);
    // In a film the players are recorded
    if (kind == simulation_world::kLocalFilm || kind == simulation_world::kFilmHost || kind == simulation_world::kFilmClient)
        return player;
    return Call(ctx, base, simulation_slot_begin, world, player, Signed8(Load8(TlsSlot(ctx, kGame) + 20)));
})

// Does nothing.
H3_REPLACE_INT(8239FB14, unused_function_8239fb14, {
    return ctx.r3.u32;
})

// Tells the network game that a player has left: forgets the player, and what the other consoles know about them.
//   In:  r3 the player
//   Out: r3 = a leftover
H3_REPLACE_INT(8239FB18, simulation_player_removed, {
    const uint32_t player = ctx.r3.u32, number = player & 0xFFFF;
    constexpr uint32_t kMostPlayers = 16, kPlayerBytes = 160;
    constexpr uint32_t kOtherConsoles = 1 << 2 | 1 << 4;  // kinds of views
    GuestFrame frame(ctx, base, 48);
    if (Load8(kSimulation) == 0 || Load8(kSimulationIsStopped) != 0)
        return player;
    // In a film the players are recorded
    const uint32_t world = Load32(kSimulationWorld), kind = Load32(world + 8);
    if (kind == simulation_world::kLocalFilm || kind == simulation_world::kFilmHost || kind == simulation_world::kFilmClient)
        return player;
    // Empty the player's place {.., +148 who it is, 12 bytes, .., +176}
    const uint32_t place = world + number * kPlayerBytes;
    if (number >= kMostPlayers || Load32(place + 148) == kNone)
        return player;
    for (uint32_t at = 148; at <= 156; at += 4)
        Store32(place + at, kNone);
    Store32(place + 176, 0);
    // Each view of another console has a bit for every player that this console knows about {.., +64 its connection, .., +121 (byte) 1 = it is
    // in use, .., +128 the bits}
    const uint32_t viewAt = frame.Address(0), walk = frame.Address(8);
    Store32(walk, kOtherConsoles);
    Store32(walk + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, walk, viewAt)))
        if (const uint32_t view = Load32(viewAt); Load32(view + 64) != 0 && Load8(view + 121) != 0)
            Store32(view + 128, Load32(view + 128) & ~ShiftBit(number));
    return ctx.r3.u32;
})

// Does something that the world has put off, if it is time for it.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8239FC68, simulation_send_waiting_reset, {
    const uint32_t argument1 = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kSimulation) == 0)
        return argument1;
    const uint32_t world = Load32(kSimulationWorld);
    // Nothing was put off
    if (Load8(world + 54) == 0)
        return argument1;
    // Not while the world is begun anew, and not when the level stays
    if (Load8(kSimulationIsEnding) != 0)
        return argument1;
    if (Load8(kLevelIsKept) != 0)
        return argument1;
    // Forget what is known about all other consoles; they begin from the start, too
    const uint32_t left = Call(ctx, base, simulation_delete_all_views, world);
    Store8(world + 54, 0);
    return left;
})

// Finds the view of the console that is at the other end of a connection.
//   In:  r3 channel: the connection
//   Out: r3 = the view, or 0
H3_REPLACE_INT(8239FCE0, simulation_find_view_for_channel, {
    const uint32_t channel = ctx.r3.u32;
    constexpr uint32_t kAllKinds = kNone;
    GuestFrame frame(ctx, base, 48);
    const uint32_t world = Load32(kSimulationWorld);
    if (Load8(kSimulation) == 0 || Load32(world + 8) == simulation_world::kNone)
        return 0;
    // Go through all views {.., +64 its connection}. The walk: {which kinds, one bit each, +4 where it is}
    const uint32_t viewAt = frame.Address(0), walk = frame.Address(8);
    Store32(walk, kAllKinds);
    Store32(walk + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, walk, viewAt)))
        if (const uint32_t view = Load32(viewAt); Load32(view + 64) == channel)
            return view;
    return 0;
})

// Ends a view: the reason is set first.
//   In:  r3 the view
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8239FDA0, simulation_view_close, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, simulation_view_give_up, view, 1u);
    return Call(ctx, base, simulation_view_disconnect, view);
})

// Creates a view: what this console knows about one other console. It is put into the first free one of 15 places of the world.
//   In:  r3 kind: what kind of view
//        r4 machine: the number of the other console (6 bytes)
//        r5 number: one more number for it
//   Out: r3 = its number, or kNone
H3_REPLACE_INT(8239FDD8, simulation_view_new, {
    const uint32_t kind = ctx.r3.u32, machine = ctx.r4.u32, number = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // A free entry in the table, and memory for the parts that belong to it
    const uint32_t viewNumber = Call(ctx, base, simulation_view_allocate, frame.Address(4), frame.Address(0));
    if (viewNumber == kNone)
        return viewNumber;
    const uint32_t view = Load32(frame.Address(4));
    const uint32_t parts = Load32(frame.Address(0));
    // What it is, and who is at the other end
    Store32(view + 4, kind);
    Store32(view + 8, viewNumber);
    Store32(view + 12, parts);
    for (uint32_t i = 0; i < 6; ++i)
        Store8(view + 24 + i, Load8(machine + i));
    Store32(view + 32, number);
    // It isn't in the world yet, has no connection, and nothing was sent or received
    for (const uint32_t at : {16u, 36u, 44u, 48u, 56u, 64u, 140u, 160u})
        Store32(view + at, 0);
    for (const uint32_t at : {20u, 40u, 52u, 60u, 68u, 144u, 148u, 152u, 156u})
        Store32(view + at, kNone);
    Store8(view + 124, 0);
    // Kinds that send steps of the game
    if ((ShiftBit(kind) & 0x14) != 0)
        Store32(view + 128, 0);
    // Kinds 1 and 2 have more numbers of their own
    if (kind == 2)
    {
        Store32(view + 132, kNone);
        Store32(view + 136, kNone);
    }
    else if (kind == 1)
        Store32(view + 180, 0);
    // Put it into the first free one of the world's 15 places
    const uint32_t world = Load32(kSimulationWorld);
    uint32_t place = 0;
    for (; place < 15; ++place)
    {
        const uint32_t placeAt = world + 88 + place * 4;
        if (Load32(placeAt) != 0)
            continue;
        Store32(placeAt, view);
        Store32(world + 84, Load32(world + 84) + 1);
        break;
    }
    // The view knows its place (15 if there was none), and its world
    Store32(view + 20, place);
    Store32(view + 16, world);
    return viewNumber;
})

// Deletes a view: closes it, takes it out of the world, and gives its memory back.
//   In:  r3 the view
//   Out: r3 = a leftover
H3_REPLACE_INT(8239FF30, simulation_view_delete, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (view == 0)
        return 0;
    // Kind 0: it was never used
    if (Load32(view + 4) != 0)
    {
        // End the connection first
        if (Load32(view + 40) != kNone)
            Call(ctx, base, simulation_view_disconnect, view);
        const uint32_t world = Load32(view + 16);
        if (world != 0)
        {
            const uint32_t kind = Load32(view + 4);
            // These kinds may still wait for something from the other console
            if ((kind == 2 || kind == 1) && Load32(view + 156) != kNone)
            {
                Store32(view + 156, kNone);
                Store32(view + 160, 0);
                Store32(view + 144, kNone);
                Store32(view + 148, kNone);
            }
            // Its place in the world is free again
            Store32(((Load32(view + 20) + 22) << 2) + world, 0);
            Store32(world + 84, Load32(world + 84) - 1);
            Store32(view + 20, kNone);
            Store32(view + 16, 0);
        }
        Store32(view + 4, 0);
    }
    const uint32_t viewNumber = Load32(view + 8);
    const uint32_t parts = Load32(view + 12);
    const uint32_t wasDeleted = Call(ctx, base, datum_delete, Load32(kSimulationViews), viewNumber);
    if (parts == 0)
        return wasDeleted;
    const uint32_t partList = Load32(kSimulationViewParts);
    // Delete its four parts, as C++ does it: each one gets the functions of its simplest kind first
    Store32(parts + 16664, kPartFunctions4);
    Store32(parts + 16624, kPartFunctions2);
    Store32(parts + 48, kPartFunctions3);
    Store32(parts + 4, kPartFunctions1);
    return Call(ctx, base, datum_delete, partList, viewNumber);
})

// Finds how good the connection of a player is: four numbers. The host takes a middle of those of all other consoles.
//   In:  r3 player2: the player
//        r4 numbers: gets 16 bytes: 8 that are 0, and the four numbers (2 bytes each)
//   Out: r3 = 1 if something has changed
H3_REPLACE_INT(823A07C8, player_get_connection_quality, {
    const uint32_t player2 = ctx.r3.u32, numbers = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    constexpr uint32_t kSize = 16, kDoesNotPlay = 2, kPlayerSize = 880;
    if (Load8(kSimulation) == 0)
        return 0;
    // Keep the old numbers to compare
    const uint32_t before = frame.Address(32);
    CopyBytes(before, numbers, kSize);
    SetToZero(numbers, kSize);
    const auto Note = [&](uint32_t first, uint32_t second, uint32_t third, uint32_t fourth) {
        Store16(numbers + 8, first);
        Store16(numbers + 10, second);
        Store16(numbers + 12, third);
        Store16(numbers + 14, fourth);
    };
    // Which console does this player use?
    const uint32_t player = TlsElement(ctx, kPlayers, player2, kPlayerSize);
    uint32_t console = kNone;
    if ((Load32(player + 4) & kDoesNotPlay) == 0)
        console = Call(ctx, base, match_watcher_find_console, Load32(kSimulationWatcher),
            (SignedShort(player + 26) + 2) * 6 + TlsSlot(ctx, tls::kPlayersGlobals));
    if (console != kNone)
    {
        // Only the host knows them; kinds 4, 6 and 8 of the game's world are clients and films
        const uint32_t world = Load32(kSimulationWorld), kind = Load32(world + 8);
        const bool isHost = !h3::native::simulation_world::IsClient(kind);
        if (isHost && console == Load32(world + 20))
        {
            // This console itself: collect the numbers of all others, and take the middle one of each list
            const uint32_t firsts = frame.Address(176), seconds = frame.Address(48), thirds = frame.Address(112), fourths = frame.Address(240);
            const uint32_t search = frame.Address(8), view = frame.Address(0);
            Store32(search + 4, 0);
            Store32(search, kNone);
            uint32_t count = 0;
            while (True(Call(ctx, base, masked_entry_next, world, search, view)))
            {
                const uint32_t at = count * 4;
                if (True(Call(ctx, base, connection_get_numbers, Load32(view), firsts + at, seconds + at, thirds + at, fourths + at)))
                    ++count;
            }
            if (int32_t(count) > 0)
            {
                const auto Middle = [&](uint32_t list) { return Call(ctx, base, measurements_get_typical, count, list); };
                const uint32_t first = Middle(firsts), second = Middle(seconds), third = Middle(thirds), fourth = Middle(fourths);
                Note(first, second, third, fourth);
            }
        }
        else if (isHost)
        {
            // Another one: the way to it
            const uint32_t first = frame.Address(0), second = frame.Address(16), third = frame.Address(20), fourth = frame.Address(8);
            if (True(Call(ctx, base, connection_get_numbers, Call(ctx, base, simulation_find_view, world, console), first, second, third, fourth)))
                Note(Load32(first), Load32(second), Load32(third), Load32(fourth));
        }
    }
    return CompareBytes(before, numbers, kSize) != 0 ? 1 : 0;
})

// Prepares the use of the network: notes the own address, and puts itself into the list of parts that want to know about changes.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823A0C80, network_transport_prepare, {
    GuestFrame frame(ctx, base, 16);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kTransportIsReady, 0u, 400u);
    // The next row in the lists of all parts: what to call at the start, at the end and at a new level
    Store32(kNetworkStartFunctions + (Load32(kNetworkPartCount) << 2), 0);
    Store32(kNetworkStopFunctions + (Load32(kNetworkPartCount) << 2), kTransportClose);
    Store32(kNetworkResetFunctions + (Load32(kNetworkPartCount) << 2), kTransportClose);
    Store32(kNetworkPartValues + (Load32(kNetworkPartCount) << 2), 0);
    Store32(kNetworkPartCount, Load32(kNetworkPartCount) + 1);
    // Which address has this console? Note it in both places
    const uint32_t left = Call(ctx, base, network_get_own_address, kTransportAddress);
    Store32(vars::kOwnAddress, Load32(kOwnPart1));
    Store16(kOwnCopy2, Load16(kOwnPart2));
    Store8(kTransportIsReady, 1);
    return left;
})

// Makes the description with which other consoles can find a session: a number and a key.
//   In:  r3 description: gets the description: +0 the number, +8 the address, +44 the key
//        r4 isLocal: 1 if it is only for the own network, without number and key
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(823A0D50, network_make_session_description, {
    const uint32_t description = ctx.r3.u32, isLocal = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Without an address nobody could find it
    const uint32_t hasAddress = Call(ctx, base, network_get_local_address, description + 8);
    if (!True(hasAddress))
        return 0;
    if (isLocal == 0)
    {
        // The console's library makes the number and the key
        const uint32_t error = Call(ctx, base, XNetCreateKey, description, description + 44);
        if (error != 0)
            return 0;
        return 1;
    }
    // Only for the own network: no number and no key
    SetToZero(description, 8);
    Call(ctx, base, memory_fill, description + 44, 0u, 16u);
    return 1;
})

// Marks the network as closed.
H3_REPLACE_INT(823A0DE8, network_transport_close, {
    Store8(kTransportIsOpen, 0);
    return ctx.r3.u32;
})

// Turns the address and the number of a console into an address for this session.
//   In:  r3 key: the key of the session
//        r4 address: the address of the console
//        r5 port: the number of the port
//        r6 target: gets the address: +0, +16 the port, +18 its length
//   Out: r3 = 1 if it is possible
H3_REPLACE_INT(823A0E60, address_from_secure_address, {
    constexpr uint32_t kFourBytes = 4;
    const uint32_t key = ctx.r3.u32, address = ctx.r4.u32, port = ctx.r5.u32, target = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // The console's library finds or makes the short address that stands for the other console. 0: it worked
    const uint32_t number = frame.Address(0);
    if (Call(ctx, base, XNetXnAddrToInAddr, address, key, number) != 0)
        return 0;
    const uint32_t found = Load32(number);
    Store16(target + 16, port);
    Store16(target + 18, kFourBytes);
    Store32(target, found);
    return Call(ctx, base, address_is_set, target);
})

// Finds the address of the console behind an address of this session.
//   In:  r3 the address
//        r4 isPlain: 1 if the number itself is wanted
//        r5 target: gets the address (36 bytes)
//   Out: r3 = 1 if it is known
H3_REPLACE_INT(823A0ED8, address_get_machine_address, {
    constexpr uint32_t kFourBytes = 4, kMachineAddressSize = 36;
    const uint32_t address = ctx.r3.u32, isPlain = ctx.r4.u32, target = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Only addresses with four bytes, and not 0
    if (Load16(address + 18) != kFourBytes)
        return 0;
    const uint32_t plainNumber = Load32(address);
    if (plainNumber == 0)
        return 0;
    if (isPlain != 0)
    {
        // The number itself, and everything else 0
        Call(ctx, base, memory_fill, target, 0u, kMachineAddressSize);
        Store32(target, plainNumber);
        return 1;
    }
    // Otherwise ask the console's library which console is behind it. 0: it worked
    const uint32_t number = frame.Address(0);
    if (!True(Call(ctx, base, address_get_number, address, number)))
        return 0;
    return Call(ctx, base, XNetInAddrToXnAddr, Load32(number), target, 0u) == 0 ? 1 : 0;
})

// Finds the address of the console behind an address of this session, and the key of the session.
//   In:  r3 the address
//        r5 key: gets the key
//        r6 target: gets the address (36 bytes)
//   Out: r3 = 1 if it is known
H3_REPLACE_INT(823A0F68, address_get_machine_address_and_key, {
    constexpr uint32_t kFourBytes = 4;
    const uint32_t address = ctx.r3.u32, key = ctx.r5.u32, target = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Only addresses with four bytes, and not 0
    if (Load16(address + 18) != kFourBytes || Load32(address) == 0)
        return 0;
    const uint32_t number = frame.Address(0);
    if (!True(Call(ctx, base, address_get_number, address, number)))
        return 0;
    // The console's library knows which console and which key belong to it. 0: it worked
    return Call(ctx, base, XNetInAddrToXnAddr, Load32(number), target, key) == 0 ? 1 : 0;
})

// Begins a protected connection to an address.
//   In:  r3 the address
//   Out: r3 = 1 if it is begun
H3_REPLACE_INT(823A1138, address_connect, {
    const uint32_t address = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t number = frame.Address(0);
    if (!True(Call(ctx, base, address_get_number, address, number)))
        return 0;
    // The console's library does it in the background; address_get_connection_state tells how far it is. 0: it is begun
    return Call(ctx, base, XNetConnect, Load32(number)) == 0 ? 1 : 0;
})

// Asks how far a protected connection to an address is.
//   In:  r3 the address
//   Out: r3 = 0 to 3 how far it is, 4 if there is none
H3_REPLACE_INT(823A1190, address_get_connection_state, {
    // The library's numbers for the states are the same as the game's: 0 nothing yet, 1 under way, 2 connected, 3 lost
    constexpr uint32_t kLost = 3, kNoConnection = 4;
    const uint32_t address = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Is there a connection to it that has a number?
    const uint32_t number = frame.Address(0);
    if (!True(Call(ctx, base, address_get_number, address, number)))
        return kNoConnection;
    const uint32_t state = Call(ctx, base, XNetGetConnectStatus, Load32(number));
    return state <= kLost ? state : kNoConnection;
})

// Gives the number of an address, if it is one with four bytes that can be used.
//   In:  r3 the address
//        r4 number: gets the number
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(823A15A0, address_get_number, {
    const uint32_t address = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isGood = Call(ctx, base, address_is_set, address);
    if (!True(isGood) || Load16(address + 18) != 4)
        return 0;
    Store32(number, Load32(address));
    // Its first byte: addresses that begin with 0 are the console's own stand-ins for real ones
    if (Load8(number) == 0)
        return 1;
    return 0;
})

// Gives the name of a state of a session: "none".
//   Out: r3 = the name
H3_REPLACE_INT(823A16E0, state_none_get_name, {
    return kName1;
})

// Gives the name of a state of a session: "pre-game", in the lobby.
//   Out: r3 = the name
H3_REPLACE_INT(823A16F0, state_pre_game_get_name, {
    return kName2;
})

// Gives the name of a state of a session: "matchmaking-select-host".
//   Out: r3 = the name
H3_REPLACE_INT(823A1700, state_select_host_get_name, {
    return kName3;
})

// Gives the name of a state of a session: "start-game".
//   Out: r3 = the name
H3_REPLACE_INT(823A1710, state_start_game_get_name, {
    return kName4;
})

// Gives the name of a state of a session: "in-match".
//   Out: r3 = the name
H3_REPLACE_INT(823A1720, state_in_match_get_name, {
    return kName5;
})

// Gives the name of a state of a session: "in-game".
//   Out: r3 = the name
H3_REPLACE_INT(823A1730, state_in_game_get_name, {
    return kName6;
})

// Gives the name of a state of a session: "end-game-write-stats".
//   Out: r3 = the name
H3_REPLACE_INT(823A1740, state_end_game_get_name, {
    return kName7;
})

// Gives the name of a state of a session: "leaving".
//   Out: r3 = the name
H3_REPLACE_INT(823A1750, state_leaving_get_name, {
    return kName8;
})

// Gives the name of a state of a session: "joining".
//   Out: r3 = the name
H3_REPLACE_INT(823A1760, state_joining_get_name, {
    return kName9;
})

// Gives the name of a state of a session: "matchmaking-start".
//   Out: r3 = the name
H3_REPLACE_INT(823A1770, state_matchmaking_start_get_name, {
    return kName10;
})

// Gives the name of a state of a session: "matchmaking-arbitration".
//   Out: r3 = the name
H3_REPLACE_INT(823A1780, state_arbitration_get_name, {
    return kName11;
})

// Gives the name of a state of a session: "matchmaking-find-match-client".
//   Out: r3 = the name
H3_REPLACE_INT(823A1790, state_find_match_client_get_name, {
    return kName12;
})

// Gives the name of a state of a session: "matchmaking-find-match".
//   Out: r3 = the name
H3_REPLACE_INT(823A17A0, state_find_match_get_name, {
    return kName13;
})

// Gives the name of a state of a session: "matchmaking-find-and-assemble-match".
//   Out: r3 = the name
H3_REPLACE_INT(823A17B0, state_find_and_assemble_get_name, {
    return kName14;
})

// Gives the name of a state of a session: "matchmaking-assemble-match".
//   Out: r3 = the name
H3_REPLACE_INT(823A17C0, state_assemble_match_get_name, {
    return kName15;
})

// Gives the name of a state of a session: "matchmaking-prepare-map".
//   Out: r3 = the name
H3_REPLACE_INT(823A17D0, state_prepare_map_get_name, {
    return kName16;
})

// Gives the name of a state of a session: "end-match-write-stats".
//   Out: r3 = the name
H3_REPLACE_INT(823A17E0, state_end_match_get_name, {
    return kName17;
})

// Gives the name of a state of a session: "post-match".
//   Out: r3 = the name
H3_REPLACE_INT(823A17F0, state_post_match_get_name, {
    return kName18;
})

// Prepares the objects of all states of a session before the game begins: every state gets its functions, and its switches are set to 0.
//   Out: r3 = the object
H3_REPLACE_INT(823A1800, session_states_construct, {
    constexpr uint32_t kGamesSize = 824, kGamesCount = 16;  // a list of games that were found: 16 entries of 824 bytes
    GuestFrame frame(ctx, base, 48);
    const auto EmptyGames = [&](uint32_t games) {
        for (uint32_t i = 0; i < kGamesCount; ++i)
            Store16(games + i * kGamesSize, 0);
    };
    EmptyGames(kInvitedGames);
    for (const SessionState& state : kSessionStates)
    {
        Store8(state.place + 16, 0);
        Store32(state.place, state.functions);
        // The two that search for games have a list of what they have found, and one of the consoles that they have asked
        if (state.place == kStateFindMatch || state.place == kStateFindAndAssemble)
        {
            Store8(state.place + 48, 0);
            EmptyGames(state.place + 360);
            Call(ctx, base, list16_initialize, state.place + 13608);
        }
        // What is the first in the state's own part
        switch (state.own)
        {
        case kOwnByte: Store8(state.place + 40, 0); break;
        case kOwnHalf: Store16(state.place + 40, 0); break;
        case kOwnHalfAt44: Store16(state.place + 44, 0); break;
        case kOwnWord: Store32(state.place + 40, 0); break;
        case kOwnNothing: break;
        }
    }
    return kLifeCycle;
})

// Ends the use of all states of a session: each one is taken out of the list of the object that manages them.
//   In:  r3 leftover: only returned
//   Out: r3 = a leftover
H3_REPLACE_INT(823A23A0, session_states_dispose, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t left = leftover;
    // End the measurement of connections, if one runs
    if ((uint32_t(Load8(kMeasuringBits)) & 1) != 0)
    {
        left = Call(ctx, base, connections_measure_end, Load32(kMeasuringNumber));
        Store32(kMeasuringNumber, kNone);
        Store8(kMeasuringBits, uint32_t(Load8(kMeasuringBits)) & ~1u);
    }
    Store8(kGatheringIsOn, 0);
    Store8(kAssemblingIsOn, 0);
    Store8(kNearbyMeasuringIsOn, 0);
    // Take every state out of the manager's list {+4 the first state, one address for each}, and let it forget the manager. "Joining" is
    // left out, as in the original
    for (const SessionState& state : kSessionStates)
    {
        if (state.place == kStateJoining)
            continue;
        const uint32_t number = Load32(state.place + 8), manager = Load32(state.place + 12);
        Store32(manager + 4 + number * 4, 0);
        Store32(state.place + 12, 0);
    }
    Store8(kLifeCycle, 0);
    return left;
})

// Is this console the host of its squad (the players who stay together from match to match)?
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823A27C0, party_session_is_host, {
    constexpr uint32_t kStateOfSession = 424440;  // 0 = there is none
    if (Load8(kLifeCycle) == 0)
        return 0;
    const uint32_t session = Load32(kPartySession);
    return Load32(session + kStateOfSession) != 0 ? Call(ctx, base, session_is_host, session) : 0;
})

// Does nothing.
H3_REPLACE_INT(823A2814, unused_function_823a2814, {
    return ctx.r3.u32;
})

// After a match: if this console is the leader of its group but not the host, it asks to go on at once.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A2A88, session_stop_waiting_after_match, {
    const uint32_t argument1 = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t state = Load32(kLifeCycleState);
    // Only while a match is prepared, runs or ends
    if (state != 7 && state != 8 && state != 9 && state != 10 && state != 11)
        return argument1;
    const uint32_t session = Load32(kPartySession);
    const uint32_t sessionState = Load32(session + 424440);
    if (sessionState == 0)
        return argument1;
    // Only when the session is complete
    if (sessionState < 4 || sessionState >= 10)
        return argument1;
    const uint32_t isLeaving = Call(ctx, base, session_is_leaving, session);
    if (True(isLeaving))
        return isLeaving;
    // +44 which member is this console, +19092 which one leads the group
    uint32_t isGroupLeader = uint32_t(uint8_t(isLeaving));
    if (Load32(session + 40) != kNone)
        isGroupLeader = ((Load32(session + 44) - Load32(session + 19092)) == 0 ? 1u : 0u);
    if (!True(isGroupLeader))
        return isLeaving;
    // Ask the host: nobody has to wait any longer
    Store8(frame.Address(0), 1);
    return Call(ctx, base, session_setting_ask, session + 0x66C4C, frame.Address(0));
})
