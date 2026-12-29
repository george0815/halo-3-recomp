// Functions for the course of a multiplayer game: rounds, points, who leads, and what each player's state is.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/match_statistics_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820E32F8, object_restart_physics);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(8212F628, player_has_shields);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(821B7440, game_begin_place_objects_and_lights);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821C2E10, game_rules_are_symmetric);
H3_GAME_FUNCTION(821CED38, map_variant_take_over_limits);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821D24C8, map_variant_reset_scenario_entries);
H3_GAME_FUNCTION(821D2E28, map_variant_place_new_objects);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(821FC558, sound_sources_stop_unneeded);
H3_GAME_FUNCTION(822063D8, game_engine_note_teams);
H3_GAME_FUNCTION(822064E0, players_clear_life_counters);
H3_GAME_FUNCTION(82206560, round_begin);
H3_GAME_FUNCTION(82207780, teams_find_leader);
H3_GAME_FUNCTION(822077F0, players_find_leader);
H3_GAME_FUNCTION(82207890, player_get_place);
H3_GAME_FUNCTION(822078F8, team_get_place);
H3_GAME_FUNCTION(82208080, round_clear_level);
H3_GAME_FUNCTION(82208550, engine_list_contains);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208BB0, game_engine_tell_team_scored);
H3_GAME_FUNCTION(82209DC8, game_engine_set_state);
H3_GAME_FUNCTION(82209F60, round_restart);
H3_GAME_FUNCTION(8220C1A8, player_update_target_lock);
H3_GAME_FUNCTION(8220C538, controller_effect_update);
H3_GAME_FUNCTION(8220CB18, report_note_teams);
H3_GAME_FUNCTION(8220CE68, game_engine_texts_take_state);
H3_GAME_FUNCTION(8220CF40, game_engine_take_state);
H3_GAME_FUNCTION(8222B590, breakable_surfaces_reset);
H3_GAME_FUNCTION(82233438, effects_clear_all);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(8224CE10, hs_runtime_initialize_for_new_map);
H3_GAME_FUNCTION(8224CFE8, script_forget_level_values);
H3_GAME_FUNCTION(82266F10, player_work_out_traits);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(82277A28, engine_forget_goal_object);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82277FB8, team_was_active);
H3_GAME_FUNCTION(82278198, teams_assign_to_roles);
H3_GAME_FUNCTION(82278360, engine_choose_teams);
H3_GAME_FUNCTION(8227B730, match_players_may_spawn_bits);
H3_GAME_FUNCTION(8229B5E8, points_add_to_player);
H3_GAME_FUNCTION(8229E388, leaders_get_player_place);
H3_GAME_FUNCTION(8229E418, leaders_get_team_place);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(8232A180, unit_drop_carried_weapon);
H3_GAME_FUNCTION(82331DE0, objects_place_for_parts);
H3_GAME_FUNCTION(82334BE8, light_delete);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82358BA8, device_group_set_immediate);
H3_GAME_FUNCTION(823A96C0, game_engine_share_rules);
H3_GAME_FUNCTION(823A9880, game_engine_stop_sharing_rules);
H3_GAME_FUNCTION(823A9970, game_statistics_share);
H3_GAME_FUNCTION(823A9B20, game_statistics_stop_sharing);
H3_GAME_FUNCTION(823A9C10, map_variant_share_part);
H3_GAME_FUNCTION(823A9DD0, map_variant_stop_sharing);
H3_GAME_FUNCTION(823A9ED0, game_player_state_share);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823AA0A0, game_player_state_stop_sharing);
H3_GAME_FUNCTION(823AA418, object_tell_change_kind_2);
H3_GAME_FUNCTION(823AA6A0, network_share_map_parts);
H3_GAME_FUNCTION(823BEEB0, simulation_begin_round_for_views);
H3_GAME_FUNCTION(823C9D48, session_find_console_by_machine);
H3_GAME_FUNCTION(823CF560, session_host_drops_console);
H3_GAME_FUNCTION(8244F740, object_light_forget);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::game::state_pieces;
    namespace actions = h3::native::actions;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace statistics = h3::native::game::statistics;  // the numbers that are kept of a match
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // the state of a multiplayer game: +4 teams, +57608 state, +57610 round, +65192 statistics, +81228 kind of game

    // Places in the game's memory
    constexpr uint32_t kFirstDirection = 0x8203AACC;  // a direction for things that are put back
    constexpr uint32_t kSecondDirection = 0x8203AAE4;  // a second direction for them
}

// Notes which of the eight teams the kind of game allows (+4 of the match's state, one bit each).
//   In:  r3 first: given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822063D8, game_engine_note_teams, {
    const uint32_t first = ctx.r3.u32;
    constexpr uint32_t kTeams = 8, kAllowsTeam = 36, kAllowedTeams = 4;
    GuestFrame frame(ctx, base, 64);
    // Only in a match, and only in one with teams
    if (EngineOfMatch(ctx) == 0)
        return first;
    uint32_t answer = Call(ctx, base, engine_has_teams);
    if (!True(answer))
        return answer;
    // Ask the kind of match about each team. One bit for each that is allowed; bit 0 is the first team
    uint32_t teams = 0;
    for (uint32_t team = 0; team < kTeams; ++team)
    {
        bool isAllowed = true;
        if (EngineOfMatch(ctx) != 0)
        {
            answer = CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), kAllowsTeam, team);
            isAllowed = True(answer);
        }
        if (isAllowed)
            teams |= ShiftBit(team);
    }
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + kAllowedTeams, teams);
    return answer;
})

