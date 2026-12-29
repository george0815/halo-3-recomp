// What the lobby tells its players: is everything ready to begin a match, and if not, why and because of whom. Also loading, saving and asking for
// the profiles of the players at this console.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/console_sessions.h"
#include "game/start_status.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(82098308, simulation_is_active);
H3_GAME_FUNCTION(821264E8, network_sessions_active);
H3_GAME_FUNCTION(821E15F0, session_seconds_get);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823AF2C0, simulation_queue_add_game_event);
H3_GAME_FUNCTION(823B1E60, network_session_get_start_mode);
H3_GAME_FUNCTION(823B2F20, group_session_get_countdown);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823B4F60, session_views_summary);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(823B5238, active_session_get_film);
H3_GAME_FUNCTION(823B52F8, active_session_get_map_variant);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA038, session_get_common_version);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CF560, session_host_drops_console);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823DE7C0, online_presence_update_map);
H3_GAME_FUNCTION(823E1918, match_wait_after_end);
H3_GAME_FUNCTION(823E1ED8, match_start_from_session);
H3_GAME_FUNCTION(823E2898, match_test_loaded_level);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823FD4E8, system_session_find_by_number);
H3_GAME_FUNCTION(823FF238, system_session_begin_dispose_task);
H3_GAME_FUNCTION(823FF3C0, system_session_begin_create_task);
H3_GAME_FUNCTION(823FF7D8, system_session_begin_change_of_host);
H3_GAME_FUNCTION(823FF978, system_session_forget_new_key);
H3_GAME_FUNCTION(823FF9E0, system_session_collect_leaving_players);
H3_GAME_FUNCTION(823FFB08, system_session_collect_coming_players);
H3_GAME_FUNCTION(823FFEE0, users_find_first_not_guest);
H3_GAME_FUNCTION(82400620, system_session_note_players_in);
H3_GAME_FUNCTION(82400748, system_session_note_players_out);
H3_GAME_FUNCTION(824113F0, session_start_status_set);
H3_GAME_FUNCTION(824151F0, shared_match_start_set_all);
H3_GAME_FUNCTION(82444F58, system_session_task_remove_players);
H3_GAME_FUNCTION(82445108, system_session_task_set_players);
H3_GAME_FUNCTION(8246CF88, session_kind_is_ready);
H3_GAME_FUNCTION(8257C940, match_get_reason_not_to_start);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using namespace h3::native::game::start_status;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kConsoleSize = 280, kPlayerSize = 312;  // in a session's list of members

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }

    // What all consoles in a session share: {.., +40 bits: 1 it is known, +44 the value}. Gives the value's address, or 0
    uint32_t Shared(uint32_t setting) { return Bit(Load32(setting + 40), 0) ? setting + 44 : 0; }

    // Milliseconds, or the time that was set for all
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        if (Load8(kClockIsHeld) == 0)
            return Call(ctx, base, system_milliseconds);
        ctx.r3.u64 = Load32(kClockIsHeld + 4);
        return ctx.r3.u32;
    }

    // How far something is, for the lobby's bar: 0 to 100
    uint32_t Percent(uint32_t value) { return uint32_t(std::clamp(int32_t(value), 0, 100)); }

    // Tells all consoles how the lobby stands, if that has changed
    //   status: {+0 what it does, +4 why it doesn't begin, +8 which players (a bit for each) or .., +10 how far}
    void TellStatus(PPCContext& ctx, uint8_t* base, uint32_t shared, uint32_t before, uint32_t status)
    {
        if (before != 0 && Load32(before) == Load32(status) && Load32(before + 4) == Load32(status + 4) &&
            Load32(before + 8) == Load32(status + 8))
            return;
        Call(ctx, base, session_start_status_set, shared, status);
    }

    // The consoles or players in a session, one after another
    template <typename Body>
    void EachConsole(PPCContext& ctx, uint8_t* base, uint32_t members, Body body)
    {
        uint32_t console = Call(ctx, base, bit_vector16_first_set, members);
        while (console != kNone)
        {
            body(console, members + console * kConsoleSize);
            console = Call(ctx, base, bit_vector16_next_set, members, console);
        }
    }
    template <typename Body>
    void EachPlayer(PPCContext& ctx, uint8_t* base, uint32_t members, Body body)
    {
        uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, members);
        while (player != kNone)
        {
            body(player, members + player * kPlayerSize);
            player = Call(ctx, base, bit_vector16_next_set_4524, members, player);
        }
    }

    // The players at one console, a bit for each
    uint32_t PlayersAt(uint32_t console)
    {
        uint32_t players = 0;
        for (uint32_t i = 300; i <= 312; i += 4)
            if (Load32(console + i) != kNone)
                players |= ShiftBit(Load32(console + i)) & 0xFFFF;
        return players;
    }
}

