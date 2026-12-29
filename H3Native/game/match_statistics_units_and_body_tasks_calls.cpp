// The statistics of a match while it runs, and what units (characters and vehicles) do in each tick: hands, aim, equipment and small tasks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(820D9638, unit_update_equipment);
H3_GAME_FUNCTION(820DA688, unit_update_aim_animations);
H3_GAME_FUNCTION(820E5580, equipment_get_remaining_charges);
H3_GAME_FUNCTION(820E55D8, equipment_work_for_user);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(82206F90, team_get_points);
H3_GAME_FUNCTION(822470A0, statistics_find_team);
H3_GAME_FUNCTION(82247160, match_find_consoles_of_players);
H3_GAME_FUNCTION(8224A710, match_statistics_take_session_players);
H3_GAME_FUNCTION(8229E4A8, leaders_get);
H3_GAME_FUNCTION(82321898, unit_update_control);
H3_GAME_FUNCTION(82322150, character_update_invisibility);
H3_GAME_FUNCTION(82322500, unit_update_weapons_in_hands);
H3_GAME_FUNCTION(82322F40, unit_update_powered_seats);
H3_GAME_FUNCTION(823231B0, unit_update_aim);
H3_GAME_FUNCTION(82323978, character_update_timers);
H3_GAME_FUNCTION(82323BC8, unit_fade_update);
H3_GAME_FUNCTION(82323D58, unit_update_team);
H3_GAME_FUNCTION(823282F0, unit_cancel_weapon_pickup);
H3_GAME_FUNCTION(8233E548, unit_motor_update);
H3_GAME_FUNCTION(823BF538, simulation_find_console);
H3_GAME_FUNCTION(823D5AA8, match_watcher_console_is_connected);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    // Scores are kept in 15 bits
    uint32_t ScoreToShort(uint32_t score) { return uint32_t(std::clamp(int32_t(score), 0, 32767)); }
}

// Brings the statistics of the match up to date, once in each tick: who takes part, places and scores of players and teams, and how good the
// connection to each console is. The menus show them, and at the end of the match they are sent on.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D3F88, match_statistics_update, {
    constexpr uint32_t kIsFinished = kMatchStatistics + 1, kSomebodyLeft = 0x8319A42F;
    constexpr uint32_t kPlayerCount = 16;
    // For each player {(bool) takes part, +1 .., +16 a copy of what is known about it, .., +288 its place}, and some bits elsewhere
    constexpr uint32_t kEntrySize = 304, kPlayerBitsSize = 1048;
    constexpr uint32_t kProfile = 80, kProfileSize = 272;                 // in a player's data
    // For each console {6 bytes address, (bool) is used, (bool) is connected, (bool) is this one, .., +12 five shorts about its connection}
    constexpr uint32_t kConsoleSize = 22, kConsoleCount = 16, kAddressSize = 6;
    if (Load8(kKeepsStatistics) == 0 || Load8(kIsFinished) != 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);

    // Who takes part? A player that did, but isn't there any more, has left the match
    const uint32_t players = TlsSlot(ctx, kPlayers);
    uint32_t somebodyLeft = Load8(kSomebodyLeft);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t entry = kStatisticsPlayers + i * kEntrySize, player = Element(players, i, Load32(players + 36));
        if (int32_t(i) < int32_t(Load32(players + 56)) && Load16(player) != 0)
        {
            if (Load16(kMatchStatistics + 4) == 0xFFFF)
                Call(ctx, base, memory_copy, entry + 16, player + kProfile, kProfileSize);
            Store8(entry + 1, 0xFF);
            const uint32_t bits = kStatisticsCounts + i * kPlayerBitsSize;
            Store16(bits, (Load16(bits) & 1) | 2);
        }
        else if (Load8(entry) != 0 && somebodyLeft == 0)
            somebodyLeft = 1;
    }
    Store8(kSomebodyLeft, somebodyLeft);

    // The order of players and teams. The game counts places in halves (two that are equal share one), the statistics in wholes
    if ((Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) & 1) != 0)
    {
        // {16 players, +64 16 teams, +96 the players' places (bytes), +112 the teams' places (bytes), +120 (short) players, +122 (short) teams}
        const uint32_t order = frame.Address(32);
        Call(ctx, base, leaders_get, order, 1u);
        const uint32_t teamCount = Load16(order + 122);
        const auto HalfOf = [&](uint32_t place) { return uint32_t(int8_t(Load8(place)) / 2); };
        for (uint32_t i = 0; int32_t(i) < int16_t(teamCount); ++i)
        {
            const uint32_t team = Load32(order + 64 + i * 4), entry = kStatisticsTeams + team * 4;
            Store8(entry + 1, HalfOf(order + 112 + i));
            Store16(entry + 2, ScoreToShort(Call(ctx, base, team_get_points, team)));
        }
        const int32_t playerCount = Short(order + 120);
        for (uint32_t i = 0; int32_t(i) < playerCount; ++i)
            Store8(kStatisticsPlayerPlace + (Load32(order + i * 4) & 0xFFFF) * kEntrySize, HalfOf(order + 96 + i));
    }
    Call(ctx, base, match_find_consoles_of_players, kMatchStatistics);

    // The consoles in the match
    for (uint32_t i = 0; i < kConsoleCount; ++i)
    {
        const uint32_t console = kStatisticsConsoles + i * kConsoleSize;
        if (Load8(console + 6) == 0)
            continue;
        const auto IsThisOne = [&] {
            for (uint32_t j = 0; j < kAddressSize; ++j)
                if (Load8(kOwnAddress + j) != Load8(console + j))
                    return false;
            return true;
        };
        if (IsThisOne())
        {
            Store8(console + 8, 1);
            Store8(console + 7, 1);
            continue;
        }
        Store8(console + 8, 0);
        Store8(console + 7, Call(ctx, base, match_watcher_console_is_connected, Load32(kSimulationWatcher), console));
        if (Load8(vars::kSimulation) == 0)
            continue;
        const uint32_t simulation = Load32(kSimulationWorld);
        ctx.r3.u64 = simulation;
        if (Load32(simulation + 8) == 0)
            continue;
        const uint32_t known = Call(ctx, base, simulation_find_console, simulation, console);
        if (known == 0 || Load32(known + 40) == kNone)
            continue;
        // Five numbers about its connection
        constexpr uint32_t kChannelSize = 4328, kNumbers = 4108;
        const uint32_t numbers = Load32(known + 36) + Load32(known + 40) * kChannelSize + kNumbers;
        for (uint32_t j = 0; j < 5; ++j)
            Store16(console + 12 + j * 2, ScoreToShort(Load32(numbers + j * 4)));
    }

    // Once in each match: notes when it was, and which of the consoles leads it
    if (Load8(kStatisticsHasPlaces) == 0)
    {
        const uint32_t which = Call(ctx, base, statistics_find_team);
        Store8(kStatisticsHasPlaces, 1);
        Store32(kStatisticsStart, Call(ctx, base, time_get_seconds, 0u));
        if (which != kNone)
            Store8(kStatisticsConsoles + which * kConsoleSize + 9, 1);
        Call(ctx, base, match_statistics_take_session_players);
    }
    return ctx.r3.u32;
})