// Clears two counters of every player: how long the player has been dead, and how long the player lives.
//   In:  nothing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822064E0, players_clear_life_counters, {
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    const uint32_t isFirst = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    if (!True(isFirst))
        return isFirst;
    while (true)
    {
        const uint32_t player = Load32(frame.Address(0));
        // +703 dead for how long, +704 lives for how long
        Store8(player + 703, 0);
        Store8(player + 704, kNone);
        const uint32_t isNext = Call(ctx, base, players_iterator_next_active, frame.Address(0));
        if (!True(isNext))
            break;
    }
    return ctx.r3.u32;
})

// Begins a round: everything of the last one is cleared away, and all players begin anew.
//   In:  nothing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82206560, round_begin, {
    GuestFrame frame(ctx, base, 112);
    // The drawing waits, because the level changes
    const uint32_t zone = Call(ctx, base, graphics_chip_take), match = TlsSlot(ctx, tls::kGameEngineGlobals), game = TlsSlot(ctx, kGame);
    const auto Rules = [&] { return Load32(game + 16) == 2 ? game + 568 : 0; };
    const auto IsClient = [&] { return Load8(game + 20) == simulation::kClient; };
    if (EngineOfMatch(ctx) == 0)
        return Call(ctx, base, graphics_chip_release, zone);
    // Begin with everything 0. +63884 is how long a round lasts, in seconds; +261 of the rules has the minutes
    Call(ctx, base, memory_fill, match + 0xE110, 0u, 124u);
    Store16(match + 63884, Load8(Rules() + 261) * 60);
    // Not the first round: throw away what lies around, and make the level's things anew
    if (Short(match + 57610) > 0)
    {
        Call(ctx, base, round_clear_level);
        // 5 is Forge, where the players place the things themselves
        if (CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), 0) != 5 && !IsClient())
            Call(ctx, base, map_variant_place_new_objects, match + 120);
        const uint32_t simulationKind = Load8(game + 20);
        if ((simulationKind == simulation::kClient || simulationKind == simulation::kHost) && !True(Call(ctx, base, game_is_playback)))
            Call(ctx, base, simulation_begin_round_for_views, Load32(kSimulationWorld));
    }
    if (!IsClient())
    {
        Call(ctx, base, map_variant_reset_scenario_entries, match + 120);
        const uint32_t players = frame.Address(0);
        Store32(players + 12, kNone);
        Store32(players + 8, kNone);
        Store32(players + 4, TlsSlot(ctx, kPlayers));
        while (True(Call(ctx, base, players_iterator_next_active, players)))
        {
            // Nobody waits any more to come back, and the place in the match must be found anew (+66228)
            const uint32_t player = Load32(players + 8), data = TlsElement(ctx, kPlayers, player, 880);
            Store32(data + 636, 0);
            Store32(data + 632, 0);
            Store8(match + 66228 + (player & 0xFFFF) * 24, 0);
            Call(ctx, base, player_rules_changed, Signed16(player), 1u);
        }
        Call(ctx, base, round_restart);
        if (Load8(kKeepsStatistics) != 0)
            Store8(kStatisticsAreFixed, 0);
    }
    // How many lives each team has together
    const uint32_t lives = Load8(Rules() + 266);
    for (uint32_t team = 0; team < 8; ++team)
        Store8(match + 34 + team, lives);
    Call(ctx, base, players_clear_life_counters);
    if (True(Call(ctx, base, engine_has_teams)))
        Call(ctx, base, teams_assign_to_roles);
    // Function 7 of the kind of game: a round begins
    CallMethod(ctx, base, EngineOfMatch(ctx), 28);
    // Nothing is noted yet in any of the 64 places
    for (uint32_t i = 0; i < 64; ++i)
        Store32(match + 0xF9A8 + i * 20, kNone);
    return Call(ctx, base, graphics_chip_release, zone);
})

// Tells the kind of game that the level ends.
//   In:  r3 first: given back if no match is played
//   Out: r3 = what the kind of game leaves
H3_REPLACE_INT(82206868, game_engine_dispose_from_old_map, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228);
    // Only while one of the 10 kinds of games is played
    if (int32_t(kind) < 1)
        return first;
    if (int32_t(kind) > 10)
        return first;
    const uint32_t engine = Load32(kGameEngines + (kind << 2));
    if (engine == 0)
        return 0;
    // Its function at +24; after that no kind of game is played any more
    const uint32_t done = CallMethod(ctx, base, engine, 24);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228, 0);
    return done;
})

