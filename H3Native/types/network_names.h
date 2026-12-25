// The states of a network game, with the game's own names, and an overview of how a network game is built.
//
// From the bottom up:
//   transport    the connection to another console
//   messages     46 kinds, such as "join-request", "player-add" or "synchronous-actions"
//                (tools/re/name_tables.py <snapshot> --messages prints them with their sizes and functions)
//   session      a group of consoles that belong together, and what they agree on ("parameters": the map, the rules ..). A console can be in
//                three at a time: its squad (friends who play together), a group, and a target that it wants to join
//   simulation   keeps the game itself the same on all consoles, while one runs
//   life cycle   what the console is doing with all of that: waits in the lobby, plays, looks for a match. See life_cycle below
//
// The life cycle's data is at 0x82F11308: {+0 (byte) the network code runs, +8 the state, .., +88 the squad's session, +92 the group's,
// +96 the target's}. The simulation's is at 0x82808560: {+0 (byte) it is there, +2 and +3 (bytes) something went wrong, +15 (byte) the end
// of the game was seen, +20 the "world": {+8 what this console is, +24 the state, 4 = all is in step}}.

#pragma once

#include <cstdint>

namespace h3::native::life_cycle
{
    constexpr uint32_t kGlobals = 0x82F11308;
    constexpr uint32_t kState = 8;

    // What the console is doing. The names are in a list at 0x8273A948
    enum : uint32_t
    {
        kNone = 0,
        kPreGame = 1,            // in the lobby
        kStartGame = 2,
        kInGame = 3,             // a custom game or the campaign
        kEndGameWriteStats = 4,  // reports the results
        kLeaving = 5,
        kJoining = 6,
        // From here to kPostMatch: matchmaking, where the server looks for the opponents
        kMatchmakingStart = 7,
        kMatchmakingFindMatchClient = 8,
        kMatchmakingFindMatch = 9,
        kMatchmakingFindAndAssembleMatch = 10,
        kMatchmakingAssembleMatch = 11,
        kMatchmakingArbitration = 12,  // all consoles tell the server that they take part
        kMatchmakingSelectHost = 13,
        kMatchmakingPrepareMap = 14,
        kInMatch = 15,
        kEndMatchWriteStats = 16,
        kPostMatch = 17,
    };
}