// The console that leads a lobby looks for a reason why the match can't begin (somebody doesn't have the map, there are too many players,
// the film comes from another version of the game, ..) and tells all others.
//   In:  r3 lobby: {.., +12 its task {.., +80 the session}}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823E0068, lobby_update_status, {
    constexpr uint32_t kMatchmaking = 2, kFilm = 3;  // what was chosen; 1 is the campaign, an own game or Forge
    constexpr uint32_t kOnlineService = 2;           // the kind of session
    constexpr uint32_t kForge = 3;                   // what the menus show as the kind of game
    const uint32_t session = Load32(Load32(ctx.r3.u32 + 12) + 80), members = session + 32, shared = session + 20232;
    const uint32_t leader = Load32(members + 16), host = Load32(members + 12), statusShared = shared + 0x60838;
    const uint32_t isOnline = Load32(session + 24) == kOnlineService ? 1 : 0;
    GuestFrame frame(ctx, base, 1056);
    const uint32_t status = frame.Address(0), whoAt = frame.Address(8), mapAt = frame.Address(16), campaignAt = frame.Address(20);
    const uint32_t modeInfo = frame.Address(32);

    const auto WhatWasChosen = [&] { return Call(ctx, base, network_session_get_start_mode); };
    // Does the group join another session, or has it done so? Then some of this doesn't matter
    const auto IsJoining = [&] { return True(Call(ctx, base, network_sessions_active)); };
    const bool isMatchmaking = WhatWasChosen() == kMatchmaking;
    Store32(mapAt, kNone);
    Store32(campaignAt, kNone);
    const uint32_t before = Shared(statusShared);
    bool isLoading = false;

    // Look at each player: a bit for each who has some problem {.., +94 the controller is there, .., +100 may see what others have made}
    uint32_t noHardDisk = 0;
    uint32_t noContentOfOthers = 0;
    uint32_t detached = 0;
    uint32_t firstOfLeader = 0;
    for (uint32_t i = 0; i < 16; ++i)
    {
        if (!Bit(Load32(members + 4524 + (i >> 5) * 4), i & 31))
            continue;
        const uint32_t player = members + 4540 + i * kPlayerSize, bit = 1u << i;
        if (!IsJoining() && Load8(members + Load32(player) * kConsoleSize + 216) == 0)
            noHardDisk |= bit;
        if (!IsJoining() && Load8(player + 94) == 0)
            detached |= bit;
        if (Load32(player) == leader && leader != host && firstOfLeader == 0)
            firstOfLeader = bit;
        if (Load8(player + 100) == 0)
            noContentOfOthers |= bit;
    }
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(status + i, 0);

    // Looks for the first reason, in the original's order
    const auto FindProblem = [&]() -> uint32_t {
        const auto Who = [&](uint32_t players) { Store16(whoAt, players); };
        uint32_t playlistNumber = 0xFFFF;
        if (isMatchmaking)
            if (const uint32_t playlist = Load32(kOnlineSettings); playlist != 0)
                playlistNumber = Load16(playlist + 52);
        const uint32_t connection = isOnline != 0 && !True(Call(ctx, base, console_is_online)) ? kNotConnected : kNoProblem;
        if (detached != 0)
        {
            Who(detached);
            return kControllerIsDetached;
        }
        if (connection != kNoProblem)
            return connection;
        // What the playlist asks from its players, and what is always the same
        if (const uint32_t why = Call(ctx, base, match_get_reason_not_to_start, playlistNumber, isOnline, isMatchmaking ? 1u : 0u, members,
            whoAt); why != 0) return why;
        // The list of playlists must have come (2)
        if (isOnline != 0 && isMatchmaking)
            if (const uint32_t mode = Shared(shared + 0x60B50); mode == 0 || Load32(mode) != 2)
                return kWaitsForPlaylist;
        // Nothing was chosen yet
        if (WhatWasChosen() == 0)
            return kNoMap;

        // A film: each console must be able to play it, and may see it
        if (WhatWasChosen() == kFilm)
        {
            const uint32_t film = Call(ctx, base, active_session_get_film);
            const int32_t mostPlayers = Load32(kNetworkSettings + 4912);
            if (!IsJoining() && noContentOfOthers != 0)
            {
                Who(noContentOfOthers);
                return kNoContentOfOthers;
            }
            if (int32_t(Load32(members + 32)) > 1 && int32_t(Load32(members + 4520)) > mostPlayers)
                return kTooManyForFilm;
            if (!IsJoining() && noHardDisk != 0)
            {
                Who(noHardDisk);
                return kFilmNeedsHardDisk;
            }
            if (leader != host)
            {
                Who(firstOfLeader);
                return kFilmNeedsLeaderAsHost;
            }
            if (film == 0 || Load32(film) == 0)
                return kNoFilm;
            if (Load32(film) == 6 || !True(Call(ctx, base, session_kind_is_ready, shared)))
                return kInvalidFilm;
            if (Load32(film + 4) != kNone)
            {
                // A film of the campaign: at most two at one console
                uint32_t why = kNoProblem;
                EachConsole(ctx, base, members, [&](uint32_t, uint32_t console) {
                    if (int32_t(Load32(console + 296)) <= 2)
                        return;
                    why = kTooManyAtOneConsole;
                    Who(Load16(whoAt) | PlayersAt(console));
                });
                if (why != kNoProblem)
                    return why;
            }
            if (IsJoining())
                return kNoProblem;
            // It runs only with the version of the game with which it was recorded. Each console says which ones it knows
            const uint32_t recorded = Shared(shared + 0x30770);
            if (recorded == 0)
                return kNoProblem;
            const int32_t wanted = Load32(recorded + 36);
            uint32_t others = 0;
            EachPlayer(ctx, base, members, [&](uint32_t which, uint32_t player) {
                const uint32_t console = members + Load32(player + 4540) * kConsoleSize;
                if (wanted < int32_t(Load32(console + 272)) || wanted > int32_t(Load32(console + 268)))
                    others |= ShiftBit(which);
            });
            if (others == 0)
                return kNoProblem;
            Who(others);
            return kFilmOfOtherVersion;
        }

        if (isMatchmaking)
            return kNoProblem;
        if (!True(Call(ctx, base, network_session_get_map_ids, campaignAt, mapAt)))
            return kNoMap;
        // A map that a player has changed is made by others, too
        if (noContentOfOthers != 0)
            if (const uint32_t map = Call(ctx, base, active_session_get_map_variant); map != 0 && Load8(map + 297) == 0)
            {
                Who(noContentOfOthers);
                return kNoContentOfOthers;
            }
        if (Load32(campaignAt) != kNone)
        {
            // The campaign. Playing it together needs a hard disk on each console, unless the settings from the network say otherwise
            uint32_t why = kNoProblem;
            if (!IsJoining() && int32_t(Load32(members + 32)) > 1 && Load8(kNetworkSettings + 5700) == 0)
                EachConsole(ctx, base, members, [&](uint32_t, uint32_t console) {
                    if (Load8(console + 216) != 0)
                        return;
                    why = kCampaignNeedsHardDisk;
                    Who(Load16(whoAt) | PlayersAt(console));
                });
            if (why == kNoProblem && !IsJoining() && int32_t(Load32(members + 32)) > 1 && Load8(kNetworkSettings + 5701) != 0)
            {
                const uint32_t own = Load8(members + Load32(members + 16) * kConsoleSize + 216);
                EachConsole(ctx, base, members, [&](uint32_t, uint32_t console) {
                    if (Load8(console + 216) == own)
                        return;
                    why = kOnlySomeHaveHardDisk;
                    Who(Load16(whoAt) | PlayersAt(console));
                });
            }
            // At most two at one console, and not more players than the campaign can have
            const int32_t players = Load32(members + 4520);
            EachConsole(ctx, base, members, [&](uint32_t, uint32_t console) {
                if (int32_t(Load32(console + 296)) <= 2)
                    return;
                why = kTooManyAtOneConsole;
                Who(Load16(whoAt) | PlayersAt(console));
            });
            if (why != kNoProblem)
                return why;
            if (players < 0 || players > int32_t(Load32(kNetworkSettings + 952)))
                return kTooManyForCampaign;
            if (!IsJoining() && Call(ctx, base, session_get_common_version, members) == kNone)
                return kDifferentVersions;
            return kNoProblem;
        }

        // An own game or Forge: not more teams than the map has places for, and not too many players
        uint32_t why = kNoProblem;
        if (const uint32_t gameType = Call(ctx, base, active_session_get_rules); gameType != 0 && Bit(Load8(gameType + 260), 0))
        {
            int32_t mostTeams = 8;
            uint32_t seen = 0;
            int32_t teams = 0;
            if (True(Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(mapAt), modeInfo)))
                if (const int32_t kind = Load32(gameType); kind >= 1 && kind <= 10)
                {
                    mostTeams = Byte(modeInfo + 850 + uint32_t(kind));
                    if (mostTeams <= 1)
                        mostTeams = 1;
                }
            EachPlayer(ctx, base, members, [&](uint32_t, uint32_t player) {
                const int32_t team = Load32(player + 4792);
                if (team < 0 || team >= 16 || Bit(seen, uint32_t(team)))
                    return;
                seen |= 1u << team;
                ++teams;
            });
            if (teams > mostTeams)
                why = kTooManyTeams;
        }
        if (const uint32_t mode = Shared(shared + 204); mode != 0 && Load32(mode) == kForge)
            if (int32_t(Load32(members + 4520)) > int32_t(Load32(kNetworkSettings + 956)))
                return kTooManyForForge;
        return why;
    };

    // No problem so far: have all consoles loaded the map? If not, the others hear how much is done, in percent
    const auto LookForLoading = [&]() -> uint32_t {
        if (IsJoining())
            return kNoProblem;
        if (!True(Call(ctx, base, network_session_get_map_ids, campaignAt, mapAt)))
            return kNoMap;
        const uint32_t map = Load32(mapAt);
        ctx.r3.u64 = map;
        if (map == kNone)
            return kNoMap;
        Store32(mapAt, 0);
        Store32(campaignAt, 0);
        const uint32_t state = Call(ctx, base, session_views_summary, map, mapAt, campaignAt);
        if (state > 4)
            return kNoProblem;
        if (state == 1)
        {
            Store16(whoAt, Load32(campaignAt));
            return kMapFailed;
        }
        uint32_t why = kNoProblem;
        if (state == 0 || state == 2)
        {
            isLoading = true;
            Store16(whoAt, 0);
            why = kMapIsLoading;
        }
        Store16(whoAt + 2, Percent(Load32(mapAt)));
        return why;
    };

    uint32_t why = FindProblem();
    if (why == kNoProblem && !isMatchmaking)
        why = LookForLoading();
    // Tell all consoles the problem, or what the lobby does
    Store32(status + 4, why);
    uint32_t does = kHasProblem;
    if (why == kNoProblem)
    {
        if (isLoading)
            does = kLoads;
        else if (IsJoining())
            does = kJoins;
        else
            does = int32_t(Call(ctx, base, group_session_get_countdown)) < 0 ? kIsReady : kCountdownRuns;
    }
    Store32(status, does);
    TellStatus(ctx, base, statusShared, before, status);
    return ctx.r3.u32;  // whatever the last function left
})