// Begins a multiplayer game after the level has been loaded: players and teams get their entries for the other consoles, and the first
// round begins.
//   In:  r3 first: only handed back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822068D8, game_engine_begin_on_level, {
    const uint32_t first = ctx.r3.u32;
    constexpr uint32_t kMultiplayer = 2, kMapParts = 80, kPlayerCount = 16, kUsers = 4, kChangedMap = 1184, kChangedMapNumber = 1440;
    constexpr uint32_t kUnitOfUser = 184;                                                                    // at [kPlayerMappingGlobals]
    constexpr uint32_t kLimits = 120, kState = 57608, kDarkness = 63888, kIsDark = 63904, kRunsAt = 81212;   // in the state of the match
    constexpr uint32_t kLevelBegins = 76;                                                                    // a function of the kind of match
    if (EngineOfMatch(ctx) == 0)
        return first;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const auto Follows = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    const uint32_t zone = Call(ctx, base, graphics_chip_take);
    if (!Follows())
        Call(ctx, base, report_note_teams);
    // What all consoles have to know gets its entries: the rules, the points, the map that was changed in Forge (in 80 parts), the players, and the
    // parts of the map
    Call(ctx, base, game_engine_share_rules);
    Call(ctx, base, game_statistics_share);
    if (True(Call(ctx, base, forge_is_running)) && Load8(TlsSlot(ctx, kGame) + 20) == simulation::kHost)
        for (uint32_t part = 0; part < kMapParts; ++part)
            Call(ctx, base, map_variant_share_part, part);
    for (uint32_t player = 0; player < kPlayerCount; ++player)
        Call(ctx, base, game_player_state_share, player);
    Call(ctx, base, network_share_map_parts);
    // Things that were added in Forge get their places, everybody gets a team, and the first round begins. A client hears all of this from the host
    if (!Follows())
    {
        if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer)
            Call(ctx, base, map_variant_place_new_objects, TlsSlot(ctx, kGame) + kChangedMap);
        if (EngineOfMatch(ctx) != 0)
        {
            Call(ctx, base, game_engine_note_teams);
            Call(ctx, base, engine_choose_teams);
        }
        Call(ctx, base, round_begin);
    }
    // Darken the screens of all users who play; the game shows them later. For each user there is a number from 0 to 1, and a bit
    const uint32_t units = TlsSlot(ctx, tls::kPlayerMappingGlobals) + kUnitOfUser;
    uint32_t user = 0;
    while (user < kUsers && Load32(units + user * 4) == kNone)
        ++user;
    for (user = user < kUsers ? user : kNone; user != kNone; user = Call(ctx, base, user_next_with_player, user))
    {
        StoreFloat(Match() + kDarkness + user * 4, Real(kOne));
        Store8(Match() + kIsDark, Load8(Match() + kIsDark) | ShiftBit(user));
    }
    // From now on the match runs
    Store16(Match() + kState, 1);
    Store32(Match() + kRunsAt, 1);
    if (Follows())
        Call(ctx, base, game_engine_set_state, SignedShort(Match() + kState));
    // A changed map has limits of its own: how many there may be of each thing
    if (!Follows() && Load32(TlsSlot(ctx, kGame) + kChangedMapNumber) != kNone)
        if (const uint32_t changedMap = TlsSlot(ctx, kGame) + kChangedMap; True(Call(ctx, base, map_variant_is_valid, changedMap)))
            Call(ctx, base, map_variant_take_over_limits, Match() + kLimits, changedMap);
    // The kind of match may do something of its own
    CallMethod(ctx, base, EngineOfMatch(ctx), kLevelBegins);
    return Call(ctx, base, graphics_chip_release, zone);
})

// Ends a multiplayer game before the level is thrown away: the entries for the other consoles go.
//   In:  r3 first: only handed back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82206C00, game_engine_end_on_level, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t answer = first;
    // Only if one of the 10 kinds of games was played. Its function at +72 is told first
    if (EngineOfMatch(ctx) == 0)
        return answer;
    const uint32_t zone = Call(ctx, base, graphics_chip_take);
    const uint32_t engine = EngineOfMatch(ctx);
    CallMethod(ctx, base, engine, 72);
    // Then all that was shared: the rules, the points, a changed map, and the 16 players
    Call(ctx, base, game_engine_stop_sharing_rules);
    Call(ctx, base, game_statistics_stop_sharing);
    // In Forge the changed map was shared, too
    const uint32_t isShared = Call(ctx, base, forge_is_running);
    if (True(isShared))
        Call(ctx, base, map_variant_stop_sharing);
    for (uint32_t player = 0; player < 16; ++player)
        Call(ctx, base, game_player_state_stop_sharing, Signed16(player));
    return Call(ctx, base, graphics_chip_release, zone);
})

// Tells how many points a team has.
//   In:  r3 index: the team, 0 to 7
//        r4 isTotal: 1 for all rounds together, 0 for this round only
//   Out: r3 = the points
// (name unconfirmed)
H3_REPLACE_INT(82206CE0, team_get_points_of_match_or_round, {
    const uint32_t index = ctx.r3.u32, isTotal = ctx.r4.u32;
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (EngineOfMatch(ctx) == 0)
        return 0;
    // The points of the match {52 bytes for each of 16 players, from +832 on 24 bytes for each team: +0 of this round, +2 of the
    // match, .., +22 (byte) both are one already}
    const uint32_t team = match + 0xFEA8 + 832 + index * 24, ofRound = SignedShort(team), ofMatch = SignedShort(team + 2);
    if (!True(isTotal))
        return ofRound;
    return Load8(team + 22) != 0 ? ofMatch : Signed16(ofMatch + ofRound);
})

// Tells how many enemies a player has killed in the match.
//   In:  r3 the player
//   Out: r3 = the number, or 0 if no match is played
// (name unconfirmed)
H3_REPLACE_INT(82206F00, player_get_kills, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // 52 bytes for each player {+0 points of the round, +2 of the match, +4 kills, ..}
    if (EngineOfMatch(ctx) == 0)
        return 0;
    const uint32_t statistics = Call(ctx, base, game_engine_get_state);
    return SignedShort(statistics + uint32_t(uint16_t(player)) * 52 + 4);
})

// Tells how many points a team has: in this round, or in all after the game has ended.
//   In:  r3 the team, 0 to 7
//   Out: r3 = the points, or kNone if there is no such team
// (name unconfirmed)
H3_REPLACE_INT(82206F90, team_get_points, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (EngineOfMatch(ctx) == 0)
        return kNone;
    // Only in a game with teams, and only a team that has players
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (!True(hasTeams))
        return kNone;
    const uint32_t isInGame = Call(ctx, base, team_was_active, team);
    // 24 bytes for each team, from +832 on (416 numbers): +0 of this round, +2 of the match
    if (True(isInGame))
    {
        const uint32_t statistics = Call(ctx, base, game_engine_get_state);
        return SignedShort(statistics
            + (((uint32_t(Load8(TlsSlot(ctx, kGame) + 63528)) != 0 ? 1u : 0u) + team * 12 + 416) << 1));
    }
    return kNone;
})