// Moves everything about a unit on by one tick that isn't movement: its controls, hands, aim, seats, timers, equipment, team, and how visible it is.
//   In:  r3 the unit {.., +640 the piece of equipment that it is using, or -1}
//   Out: r3 = 1 if anything goes on, so that it must not be put to rest
H3_REPLACE_INT(820D7830, unit_update, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t isBusy = Call(ctx, base, unit_update_control, unit) & 0xFF;
    isBusy |= Call(ctx, base, unit_update_weapons_in_hands, unit) & 0xFF;

    // The equipment goes on for as long as it can be used again or its time isn't over
    if (const uint32_t equipment = Load32(Data(ctx, unit) + 640); equipment != kNone)
    {
        const auto HasTime = [&] {
            Call(ctx, base, object_get_timer_fraction_remaining, equipment);
            return ctx.f1.f64 != Real(kZero);
        };
        if (Call(ctx, base, equipment_get_remaining_charges, equipment) != 0 || HasTime())
            Call(ctx, base, equipment_work_for_user, equipment, unit);
        else
            Call(ctx, base, unit_cancel_weapon_pickup, unit);
    }
    // Aim, seats and timers can keep the unit busy; what follows doesn't
    isBusy |= Call(ctx, base, unit_update_aim, unit) & 0xFF;
    isBusy |= Call(ctx, base, unit_update_powered_seats, unit) & 0xFF;
    isBusy |= Call(ctx, base, character_update_timers, unit) & 0xFF;
    Call(ctx, base, unit_update_equipment, unit);
    Call(ctx, base, unit_update_team, unit);
    Call(ctx, base, unit_fade_update, unit);
    Call(ctx, base, character_update_invisibility, unit);
    return isBusy;
})

// The part of a unit's update that comes after everything has moved.
//   In:  r3 the unit
//   Out: r3 = 0: this part never keeps a unit from being put to rest
H3_REPLACE_INT(820DA660, unit_update_late, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, unit_update_aim_animations, unit);
    return 0;
})

// Lets the state that a character's body is in go on by one tick, after everything has moved.
//   In:  r3 the character
//   Out: r3 = 1 if anything goes on
H3_REPLACE_INT(820DC030, motor_update_late, { return Call(ctx, base, unit_motor_update, ctx.r3.u32); })

// Lets the small tasks that run beside a body's state go on by one tick (reloading, throwing a grenade ..). One that is over is taken off its place.
//   In:  r3 the character {.., +354 (short) where in its data the four places are, 28 bytes each: {who, +4 the task or -1, +8 .., +26 (bool) runs}}
//   Out: r3 = 1 if a task goes on
// (name unconfirmed)
H3_REPLACE_INT(820DC088, motor_tasks_update, {
    constexpr uint32_t kTasks = 0x8273CC38, kPlaceCount = 4, kPlaceSize = 28;  // for each kind of task the address of {.., +4 function, ..}
    const uint32_t character = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t isBusy = 0;
    for (uint32_t i = 0; i < kPlaceCount; ++i)
    {
        const uint32_t data = Data(ctx, character), place = data + uint32_t(Short(data + 354)) + i * kPlaceSize;
        // An empty place, or a task that waits
        if (place == 0 || Load32(place) == kNone || Load32(place + 8) == kNone || Load8(place + 26) == 0)
            continue;
        const uint32_t task = Load32(place + 4);
        if (task == kNone)
            continue;
        const uint32_t function = Load32(Load32(kTasks + task * 4) + 4);
        if (function == 0)
            continue;
        // The task does its step, and says whether it goes on
        if (True(CallIndirect(ctx, base, function, character, task)))
            isBusy = 1;
        else
            Store32(place + 4, kNone);
    }
    return isBusy;
})