// One tick while a match runs, on the console that leads the session: finds out when it is over, takes out consoles that play
// another match, and begins to leave when something went wrong.
//   In:  r3 match: {.., +12 the task {.., +80 the session, .., +96 how it ended, ..}, .., +40 bits: 1 it is over, +41 (byte) and +48 for
//          the time after the end, +44 when it last began, +56 the match's number (8 bytes)}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823E1210, session_update_match, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlaysOver = 0xF828;
    constexpr uint32_t kCampaign = 1, kEnds = 4, kRemoved = 8;
    constexpr int32_t kLeastWait = 2000;
    const uint32_t match = ctx.r3.u32, task = Load32(match + 12), session = Load32(task + 80), members = session + 32;
    const uint32_t shared = session + 20232;
    GuestFrame frame(ctx, base, 144);
    const uint32_t mapAt = frame.Address(0), percentAt = frame.Address(4), status = frame.Address(8);

    const auto Runs = [&] { return True(Call(ctx, base, session_is_host, session)); };
    const auto IsPlaying = [&] { return True(Call(ctx, base, game_in_progress)); };
    const auto IsFilm = [&] { return True(Call(ctx, base, game_is_playback)); };
    const auto IsCampaign = [&] { return Load32(TlsSlot(ctx, kGame) + 16) == kCampaign; };
    const auto EndForAll = [&] { Call(ctx, base, session_parameter_set_number, shared, kEnds); };

    // Is it time to end the match? Gives 1 if everybody was told
    const auto LookForEnd = [&]() -> uint32_t {
        const uint32_t game = TlsSlot(ctx, kGame);
        const bool film = IsFilm();
        const bool finished = !film && Load8(game + kPlaysOver) != 0 &&
            (Load32(game + kPlaysOver + 4) == 0 || Load32(game + 16) == kCampaign);
        const uint32_t secondsAt = percentAt;
        if (finished || (True(Call(ctx, base, session_seconds_get, secondsAt)) && !(Real(secondsAt) < 4.0)))
        {
            EndForAll();
            return 1;
        }
        if (!IsFilm() && IsCampaign())
        {
            // Does somebody want to leave the campaign ("request-campaign-quit")? That is looked at every two seconds at most
            const uint32_t last = Load32(match + 44);
            if (last != 0 && int32_t(Now(ctx, base) - last) <= kLeastWait)
                return 0;
            const uint32_t wish = Shared(shared + 0x62938);
            if (wish == 0 || Load32(wish) == 0)
                return 0;
            const bool isPaused = True(Call(ctx, base, game_time_paused)) && Load32(members + 32) == 1
                && int32_t(Load32(members + 4520)) > 1;
            if (True(Call(ctx, base, simulation_is_active)) && !isPaused)
                Call(ctx, base, simulation_queue_add_game_event, game_events::kLeave);
            else
                Store8(kMainWishLeave, 1);
            Call(ctx, base, shared_match_start_set_all, shared + 0x628C0, 4u);
            Store32(match + 44, Now(ctx, base));
            return 1;
        }
        const uint32_t wish = Shared(shared + 11132);
        if (wish == 0)
            return 0;
        const uint32_t ends = Load8(wish);
        if (ends != 0)
            Call(ctx, base, simulation_queue_add_game_event, game_events::kGameIsWon);
        return ends;
    };

    // Everything about the match; gives whether to leave it
    const auto Update = [&]() -> bool {
        if (Bit(Load8(match + 40), 0))
        {
            // It is over: when all has been saved, back to the lobby
            if (Load8(kStaysInMatch) != 0)
                return false;
            if (!True(Call(ctx, base, session_kind_is_ready, shared)))
                return Runs();
            if (!True(Call(ctx, base, match_start_from_session, session, 0u)))
                return true;
            Store8(match + 40, Load8(match + 40) & ~1u);
            return false;
        }
        if (Load64(match + 56) == ~uint64_t(0))
        {
            Call(ctx, base, match_test_loaded_level, session);
            Store64(match + 56, ctx.r3.u64);
            return false;
        }
        Call(ctx, base, online_presence_update_map);
        // The match has ended here: wait until the players have seen the result
        if (Load8(kSimulation) != 0 && Load8(kSimulation + 3) != 0)
            return !True(Call(ctx, base, match_wait_after_end, session, match + 41, match + 48));

        if (IsPlaying() && Runs() && LookForEnd() == 0)
        {
            // Consoles that are in this match's session, but have ended it already
            uint32_t gone = 0;
            EachConsole(ctx, base, members, [&](uint32_t which, uint32_t console) {
                const uint64_t number = Load64(match + 56);
                if (Bit(Load16(console + 276), 0) && number != ~uint64_t(0) && Load64(console + 200) == number)
                    gone |= ShiftBit(which);
            });
            for (uint32_t i = 0; i < 16 && gone != 0; ++i)
                if (i != Load32(members + 19060) && Bit(gone, i))
                    Call(ctx, base, session_host_drops_console, session, i, kRemoved);
        }
        if (IsPlaying())
        {
            // The others have chosen another map: this match is over
            const uint32_t game = TlsSlot(ctx, kGame);
            if (Load64(game + 24) == Load64(match + 56))
                if (const uint32_t map = Shared(shared + 256);
                    map != 0 && (Load32(game + 44) != Load32(map) || Load32(game + 48) != Load32(map + 4)))
                {
                    Store64(match + 56, ~uint64_t(0));
                    Store8(match + 40, Load8(match + 40) | 1u);
                }
        }
        return false;
    };
    const bool leaves = Update();

    if (Runs())
    {
        // Tell the others how far the consoles are with loading the next map
        Store32(percentAt, kNone);
        Store32(mapAt, kNone);
        const uint32_t statusShared = shared + 0x60838, before = Shared(statusShared);
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(status + i, 0);
        if (True(Call(ctx, base, network_session_get_map_ids, percentAt, mapAt)))
        {
            const uint32_t map = Load32(mapAt);
            ctx.r3.u64 = map;
            if (map != kNone)
            {
                Store32(percentAt, 0);
                Store32(mapAt, 0);
                const uint32_t state = Call(ctx, base, session_views_summary, map, percentAt, mapAt);
                // 1 means that somebody couldn't load it
                switch (state)
                {
                case 0:
                case 2:
                case 3:
                case 4:
                    if (state == 0 || state == 2)
                    {
                        Store16(status + 8, 0);
                        Store32(status + 4, kMapIsLoading);
                    }
                    Store16(status + 10, Percent(Load32(percentAt)));
                    break;
                case 1:
                    Store32(status + 4, kMapFailed);
                    Store16(status + 8, Load32(mapAt));
                    break;
                }
            }
        }
        if (Load32(status + 4) != 0)
            Store32(status, kHasProblem);
        TellStatus(ctx, base, statusShared, before, status);
    }
    if (!leaves)
        return ctx.r3.u32;  // whatever the last function left

    // Leave: this console goes on alone, and its task notes how the match ended
    if (IsPlaying() && IsCampaign())
        Store8(kMainWishLeave, 1);
    if (!Runs())
        Call(ctx, base, session_become_only_host, session, 0u);
    EndForAll();
    const uint32_t text = task + 108;
    Store32(task + 104, 0);
    Store8(task + 96, 1);
    Store32(task + 100, kEnds);
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(text + i, 0);
    return text;
})