// Tells how many rounds a team has won.
//   In:  r3 the team, 0 to 7
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(82207080, team_get_rounds_won, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (EngineOfMatch(ctx) == 0)
        return 0;
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (!True(hasTeams))
        return 0;
    const uint32_t isInGame = Call(ctx, base, team_was_active, team);
    // 24 bytes for each team, from +832 on: +14 the rounds won
    if (True(isInGame))
    {
        const uint32_t statistics = Call(ctx, base, game_engine_get_state);
        return SignedShort(statistics + team * 24 + 846);
    }
    return 0;
})

// Tells how many points are needed to win.
//   In:  nothing
//   Out: r3 = the number, 0 outside of a match
// (name unconfirmed)
H3_REPLACE_INT(82207148, game_engine_get_points_to_win, {
    constexpr uint32_t kPointsOfEngine = 4, kFunctionsOfRules = 4, kPointsOfRules = 28;
    // The kind of match that is played knows it
    if (const uint32_t engine = EngineOfMatch(ctx); engine != 0)
        return CallMethod(ctx, base, engine, kPointsOfEngine);
    // None is played yet: ask the rules
    const uint32_t rules = RulesOfMatch(ctx);
    return rules == 0 ? 0 : CallMethod(ctx, base, rules + kFunctionsOfRules, kPointsOfRules);
})

// Does nothing.
H3_REPLACE_INT(822071EC, game_engine_do_nothing_1, {
    return ctx.r3.u32;
})

// Finds the team in the first place.
//   In:  nothing
//   Out: r3 = the team, or 8 if there is none, as when two are equal
// (name unconfirmed)
H3_REPLACE_INT(82207780, teams_find_leader, {
    GuestFrame frame(ctx, base, 48);
    // +63528: the match is over, then all rounds count
    for (uint32_t team = 0; team < 8; ++team)
    {
        const uint32_t placeOfTeam = Call(ctx, base, leaders_get_team_place, team,
            (uint32_t(Load8(TlsSlot(ctx, kGame) + 63528)) != 0 ? 1u : 0u));
        if (placeOfTeam == 0)
            return team;
    }
    return 8;
})

// Finds the player in the first place.
//   Out: r3 = the player, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822077F0, players_find_leader, {
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    while (True(Call(ctx, base, players_iterator_next_active, frame.Address(0))))
    {
        const uint32_t player = Load32(frame.Address(8));
        const uint32_t placeOfPlayer = Call(ctx, base, leaders_get_player_place, player,
            (uint32_t(Load8(TlsSlot(ctx, kGame) + 63528)) != 0 ? 1u : 0u));
        if (placeOfPlayer == 0)
            return player;
    }
    return kNone;
})

// Tells how a player (or the player's team) stands, for texts like "You lead".
//   In:  r3 the player
//        r4 howOut: gets 0 leads, 1 is behind, 2 shares the first place, 3 is behind while others share it
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82207B38, player_get_lead, {
    const uint32_t player = ctx.r3.u32, howOut = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // As long as nothing better is known: is behind
    Store32(howOut, 1);
    const uint32_t leadingTeam = Call(ctx, base, teams_find_leader);
    const uint32_t leadingPlayer = Call(ctx, base, players_find_leader);
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    uint32_t answer = 0;
    if (True(hasTeams))
    {
        const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
        if (leadingTeam == team)
        {
            Store32(howOut, 0);
            return team;
        }
        answer = team;
        // No team leads alone. Is this one among the first?
        if (leadingTeam == 8)
        {
            const uint32_t placeOfTeam = Call(ctx, base, team_get_place, team);
            Store32(howOut, (placeOfTeam == 0 ? 1u : 0u) + 2);
            return placeOfTeam;
        }
    }
    else
    {
        if (leadingPlayer == player)
        {
            Store32(howOut, 0);
            return hasTeams;
        }
        answer = hasTeams;
        // The same for a game without teams
        if (leadingPlayer == kNone)
        {
            const uint32_t placeOfPlayer = Call(ctx, base, player_get_place, player);
            Store32(howOut, (placeOfPlayer == 0 ? 1u : 0u) + 2);
            return placeOfPlayer;
        }
    }
    return answer;
})

// Clears the level between two rounds: bodies, vehicles and weapons go, and so do effects, marks on the walls and sounds. How much of it goes
// depends on the rules ("round reset map").
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82208080, round_clear_level, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t zone = Call(ctx, base, graphics_chip_take);
    // +260 of the rules: 1 teams, 2 "round reset players", 4 "round reset map"
    const uint32_t rules = RulesOfMatch(ctx);
    const bool resetsMap = (Load8(rules + 260) & 4) != 0;
    // While a map is built, what the players have placed stays
    const auto IsPlaced = [&](uint32_t data) { return True(Call(ctx, base, forge_is_running)) && Load16(data + 24) != 0xFFFF; };
    const uint32_t search = frame.Address(0);  // {the object's data, .., +20 its handle, ..}
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
    {
        // Another console decides: only what exists on this console alone goes (+16 nothing carries it, +208 the other consoles don't know it)
        if (resetsMap)
            BeginObjectSearch(search, kNone);
        while (resetsMap && True(Call(ctx, base, object_iterator_next, search)))
        {
            const uint32_t data = Load32(search);
            if (Load32(data + 16) == kNone && Load32(data + 208) == kNone && !IsPlaced(data))
                Call(ctx, base, object_delete_at_once, Load32(search + 20));
        }
    }
    else
    {
        // This console decides: take away the bodies of all players
        BeginTableSearch(frame.Address(4), TlsSlot(ctx, kPlayers));
        while (True(Call(ctx, base, iterator_next_skipping_unowned, frame.Address(0))))
            Call(ctx, base, object_delete_at_once, Load32(Load32(frame.Address(0)) + 40));
        const auto MayGo = [&](uint32_t object, uint32_t outermost, uint32_t data) {
            const uint32_t type = Load8(data + 154);
            // What the level had from the beginning, with all that hangs on it, only goes with "reset map"
            if (True(Call(ctx, base, engine_list_contains, object)) || True(Call(ctx, base, engine_list_contains, outermost)))
                return resetsMap;
            switch (type)
            {
            // A weapon goes if it is of a plain kind, equipment only with "reset map", and a crate if it is broken or with "reset map"
            case 2:
                return Load16(TagData(Load32(Data(ctx, object))) + 1028) == 0;
            case 3:
                return resetsMap;
            case 10:
                return resetsMap || (Load8(data + 282) & 2) != 0;
            default:
                return true;
            }
        };
        // Without "reset map" some types stay: 4, 6, 7, 8 and 9 (terminals, scenery, machines, controls, and places with a sound)
        BeginObjectSearch(search, resetsMap ? kNone : 0xFFFFFC2F);
        while (True(Call(ctx, base, object_iterator_next, search)))
        {
            const uint32_t object = Load32(search + 20), data = Load32(search);
            // What carries it, up to the outermost one?
            uint32_t outermost = kNone;
            for (uint32_t parent = object; parent != kNone; parent = Load32(Data(ctx, parent) + 16))
                outermost = parent;
            const bool isPlaced = IsPlaced(data);
            if (MayGo(object, outermost, data) && !isPlaced)
                Call(ctx, base, object_delete_at_once, object);
        }
    }
    // And everything that is only there to be seen or heard
    if (resetsMap)
    {
        Call(ctx, base, breakable_surfaces_reset);
        Call(ctx, base, effects_clear_all);
        // Goes through all entries of a table that are in use
        const auto NextEntry = [&] {
            const uint32_t entry = Call(ctx, base, data_iterator_next, frame.Address(4));
            Store32(frame.Address(0), entry);
            return entry;
        };
        // All device groups (switches) go back to the number that they had first (+8), and may change once more
        BeginTableSearch(frame.Address(4), TlsSlot(ctx, tls::kDeviceGroups));
        for (uint32_t group = NextEntry(); group != 0; group = NextEntry())
        {
            ctx.f1.f64 = Real(group + 8);
            Call(ctx, base, device_group_set_immediate, Load32(frame.Address(8)));
            Store16(group + 2, Load16(group + 2) & 0xFFFD);
        }
        // Lights that belong to no object go
        BeginTableSearch(frame.Address(4), TlsSlot(ctx, tls::kLights));
        for (uint32_t light = NextEntry(); light != 0; light = NextEntry())
        {
            if (Load32(light + 68) == kNone)
                Call(ctx, base, light_delete, Load32(frame.Address(8)), 1u);
        }
        // Sounds, scripts and vehicles begin anew
        Call(ctx, base, sound_sources_stop_unneeded);
        Call(ctx, base, script_forget_level_values);
        Call(ctx, base, hs_runtime_initialize_for_new_map);
        Call(ctx, base, game_begin_place_objects_and_lights, 1u);
        Call(ctx, base, objects_place_for_parts, 0u);
    }
    return Call(ctx, base, graphics_chip_release, zone);
})

// Tells which round of a multiplayer game runs.
//   Out: r3 = its number, from 0
H3_REPLACE_INT(82208668, game_engine_get_round_index, {
    if (EngineOfMatch(ctx) != 0)
        return SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 57610);
    return 0;
})

// Tells the kind of game that a team got points.
//   In:  r3 the team
//        r4 points: how many
//   Out: r3 = what the kind of game leaves
// (name unconfirmed)
H3_REPLACE_INT(82208BB0, game_engine_tell_team_scored, {
    const uint32_t team = ctx.r3.u32, points = ctx.r4.u32;
    // Only while one of the 10 kinds of games is played
    const uint32_t engine = EngineOfMatch(ctx);
    if (engine == 0)
        return team;
    const uint32_t rules = RulesOfMatch(ctx);
    // +430 of the rules is the team's points for the win, handed on as they are
    return CallMethod(ctx, base, engine, 8, team, points, SignedShort(rules + 430));
})

// Does nothing.
H3_REPLACE_INT(82208C34, game_engine_do_nothing_2, {
    return ctx.r3.u32;
})

// Gives points to a player, and to the player's team.
//   In:  r3 the player
//        r4 points: how many; below 0 takes some away
//   Out: r3 = 1 if it was possible
// (name unconfirmed)
H3_REPLACE_INT(82208C38, player_add_points, {
    const uint32_t player = ctx.r3.u32, points = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Between two rounds nobody gets any
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning) || player == kNone)
        return 0;
    const uint32_t statistics = Call(ctx, base, game_engine_get_state);
    Call(ctx, base, points_add_to_player, statistics, uint32_t(uint16_t(player)), uint32_t(statistics::kPoints), Signed16(points),
        uint32_t(statistics::number::kInRoundScore), 0u);
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (True(hasTeams))
    {
        const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
        if (int32_t(team) >= 0 && int32_t(team) < 8)
            Call(ctx, base, game_engine_tell_team_scored, team, points);
    }
    // The texts about who leads are out of date
    for (uint32_t i = 0; i < 2; ++i)
        Store32(kLeadersNoted + i * 128, kNone);
    // Bit 1 of the match's state: the points have changed, so the statistics must find out the places again
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals), Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) | 1);
    return 1;
})