// Goes on with one of the console's sessions: does the next thing that is still to do for it, such as making it at the online service or
// telling the service who plays. Only one thing is under way at a time, for all sessions together.
//   In:  r3 which: which of the eight
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FEB68, system_session_update, {
    namespace sessions = h3::native::game::console_sessions;
    constexpr uint32_t kBegin = 24;
    // Why it is refused, a byte each: this console wasn't online, the network wasn't open, or there is another one with the same number
    constexpr uint32_t kIsOffline = 268, kIsNetworkClosed = 269, kIsTwice = 270;
    // Kinds of tasks, and the functions that go on when one is over
    enum TaskKind : uint32_t { kChangesDescription = 3, kBringsIn = 4, kBeginsMatch = 6, kEndsMatch = 7 };
    constexpr uint32_t kAfterChange = 0x824005B0, kAfterBringingIn = 0x824006A0, kAfterTakingOut = 0x824007A8, kAfterBegin = 0x82400860,
        kAfterEnd = 0x824008C0;
    const uint32_t which = ctx.r3.u32, session = sessions::Session(which), flags = session + sessions::kFlags, toDo = session + sessions::kToDo;
    const uint32_t task = session + sessions::kTask, wanted = session + sessions::kWanted, asked = session + sessions::kAsked,
        done = session + sessions::kDone;
    GuestFrame frame(ctx, base, 64);

    // Did something fail before? Gives whether it can be tried again now
    const auto CanTryAgain = [&] {
        const auto MakeAnew = [&] {
            sessions::SetBits(toDo, sessions::kMake, true);
            return true;
        };
        if ((Load32(flags) & sessions::kIsRefused) != 0)
        {
            if (Load32(wanted) == kNone && Load32(session + sessions::kKind) == sessions::kInternet)
                return Call(ctx, base, users_find_first_not_guest) != kNone && MakeAnew();
            if (Load8(session + kIsNetworkClosed) != 0)
            {
                if (Load8(kTransportIsOpen) == 0)
                    return false;
                Store8(session + kIsNetworkClosed, 0);
                return MakeAnew();
            }
            if (Load8(session + kIsOffline) != 0)
            {
                if (!True(Call(ctx, base, console_is_online)))
                    return false;
                Store8(session + kIsOffline, 0);
                return MakeAnew();
            }
            if (Load8(session + kIsTwice) != 0 && (Load16(wanted + sessions::kOptions) & sessions::kIsHost) != 0)
            {
                if (Call(ctx, base, system_session_find_by_number, wanted + sessions::kAddress) != which)
                    return false;
                Store8(session + kIsTwice, 0);
                return MakeAnew();
            }
        }
        if ((Load32(flags) & sessions::kWaits) == 0)
            return false;
        // Some time must pass first
        const uint32_t triedAt = Load32(session + sessions::kTriedAt);
        return int32_t(Now(ctx, base) - triedAt) >= int32_t(Load32(kNetworkSettings + 3568));
    };
    if (CanTryAgain())
    {
        Store32(flags, Load32(flags) & ~uint32_t(sessions::kWaits));
        Store32(session + sessions::kTriedAt, 0);
    }

    // One thing at a time, and first what has the lowest bit. If something is under way for any session, wait. Ending it can't wait for a next try
    const uint32_t all = Load16(toDo), state = Load32(flags);
    if ((Load16(kSystemSessionTasks) & sessions::kAnyWork) != 0 || (all & sessions::kAnyWork) == 0 || ((state & sessions::kWaits) != 0
        && (all & sessions::kEnd) == 0))
        return ctx.r3.u32;
    // While it isn't at the service, it can only be made or ended
    const uint32_t work = all & (0u - all);
    if ((state & sessions::kExists) == 0 && work != sessions::kMake && work != sessions::kEnd)
        return ctx.r3.u32;
    Store16(toDo, Load16(toDo) & ~work & sessions::kAnyWork);

    // Only a session over the internet is at the service
    const auto IsAtService = [&] {
        const uint32_t kind = Load32(session + sessions::kKind);
        return kind != sessions::kLocal && kind != sessions::kLocalNetwork;
    };
    const auto NoteWork = [&] {
        Store16(session + sessions::kUnderWay, work);
        Store16(kSystemSessionTasks, work);
    };
    // The task: {+0 its functions, .., +8 what kind, +12 the description, +16, +20, +24 which session, +28 what to do when it is done, +32 (byte) it
    // has worked, +36 the answer, ..}. Another thread does it; if that can't take one more, it is done here at once
    const auto Prepare = [&](uint32_t kind, uint32_t whenDone) {
        Store32(task + 24, which);
        Store32(task + 28, whenDone);
        Store32(task + 8, kind);
        Store32(task + 12, asked);
        Store8(task + 32, 0);
        Store32(task + 36, 0);
    };
    const auto Give = [&](uint32_t line) {
        if (!True(Call(ctx, base, shared_places_add, task)))
            CallMethod(ctx, base, task, kBegin);
    };
    switch (work)
    {
    case sessions::kEnd:
        // First take back what belongs to a change of the host, and end it after that
        sessions::SetBits(toDo, sessions::kTakeOut, false);
        if ((Load32(flags) & sessions::kHostHasChanged) != 0)
        {
            Call(ctx, base, system_session_forget_new_key, which, session);
            Store16(toDo, (Load16(toDo) & ~uint32_t(sessions::kForgetNewKey)) | sessions::kEnd);
        }
        else
            Call(ctx, base, system_session_begin_dispose_task, which, session);
        break;
    case sessions::kMake:
        Call(ctx, base, system_session_begin_create_task, which, session);
        break;
    case sessions::kForgetNewKey:
        Call(ctx, base, system_session_forget_new_key, which, session);
        break;
    case sessions::kChangeHost:
        Call(ctx, base, system_session_begin_change_of_host, which, session);
        break;
    case sessions::kBringAllInAgain:
        Call(ctx, base, memory_fill, done + sessions::kPlayerList, 0u, 256u);
        sessions::SetBits(toDo, sessions::kBringIn, true);
        break;
    case sessions::kTakeOut:
        if (!True(Call(ctx, base, system_session_collect_leaving_players, which)))
            break;
        if (!IsAtService())
        {
            Call(ctx, base, system_session_note_players_out, which);
            break;
        }
        NoteWork();
        Call(ctx, base, system_session_task_remove_players, task, which, kAfterTakingOut, asked, session + sessions::kChangedPlayers,
            session + sessions::kChangedPlaces, Load32(session + sessions::kChangedCount));
        break;
    case sessions::kChange:
        // Ask for the options and the places that are wanted now
        Store16(asked + sessions::kOptions, Load16(wanted + sessions::kOptions));
        Copy(asked + sessions::kPrivatePlaces, wanted + sessions::kPrivatePlaces, 8);
        if (!IsAtService() || (Load32(flags) & sessions::kPlacesAreFixed) != 0)
        {
            Store16(done + sessions::kOptions, Load16(asked + sessions::kOptions));
            Copy(done + sessions::kPrivatePlaces, asked + sessions::kPrivatePlaces, 8);
            break;
        }
        NoteWork();
        Prepare(kChangesDescription, kAfterChange);
        Store32(task + 16, wanted);
        Store32(task + 20, done);
        Give(385);
        if ((Load32(flags) & sessions::kPlacesFollowHost) != 0)
            Store32(flags, Load32(flags) | sessions::kPlacesAreFixed);
        break;
    case sessions::kBringIn:
        if (!True(Call(ctx, base, system_session_collect_coming_players, which)) || !IsAtService())
        {
            Call(ctx, base, system_session_note_players_in, which);
            break;
        }
        NoteWork();
        Prepare(kBringsIn, kAfterBringingIn);
        {
            const uint32_t ready = Call(ctx, base, system_session_task_set_players, task, Load32(session + sessions::kChangedCount),
                session + sessions::kChangedPlayers, session + sessions::kChangedPlaces, session + sessions::kChangedTeams);
            // Nobody is left to bring in: then it has worked already
            if (Load32(task + 48) == 0)
            {
                Store8(task + 32, 1);
                CallIndirect(ctx, base, Load32(Load32(task) + kBegin), ready);
            }
            else if (!True(Call(ctx, base, shared_places_add, ready)))
                CallMethod(ctx, base, task, kBegin);
        }
        break;
    case sessions::kEndMatch:
        if (!IsAtService())
        {
            Store32(flags, Load32(flags) | sessions::kMatchIsOver);
            break;
        }
        NoteWork();
        Prepare(kEndsMatch, kAfterEnd);
        Give(590);
        break;
    default:  // a match begins
        if (!IsAtService())
        {
            Store32(flags, Load32(flags) | sessions::kMatchHasBegun);
            break;
        }
        NoteWork();
        Prepare(kBeginsMatch, kAfterBegin);
        Give(569);
        break;
    }
    return ctx.r3.u32;  // whatever the last function left
})