// Gives points to a team, if this console decides.
//   In:  r3 the team, 0 to 7
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82208D20, team_add_points, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return team;
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    // Between two rounds nobody gets any
    if (!True(isRunning))
        return isRunning;
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (!True(hasTeams))
        return hasTeams;
    // (The original really hands on 0 here instead of the points)
    if (team > 7)
        return hasTeams;
    return Call(ctx, base, game_engine_tell_team_scored, team, 0u);
})

// Tells everybody that the round is over.
//   In:  r3 isQuiet: 1 for no message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82208DA0, game_engine_tell_round_over, {
    const uint32_t isQuiet = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // +81212 is the state that comes next: 2 the round is over
    if (!(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81212, 2);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return isQuiet;
    if (Load8(TlsSlot(ctx, kGame) + 63528) != 0)
        return isQuiet;
    if (True(isQuiet))
        return isQuiet;
    // It is about nobody
    return match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kAnyGame, .which = match_news::any::kRoundIsOver });
})

// Once a second: gives a team a second in the statistics, if one of its players lives.
//   In:  r3 the team
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82208F08, team_give_second_of_time, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return team;
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning))
        return isRunning;
    // Once a second
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    if (Remainder(now, ticksPerSecond) != 0)
        return isRunning;
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    const uint32_t isFirst = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    if (!True(isFirst))
        return isFirst;
    while (true)
    {
        const uint32_t player = Load32(frame.Address(0));
        // +40 is the body. Number 14 of the statistics are the seconds lived
        if (Load32(player + 312) == team && Load32(player + 40) != kNone)
            return Call(ctx, base, statistics_add, kNone, team, 14u, 1u);
        const uint32_t isNext = Call(ctx, base, players_iterator_next_active, frame.Address(0));
        if (!True(isNext))
            break;
    }
    return ctx.r3.u32;
})

// Works out a tick of a player in a match: the abilities, counters for how long the player lives or is dead, and statistics.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82209148, game_engine_update_player, {
    const uint32_t player = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t playerIndex = player & 0xFFFF;
    const bool isClient = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient;
    // The abilities of a player depend on the settings, the place, and what the player carries. Without shields, +252 of the body (the shield) stays
    // empty
    Call(ctx, base, player_work_out_traits, player);
    const uint32_t hasShields = Call(ctx, base, player_has_shields, player), entry = TlsElement(ctx, kPlayers, player, 880);
    if (!True(hasShields) && Load32(entry + 40) != kNone)
        StoreFloat(Data(ctx, Load32(entry + 40)) + 252, Real(kZero));
    // +684 for how long the special abilities after coming back still last
    const uint32_t traitsTicks = SignedShort(entry + 684);
    if (int32_t(traitsTicks) > 0)
        Store16(entry + 684, traitsTicks - 1);
    if (!isClient && Load32(entry + 40) != kNone && True(Call(ctx, base, engine_round_counts)))
    {
        const auto IsEvery = [&](uint32_t seconds) {
            return Remainder(Load32(TlsSlot(ctx, kGameTime) + 12), SignedShort(TlsSlot(ctx, kGameTime) + 4) * seconds) == 0;
        };
        // Once a second: a second of life for the statistics
        if (IsEvery(1))
            Call(ctx, base, statistics_add, playerIndex, kNone, 14u, 1u);
        // Every five seconds the others get the body's state again
        if (IsEvery(5))
            Call(ctx, base, object_tell_change_kind_2, Load32(entry + 40));
    }
    const uint32_t unit = Load32(entry + 40);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        // The player sits in a vehicle (+582 the seat)
        if (Load32(data + 16) != kNone && Load16(data + 582) != 0xFFFF)
        {
            // +702 counts down from two seconds. (What it is used for isn't known)
            const uint32_t ticksInSeat = Signed8(Load8(entry + 702));
            if (ticksInSeat == kNone)
                Store8(entry + 702, SignedShort(TlsSlot(ctx, kGameTime) + 4) << 1);
            else if (int32_t(ticksInSeat) > 0)
                Store8(entry + 702, ticksInSeat - 1);
            // +738 is the ability "vehicle usage": 1 none, 2 passenger only (2 of the seat: who sits there drives). Not allowed: get out
            const uint32_t vehicleUse = Load8(entry + 738);
            if (!isClient
                && (vehicleUse == 1
                    || (vehicleUse == 2 && True(Call(ctx, base, unit_seat_test_flag, Load32(data + 16), uint32_t(Load16(data + 582)), 2u)))))
                Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleExit);
        }
        else
            Store8(entry + 702, kNone);
    }
    // +703 counts down a second when the player is dead, +704 counts up when the player lives
    const uint32_t deadFor = Signed8(Load8(entry + 703));
    if (Load32(entry + 40) == kNone)
    {
        if (deadFor == kNone)
            Store8(entry + 703, Load16(TlsSlot(ctx, kGameTime) + 4));
        else if (int32_t(deadFor) > 0)
            Store8(entry + 703, deadFor - 1);
        Store8(entry + 704, kNone);
    }
    else
    {
        // +872 counts how often the player has come back, on a console that doesn't lead the match
        if (deadFor != kNone && isClient)
            Store16(entry + 872, Load16(entry + 872) + 1);
        const uint32_t livesFor = Signed8(Load8(entry + 704));
        Store8(entry + 703, kNone);
        if (livesFor == kNone)
        {
            Store8(entry + 704, 0);
            if (!isClient)
            {
                Store32(entry + 712, kNone);
                Call(ctx, base, player_rules_changed, Signed16(player), 1024u);
            }
        }
        else if (int32_t(livesFor) < 127)
            Store8(entry + 704, livesFor + 1);
    }
    // At last: whom the player aims at, what the kind of game needs (its function at +104), and how the controller shakes
    Call(ctx, base, player_update_target_lock, player);
    CallMethod(ctx, base, EngineOfMatch(ctx), 104, player);
    return Call(ctx, base, controller_effect_update, player);
})

// Tells whether a player is dead and may not come back in this round.
//   In:  r3 the player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82209EF0, player_has_no_lives, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t areLivesCounted = Call(ctx, base, match_players_may_spawn_bits);
    const uint32_t entry = TlsElement(ctx, kPlayers, player, 880);
    if (True(areLivesCounted) && Load32(entry + 40) == kNone && Load16(entry + 710) == 0)
        return 1;
    return 0;
})

// Puts something, such as a flag, to a place, after taking it out of the hands of whoever carries it.
//   In:  r3 object: the thing
//        r4 place_: the place {x, y, z}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220A158, game_engine_put_object_at_place, {
    const uint32_t object = ctx.r3.u32, place = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (EngineOfMatch(ctx) == 0)
        return object;
    const uint32_t objectData = Data(ctx, object);
    // Somebody carries it (+364 who): let it fall first
    if (((uint32_t(Load16(objectData + 372)) >> 7) & 1) != 0)
        Call(ctx, base, unit_drop_carried_weapon, Load32(objectData + 364), object, 1u, 0u);
    Call(ctx, base, object_move_and_tell, object, place, kFirstDirection, kSecondDirection, 0u, 0u);
    Call(ctx, base, object_restart_physics, object);
    const uint32_t done = Call(ctx, base, object_light_forget, object);
    // It belongs to nobody now
    Store32(objectData + 360, kNone);
    Store32(objectData + 356, kNone);
    return done;
})

// Throws away all things that a kind of game has put into the level, such as flags or skulls.
//   In:  r3 first: only returned if there is nothing to delete
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220A3E8, game_engine_delete_goals, {
    const uint32_t first = ctx.r3.u32;
    constexpr uint32_t kCount = 81232, kList = 0x13D54, kEntrySize = 16;  // in the state of the match: {the object, ..}
    GuestFrame frame(ctx, base, 64);
    const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals), count = Load32(globals + kCount), copy = frame.Address(0);
    if (int32_t(count) <= 0)
        return first;
    // Copy the list, because it changes when something is deleted. Then forget and delete one after the other
    for (uint32_t i = 0; i < count; ++i)
        Store32(copy + i * 4, Load32(globals + kList + i * kEntrySize));
    uint32_t last = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t goal = Load32(copy + i * 4);
        Call(ctx, base, engine_forget_goal_object, goal);
        last = Call(ctx, base, object_delete, goal);
    }
    return last;
})

// Tells whether the rules want the level to be made anew for each round.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8220A480, rules_level_begins_anew, {
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
        return Load32(TlsSlot(ctx, kGame) + 872) & 1;
    return Load32(304) & 1;
})

// Asks the rules a question about which things of the level are used.
//   Out: r3 = 1 or 0; 0 if it is no multiplayer game
// (name unconfirmed)
H3_REPLACE_INT(8220A4B8, match_is_symmetric, {
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
    {
        const uint32_t rules = RulesOfMatch(ctx);
        return Call(ctx, base, game_rules_are_symmetric, rules);
    }
    return 0;
})

// The opposite of the function before.
//   Out: r3 = 1 or 0; 0 if it is no multiplayer game
// (name unconfirmed)
H3_REPLACE_INT(8220A500, match_is_asymmetric, {
    GuestFrame frame(ctx, base, 16);
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return 0;
    const uint32_t rules = RulesOfMatch(ctx);
    const uint32_t isAllowed = Call(ctx, base, game_rules_are_symmetric, rules);
    return (uint32_t(uint8_t(isAllowed)) == 0 ? 1u : 0u);
})

// Compares how two teams stand, for a list from the first to the last place.
//   In:  r3 team1: the one team
//        r4 team: team2: the other
//   Out: r3 = below 0 if the first stands better, above 0 if the second does, 0 if they are equal
// (name unconfirmed)
H3_REPLACE_INT(8220BF98, teams_compare_standing, {
    // The numbers of a team: points of this round, +2 of the match, +4 kills, +6 deaths, +12 assists, +14 rounds won
    constexpr uint32_t kTeams = 832, kTeamBytes = 24, kRoundPoints = 0, kAllPoints = 2, kKills = 4, kDeaths = 6, kAssists = 12, kRoundsWon = 14;
    const uint32_t first = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const bool hasEngine = EngineOfMatch(ctx) != 0;
    const uint32_t statistics = hasEngine ? TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8 : 0;
    // A team that takes part stands before one that doesn't
    const bool firstTakesPart = True(Call(ctx, base, team_is_active, first)), secondTakesPart = True(Call(ctx, base, team_is_active, team));
    if (firstTakesPart != secondTakesPart)
        return firstTakesPart ? kNone : 1;
    // While the match runs the points of the round come first, after its end the rounds won. If a number is equal, the next one counts
    const bool isOver = Load8(TlsSlot(ctx, kGame) + 63528) != 0;
    const uint32_t numbers[] = {isOver ? kRoundsWon : kRoundPoints, isOver ? kAllPoints : kRoundsWon, kKills, kDeaths, kAssists};
    for (const uint32_t at : numbers)
    {
        const uint32_t numberOfFirst = SignedShort(statistics + kTeams + first * kTeamBytes + at);
        const uint32_t numberOfSecond = SignedShort(statistics + kTeams + team * kTeamBytes + at);
        // Fewer deaths are better
        if (numberOfFirst != numberOfSecond)
            return at == kDeaths ? numberOfFirst - numberOfSecond : numberOfSecond - numberOfFirst;
    }
    return 0;
})

// Does nothing.
H3_REPLACE_INT(8220C1A4, game_engine_do_nothing_3, {
    return ctx.r3.u32;
})

// Throws a player out of the game: tells everybody, and ends the connection to that player's console.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220C798, player_throw_out, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (player == kNone)
        return player;
    // Is there still such a player? The table has {+36 how large an entry is, .., +56 how many, .., +68 the entries}; the upper
    // half of a handle must be the mark at the beginning of the entry
    if (int32_t(uint32_t(uint16_t(player))) >= int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
        return player;
    const uint32_t size = Load32(TlsSlot(ctx, kPlayers) + 36);
    const uint32_t entries = Load32(TlsSlot(ctx, kPlayers) + 68);
    const uint32_t offset = size * uint32_t(uint16_t(player));
    const uint32_t entry = offset + entries;
    const uint32_t salt = SignedShort(entry);
    if (salt == 0)
        return player;
    if (salt != uint32_t(int32_t(player) >> 16))
        return player;
    // Everybody hears who was thrown out
    match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kAnyGame, .which = match_news::any::kPlayerWasThrownOut, .otherPlayer = player,
            .otherTeam = Load32(TlsElement(ctx, kPlayers, player, 880) + 312) });
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    // +20 of the player is the hardware number of the console
    const uint32_t watcher = Load32(kSimulationWatcher);
    const uint32_t machine = Call(ctx, base, session_find_console_by_machine, Load32(watcher + 12) + 32, entry + 20);
    if (machine == kNone)
        return machine;
    return Call(ctx, base, session_host_drops_console, Load32(watcher + 12), machine, 0u);
})

// Gives a text for a kind of multiplayer game, such as its name, in the language of the console.
//   In:  r3 name: the number of the text's name
//        r4 out: gets the text
// (name unconfirmed)
H3_REPLACE_INT(8220CDF8, game_kind_get_text, {
    const uint32_t name = ctx.r3.u32, out = ctx.r4.u32;
    // Without a text it is empty
    Store16(out, 0);
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (name == kNone)
        return name;
    if (name == 0)
        return 0;
    if (globals == 0)
        return name;
    // +416 of the tag "globals" is the tag for multiplayer; its first list has the texts at +68
    const uint32_t multiplayerTag = Load32(globals + 416);
    if (multiplayerTag == kNone)
        return name;
    const uint32_t multiplayer = TagData(multiplayerTag);
    if (int32_t(Load32(multiplayer)) <= 0)
        return name;
    return Call(ctx, base, text_list_read, Load32(Load32(multiplayer + 4) + 68), name, out);
})

// Does nothing.
H3_REPLACE_INT(8220CE60, game_engine_do_nothing_4, {
    return ctx.r3.u32;
})

// Takes a piece of the game state for what the game tells the players.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8220CE68, game_engine_texts_take_state, {
    constexpr uint32_t kGameStateSetTls376 = 0x82205E70;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kLocalGameEngineGlobals, kGameStateSetTls376);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8220CF08, game_engine_texts_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, game_engine_texts_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8220CF20, game_engine_texts_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kLocalGameEngineGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for multiplayer games.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8220CF40, game_engine_take_state, {
    constexpr uint32_t kGameStateSetGameEngineGlobals = 0x82205E80;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kGameEngineGlobals, kGameStateSetGameEngineGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8220CFE0, game_engine_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, game_engine_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8220CFF8, game_engine_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kGameEngineGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Turns a text with two bytes for each letter into one with one byte, up to 32 letters. Letters that aren't plain ones become a question
// mark.
//   In:  r3 out: where to put it, 32 letters
//        r4 the text
H3_REPLACE_INT(8220D080, text_narrow_32, {
    const uint32_t out = ctx.r3.u32, text = ctx.r4.u32;
    constexpr uint32_t kRoom = 32, kLastPlain = 127;
    for (uint32_t place = 0; place < kRoom; ++place)
    {
        // The last place is for the 0 at the end
        const uint32_t letter = Load16(text + place * 2);
        Store8(out + place, place == kRoom - 1 ? 0 : letter <= kLastPlain ? letter : '?');
        if (letter == 0)
            break;
    }
    return out;
})

// Calls the third function of the object that this one holds.
//   In:  r3 holder: the object; +4 the one it holds
//   Out: r3 = what it leaves
// (name unconfirmed)
H3_REPLACE_INT(8220DEF0, rules_forward_question_1, {
    const uint32_t holder = ctx.r3.u32;
    const uint32_t held = Load32(holder + 4);
    return CallMethod(ctx, base, held, 8);
})

// Calls the sixth function of the object that this one holds.
//   In:  r3 holder: the object; +4 the one it holds
//   Out: r3 = what it leaves
// (name unconfirmed)
H3_REPLACE_INT(8220DF08, rules_forward_question_2, {
    const uint32_t holder = ctx.r3.u32;
    const uint32_t held = Load32(holder + 4);
    return CallMethod(ctx, base, held, 20);
})

// Calls the fourth function of the object that this one holds.
//   In:  r3 holder: the object; +4 the one it holds
//   Out: r3 = what it leaves
// (name unconfirmed)
H3_REPLACE_INT(8220DF20, rules_forward_question_3, {
    const uint32_t holder = ctx.r3.u32;
    const uint32_t held = Load32(holder + 4);
    return CallMethod(ctx, base, held, 12);
})
