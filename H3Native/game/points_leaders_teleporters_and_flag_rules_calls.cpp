// Functions for counting points in multiplayer, for who leads, for teleporters, and for the rules of Assault (matches with bombs).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/match_statistics_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7940, game_is_not_kind_four);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(82111810, multiplayer_object_iterator_next);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821D9370, player_set_facing);
H3_GAME_FUNCTION(821D9B70, player_from_index);
H3_GAME_FUNCTION(821DAB48, player_change_spawn_number);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(82222FC8, player_note_betrayal);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82244D00, statistics_set_number);
H3_GAME_FUNCTION(82245008, statistics_count_with_weapon);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(822786B0, team_has_no_lives);
H3_GAME_FUNCTION(8227AEA0, spawn_place_has_room);
H3_GAME_FUNCTION(8229B5E8, points_add_to_player);
H3_GAME_FUNCTION(8229B748, points_add_to_team);
H3_GAME_FUNCTION(8229D2D8, teleporter_choose_exit);
H3_GAME_FUNCTION(8229D558, teleporter_has_receiver);
H3_GAME_FUNCTION(8229D830, teleporter_area_has_something);
H3_GAME_FUNCTION(8229D8D8, teleporter_get_exit_place);
H3_GAME_FUNCTION(8229DA00, teleporter_exit_is_blocked);
H3_GAME_FUNCTION(8229DBA0, teleporter_send_object);
H3_GAME_FUNCTION(8229DDF8, teleporter_mark_object);
H3_GAME_FUNCTION(8229DF00, teleporter_tell_blocked);
H3_GAME_FUNCTION(8229DF60, teleporter_get_wait_time);
H3_GAME_FUNCTION(8229E140, visible_objects_list_update);
H3_GAME_FUNCTION(8229E4A8, leaders_get);
H3_GAME_FUNCTION(8229EC68, leaders_compare_teams);
H3_GAME_FUNCTION(8229F0C8, leaders_get_place);
H3_GAME_FUNCTION(8229F1F8, leaders_count_teams_ahead);
H3_GAME_FUNCTION(822A02E0, game_event_find_text_for_player);
H3_GAME_FUNCTION(822A1A28, bomb_match_construct_places);
H3_GAME_FUNCTION(822A2D00, bomb_match_plant_bomb);
H3_GAME_FUNCTION(822A37F8, flag_places_construct);
H3_GAME_FUNCTION(822E1300, engine_make_player_mark);
H3_GAME_FUNCTION(822E1C00, match_player_may_pick_up);
H3_GAME_FUNCTION(822E5FB0, flags_check);
H3_GAME_FUNCTION(822E6D50, flag_player_is_near);
H3_GAME_FUNCTION(822E7020, player_is_in_enemy_flag_area);
H3_GAME_FUNCTION(822FE5D8, player_name_get_message);
H3_GAME_FUNCTION(822FE928, game_area_switch);
H3_GAME_FUNCTION(822FE9B8, game_area_is_on);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82351C40, object_get_spawn_place);
H3_GAME_FUNCTION(82351D30, area_contains_point);
H3_GAME_FUNCTION(82351E38, player_is_in_area);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9A60, game_rules_note_change);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    namespace actions = h3::native::actions;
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
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNumberKinds = 0x82032CB8;  // {our number, theirs, kind of game or 0 for all}
    constexpr uint32_t kForwardX = 0x8203AACC;  // the usual direction
    constexpr uint32_t kOrderNow = 0x82041002;  // the same for the moment
    constexpr uint32_t kOrderByRound = 0x82041004;  // by what the players are put in order for a round
    constexpr uint32_t kOrderByMatch = 0x8204100C;  // the same for the whole match
    constexpr uint32_t kLeadersData = 0x82F03BE4;  // the players in order, from byte 4 of such a list
    constexpr uint32_t kLeadersTeams = 0x82F03C24;  // the teams in order
    constexpr uint32_t kLeadersPlaces = 0x82F03C44;  // the place of each player
    constexpr uint32_t kLeadersTeamPlaces = 0x82F03C54;  // the place of each team
    constexpr uint32_t kLeadersCount = 0x82F03C5C;  // how many players there are
    constexpr uint32_t kLeadersTeamCount = 0x82F03C5E;  // how many teams there are
}

// Gives one of the general texts of multiplayer.
//   In:  r3 which: which text
//        r4 out: gets the text
// (name unconfirmed)
H3_REPLACE_INT(8229AAB0, engine_get_general_text, {
    const uint32_t which = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t globals = Load32(kGameGlobalsTag);
    const uint32_t tag = Load32(globals + 416);
    // The tag for multiplayer: its first list belongs to all kinds of games, and has the texts at +28
    const uint32_t settings = TagData(tag);
    Store16(out, 0);
    if (int32_t(Load32(settings)) <= 0)
        return which;
    const uint32_t texts = Load32(Load32(settings + 4) + 28);
    if (texts == kNone)
        return which;
    // The number stands for a name in the list of texts
    const uint32_t textName = Call(ctx, base, player_name_get_message, which);
    return Call(ctx, base, text_list_find, texts, textName, out);
})

// Lets all players of a team come back at once. (In scripts: mp_respawn_override_timers)
//   In:  r3 the team
H3_REPLACE_INT(8229AB28, mp_respawn_override_timers, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return team;
    // Only a real team: 0 to 7
    if (int16_t(team) < 0)
        return team;
    if (int16_t(team) >= 8)
        return team;
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all players who take part
    const uint32_t isFound = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    if (!True(isFound))
        return isFound;
    while (true)
    {
        const uint32_t entry = Load32(frame.Address(0));
        // Only this team (+312), and only those who still wait (+632: how many ticks)
        if (Load32(entry + 312) == Signed16(team) && int32_t(Load32(entry + 632)) > 0)
        {
            const uint32_t player = Load32(frame.Address(8));
            Store32(entry + 632, 0);
            Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + uint32_t(uint16_t(player)) * 24 + 66228, 0);
            Call(ctx, base, player_rules_changed, Signed16(uint32_t(uint16_t(player))), 1u);
        }
        const uint32_t isMore = Call(ctx, base, players_iterator_next_active, frame.Address(0));
        if (!True(isMore))
            break;
    }
    return ctx.r3.u32;
})

// Gives an object to a team, or to none.
//   In:  r3 the object
//        r4 the team, or -1 for none
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229AC18, mp_object_set_team, {
    const uint32_t object = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return object;
    if (object == kNone)
        return object;
    // A real team: 0 to 7
    if (int16_t(team) != -1)
    {
        if (int16_t(team) < 0)
            return object;
        if (int16_t(team) >= 8)
            return object;
    }
    const uint32_t objectData = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (objectData == 0)
        return 0;
    // The other consoles hear of it, too
    Store16(objectData + 212, team);
    return Call(ctx, base, object_changed, object, 1024u);
})

// Notes that the points of everybody must be told to the other machines.
//   In:  r3 points: the points of all players and teams
// (name unconfirmed)
H3_REPLACE_INT(8229ACB8, points_share_everything, {
    const uint32_t points = ctx.r3.u32;
    Store8(points + 1024, 1);
    // On a client nothing has to be told
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    // Bits 0 to 15 stand for the players, 16 to 23 for the teams
    Store32(points + 1028, Load32(points + 1028) | 0xFFFFFF);
    return ctx.r3.u32;
})

// Adds the points of the last round to those of the match, and begins the next one with zeros.
//   In:  r3 the points: 52 bytes for each of 16 players {+0 of this round, +2 of the match, .., +22 enemies killed without dying, +24
//        shortly after another, +28 when the last one, +32 of the same team in a row, +36 to +42 with special weapons, +44 that team, +46 (byte)
//        the round stays to be seen, +48 the last weapon}, from 832 on 24 bytes for each of 8 teams {+0 of this round, +2 of the match, .., +22
//        (byte) as above}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229AD18, points_begin_round, {
    const uint32_t points = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t out = points;
    for (uint32_t player = 0; player < 16; ++player)
    {
        const uint32_t at = points + 28 + player * 52;
        // Go through 16 players: the numbers of the last round begin at zero
        const uint32_t roundPoints = Load16(at - 28);
        Store16(at - 6, 0);
        Store32(at, 0);
        Store16(at - 4, 0);
        Store32(at + 4, 0);
        Store16(at + 8, 0);
        Store16(at + 10, 0);
        Store16(at + 12, 0);
        Store16(at + 14, 0);
        Store32(at + 20, 0);
        Store16(at + 16, kNone);
        // The points of the round are added to those of the whole match
        if (roundPoints == 0 || Load8(at + 18) != 0)
            continue;
        // The match's own number, for the statistics, too (7 is the one for these points)
        const uint32_t matchPoints = Load16(at - 26);
        const uint32_t sum = roundPoints + matchPoints;
        Store16(at - 26, sum);
        Call(ctx, base, statistics_set_number, player, kNone, uint32_t(statistics::number::kInGameTotalScore), Signed16(sum));
        // When the match is over (+63528) the points of the last round stay, with a mark that they are counted already
        if (Load8(TlsSlot(ctx, kGame) + 63528) == 0)
            Store16(at - 28, 0);
        else
            Store8(at + 18, 1);
        out = Call(ctx, base, game_rules_note_change, ShiftBit(player));
    }
    uint32_t outToo = out;
    for (uint32_t team = 0; team < 8; ++team)
    {
        // The same for 8 teams
        const uint32_t teamAt = points + 854 + team * 24;
        const uint32_t teamPoints = Load16(teamAt - 22);
        if (teamPoints == 0 || Load8(teamAt) != 0)
            continue;
        const uint32_t teamMatchPoints = Load16(teamAt - 20);
        const uint32_t teamSum = teamPoints + teamMatchPoints;
        Store16(teamAt - 20, teamSum);
        Call(ctx, base, statistics_set_number, kNone, team, uint32_t(statistics::number::kInGameTotalScore), Signed16(teamSum));
        if (Load8(TlsSlot(ctx, kGame) + 63528) == 0)
            Store16(teamAt - 22, 0);
        else
            Store8(teamAt, 1);
        outToo = Call(ctx, base, game_rules_note_change, ShiftBit(team + 16));
    }
    // Who leads has to be found out again
    for (uint32_t i = 0; i < 2; ++i)
        Store32(kLeadersNoted + i * 128, kNone);
    return outToo;
})

// Takes the points of all players and teams out of the statistics of the match. There they are stored twice as large, because the lowest bit says
// that a number was changed.
//   In:  r3 points: the points of all players and teams
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229AE90, points_take_from_results, {
    constexpr uint32_t kPlayersOfMatch = 16, kTeams = 8, kKindsOfNumbers = 14;
    constexpr uint32_t kPlayerPoints = 52, kTeamPoints = 24, kTeamsAt = 832, kToTellAt = 1028;  // of `points`
    const uint32_t points = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Only when the statistics of a match that is over have come from the host
    if (Load8(kStatisticsHasPlaces) != 0)
    {
        // Which kind of game was it?
        const bool hasEngine = EngineOfMatch(ctx) != 0;
        const uint32_t resultKind = hasEngine ? CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), 0) : 0;
        // Each kind of number: {where it is here, where in the statistics, for which kind of game or 0 for all}
        const auto Take = [&](uint32_t to, uint32_t from) {
            for (uint32_t i = 0; i < kKindsOfNumbers; ++i)
            {
                const uint32_t number = kNumberKinds - 8 + i * 12, onlyFor = Load32(number + 8);
                if (onlyFor == 0 || onlyFor == resultKind)
                    Store16(to + Load32(number) * 2, Load16(from + Load32(number + 4) * 2) >> 1);
            }
        };
        // Each player and each team whose numbers aren't to be told to the others anyway: one bit each, first the players
        const auto IsToTell = [&](uint32_t bit) { return (Load32(points + kToTellAt) & ShiftBit(bit)) != 0; };
        for (uint32_t i = 0; i < kPlayersOfMatch; ++i)
            if (Load8(kStatisticsPlayers + i * 304) != 0 && !IsToTell(i))
                Take(points + i * kPlayerPoints, kStatisticsCounts + i * 1048);
        for (uint32_t i = 0; i < kTeams; ++i)
            if (Load8(kStatisticsTeams + i * 4) != 0 && !IsToTell(kPlayersOfMatch + i))
                Take(points + kTeamsAt + i * kTeamPoints, kStatisticsTeamCounts + i * 102);
    }
    return Call(ctx, base, game_rules_note_change, 0x1FFFFFFu);
})

// Compares the points with what the other machines were told last, and notes which players and teams differ.
//   In:  r3 points: the points of all players and teams (see points_begin_round)
//        r4 changed: which ones may have changed, one bit each; gets those that have: 0 to 15 players, 16 to 23 teams, 24 the end of the round
//        r6 told: what the others were told: 24 bytes for each player and team, +576 the end of the round
//   Out: r3 = which ones have changed
// (name unconfirmed)
H3_REPLACE_INT(8229B0E0, points_shared_note_changes, {
    const uint32_t points = ctx.r3.u32, changed = ctx.r4.u32, told = ctx.r6.u32;
    constexpr uint32_t kEndOfRound = 0x1000000;
    GuestFrame frame(ctx, base, 96);
    uint32_t changedNow = 0;
    // Has this player or team changed? The first 22 bytes and a mark are compared with what the others were told, and then remembered
    const auto Compare = [&](uint32_t which, uint32_t own, uint32_t ownMark, uint32_t known) {
        const uint32_t bit = ShiftBit(which);
        if ((Load32(changed) & bit) == 0 || (CompareBytes(own, known, 22) == 0 && Load8(ownMark) == Load8(known + 22)))
            return;
        Call(ctx, base, memory_copy, known, own, 22u);
        Store8(known + 22, Load8(ownMark));
        changedNow |= bit;
    };
    // The players: 52 bytes for each, the mark is at +46
    for (uint32_t i = 0; i < 16; ++i)
        Compare(i, points + i * 52, points + i * 52 + 46, told + i * 24);
    // The teams, 24 bytes for each, the mark is at +22. Bit 8 of the state of the game: it is played in teams
    if (EngineOfMatch(ctx) != 0
        && (Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) & 8) != 0)
        for (uint32_t i = 0; i < 8; ++i)
            Compare(16 + i, points + 832 + i * 24, points + 832 + i * 24 + 22, told + 384 + i * 24);
    // May the end of the round have changed?
    if ((Load32(changed) & kEndOfRound) != 0 && Load8(points + 1032) != Load8(told + 576))
    {
        Store8(told + 576, Load8(points + 1032));
        changedNow |= kEndOfRound;
    }
    Store32(changed, changedNow);
    return ctx.r3.u32;
})

// Takes the points of players and teams that another machine has sent.
//   In:  r3 points: the points of all players and teams
//        r4 changed: which ones were sent
//        r6 sent: what was sent
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8229B340, points_shared_take, {
    const uint32_t points = ctx.r3.u32, changed = ctx.r4.u32, sent = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    for (uint32_t player = 0; player < 16; ++player)
    {
        const uint32_t sentMark = sent + 22 + player * 24;
        // Go through 16 players
        const uint32_t markAt = points + 46 + player * 52;
        if ((ShiftBit(player) & changed) == 0)
            continue;
        // More betrayals than before? Those at this console have to know it
        const uint32_t countNew = SignedShort(sentMark - 12);
        const uint32_t countOld = SignedShort(markAt - 36);
        const uint32_t more = countNew - countOld;
        if (int32_t(more) > 0)
        {
            const uint32_t mapped = Call(ctx, base, player_from_index, player);
            if (mapped != kNone && (Load32(((uint32_t(uint16_t(mapped)) + 29) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals))) != kNone)
            {
                for (uint32_t i = 0; i < more; ++i)
                    Call(ctx, base, player_note_betrayal, mapped);
            }
        }
        // The points
        Call(ctx, base, memory_copy, markAt - 46, sentMark - 22, 22u);
        Store8(markAt, Load8(sentMark));
    }
    if (!(EngineOfMatch(ctx) == 0
        || (Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) & 8) == 0))
    {
        // Now the teams, one after another
        if ((changed & 0x10000) != 0)
        {
            Call(ctx, base, memory_copy, points + 832, sent + 384, 22u);
            Store8(points + 854, Load8(sent + 406));
        }
        if ((changed & 0x20000) != 0)
        {
            Call(ctx, base, memory_copy, points + 856, sent + 408, 22u);
            Store8(points + 878, Load8(sent + 430));
        }
        if ((changed & 0x40000) != 0)
        {
            Call(ctx, base, memory_copy, points + 880, sent + 432, 22u);
            Store8(points + 902, Load8(sent + 454));
        }
        if ((changed & 0x80000) != 0)
        {
            Call(ctx, base, memory_copy, points + 904, sent + 456, 22u);
            Store8(points + 926, Load8(sent + 478));
        }
        if ((changed & 0x100000) != 0)
        {
            Call(ctx, base, memory_copy, points + 928, sent + 480, 22u);
            Store8(points + 950, Load8(sent + 502));
        }
        if ((changed & 0x200000) != 0)
        {
            Call(ctx, base, memory_copy, points + 952, sent + 504, 22u);
            Store8(points + 974, Load8(sent + 526));
        }
        if ((changed & 0x400000) != 0)
        {
            Call(ctx, base, memory_copy, points + 976, sent + 528, 22u);
            Store8(points + 998, Load8(sent + 550));
        }
        if ((changed & 0x800000) != 0)
        {
            Call(ctx, base, memory_copy, points + 1000, sent + 552, 22u);
            Store8(points + 1022, Load8(sent + 574));
        }
    }
    // Whether the round is over
    if ((changed & 0x1000000) != 0)
        Store8(points + 1032, Load8(sent + 576));
    // A console that only takes part remembers what it was told
    if (!(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
        return 1;
    Store32(points + 1028, changed | Load32(points + 1028));
    return 1;
})

// Changes a number of a player, such as points or kills. Such a number stays between -30000 and 30000.
//   In:  r3 points: the points of all players and teams (see points_begin_round)
//        r4 the player
//        r5 which: which number, counted in steps of 2 bytes
//        r6 amount: how much to add
//        r7 statistic: which number of the statistics it is, or kNone
//        r8 isForTeam: 1 to add it to the player's team as well
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229B5E8, points_add_to_player, {
    const uint32_t points = ctx.r3.u32, player = ctx.r4.u32, which = ctx.r5.u32, amount = ctx.r6.u32, statistic = ctx.r7.u32;
    const uint32_t isForTeam = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    // The old number and the new one, which stays between -30000 and 30000
    // 26 numbers of 2 bytes for each player
    const uint32_t playerOffset = uint32_t(uint16_t(player)) * 26;
    const uint32_t place = playerOffset + which;
    const uint32_t offset = place << 1;
    const uint32_t old = SignedShort(offset + points);
    uint32_t newNumber = 0;
    const uint32_t sum = Signed16(amount) + old;
    if (int32_t(sum) <= -30000)
        newNumber = 0xFFFF8AD0;
    else if (int32_t(sum) < 30000)
        newNumber = int32_t(sum) <= -30000 ? 0xFFFF8AD0 : sum;
    else
        newNumber = 30000;
    Store16(offset + points, newNumber);
    const uint32_t told = Call(ctx, base, game_rules_note_change, ShiftBit(uint32_t(uint16_t(player))));
    uint32_t out = told;
    // The statistics of the player want to know it, too
    if (statistic != kNone)
    {
        out = Call(ctx, base, statistics_set_number, uint32_t(uint16_t(player)), kNone, statistic,
            SignedShort(offset + points));
    }
    // It also counts for the team
    if (True(isForTeam))
    {
        // Only while one of the 10 kinds of games is played
        if (EngineOfMatch(ctx) != 0)
        {
            const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
            out = hasTeams;
            if (True(hasTeams) && uint32_t(uint16_t(player)) != kNone && int32_t(uint32_t(uint16_t(player))) >= 0 &&
                int32_t(uint32_t(uint16_t(player))) < int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
            {
                const uint32_t size = Load32(TlsSlot(ctx, kPlayers) + 36);
                const uint32_t entries = Load32(TlsSlot(ctx, kPlayers) + 68);
                const uint32_t entryOffset = size * uint32_t(uint16_t(player));
                const uint32_t entry = entryOffset + entries;
                if (Load16(entry) != 0)
                {
                    const uint32_t team = Load32(entry + 312);
                    if (int32_t(team) >= 0 && int32_t(team) < 8)
                        return Call(ctx, base, points_add_to_team, points, team, which, amount, statistic);
                }
            }
        }
    }
    return out;
})

// Changes a number of a team.
//   In:  r3 points: the points of all players and teams
//        r4 the team
//        r5 which: which number
//        r6 amount: how much to add
//        r7 statistic: which number of the statistics it is, or kNone
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229B748, points_add_to_team, {
    const uint32_t points = ctx.r3.u32, team = ctx.r4.u32, which = ctx.r5.u32, amount = ctx.r6.u32, statistic = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    // The teams come after the 16 players (416 numbers), 12 numbers for each
    const uint32_t teamOffset = team * 12;
    const uint32_t place = teamOffset + which;
    const uint32_t numberPlace = place + 416;
    const uint32_t offset = numberPlace << 1;
    const uint32_t old = SignedShort(offset + points);
    const uint32_t sum = Signed16(amount) + old;
    // The number stays between -30,000 and 30,000. In each case the others and the statistics hear of it
    if (int32_t(sum) > -30000)
    {
        if (int32_t(sum) >= 30000)
        {
            Store16(offset + points, 30000);
            const uint32_t told = Call(ctx, base, game_rules_note_change, ShiftBit(team + 16));
            if (statistic == kNone)
                return told;
            return Call(ctx, base, statistics_set_number, kNone, team, statistic, SignedShort(offset + points));
        }
        Store16(offset + points, sum);
        const uint32_t told = Call(ctx, base, game_rules_note_change, ShiftBit(team + 16));
        if (statistic == kNone)
            return told;
        return Call(ctx, base, statistics_set_number, kNone, team, statistic, SignedShort(offset + points));
    }
    // This is -30,000
    Store16(offset + points, 0xFFFF8AD0);
    const uint32_t told = Call(ctx, base, game_rules_note_change, ShiftBit(team + 16));
    if (statistic == kNone)
        return told;
    return Call(ctx, base, statistics_set_number, kNone, team, statistic, SignedShort(offset + points));
})

// Counts a kill: the number of kills, how many without dying, how many shortly after another, how many of the same team in a row, and how many with
// special weapons.
//   In:  r3 points: the points of all players and teams (see points_begin_round)
//        r4 player: who has killed
//        r5 victim: who was killed
//        r6 time: when the last kill must have been at least to count as shortly before
//        r7 damage: with what: the lower two bits say how (1 into the head, 3 run over), the rest is the kind of weapon
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229BFD8, points_player_has_killed, {
    const uint32_t points = ctx.r3.u32, player = ctx.r4.u32, victim = ctx.r5.u32, time = ctx.r6.u32, damage = ctx.r7.u32;
    constexpr uint32_t kTeamBestStreaks = 0x82A39C8A;
    constexpr uint32_t kIntoTheHead = 1, kRunOver = 3;  // how
    constexpr uint32_t kShotgun = 13, kSniperRifle = 14, kBeamRifle = 15, kSword = 25;  // with what
    GuestFrame frame(ctx, base, 96);
    const uint32_t playerIndex = player & 0xFFFF, weapon = (damage & 0xFF) >> 2, how = damage & 3;
    // One more kill for the player and for the team, and with this weapon. A hit on the head counts once more
    Call(ctx, base, points_add_to_player, points, player, uint32_t(statistics::kKills), 1u, uint32_t(statistics::number::kKills), 1u);
    Call(ctx, base, statistics_count_with_weapon, playerIndex, uint32_t(statistics::kDamageKills), weapon);
    if (how == kIntoTheHead)
        Call(ctx, base, statistics_count_with_weapon, playerIndex, uint32_t(statistics::kDamageHeadshots), weapon);
    // The points of the player, 52 bytes {.., +22 kills without dying, +24 kills shortly after another, +28 when the last one was, +32 how many of
    // the same team in a row, +36 to +42 kills with special weapons, +44 that team, +48 the last weapon}
    const uint32_t entry = points + playerIndex * 52, streak = Load16(entry + 22) + 1;
    const uint32_t best = Load8(kKeepsStatistics) != 0 ? Load16(kStatisticsBestSpree + playerIndex * 1048) >> 1 : kNone;
    Store16(entry + 22, streak);
    // How many without dying? It may be the best number so far, also of the team
    if (int16_t(best) < int16_t(streak))
        Call(ctx, base, statistics_set_number, playerIndex, kNone, uint32_t(statistics::number::kMostKillsInARow), Signed16(streak));
    if (True(Call(ctx, base, engine_has_teams)))
    {
        const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
        if (team < 8)
        {
            const uint32_t teamBest = Load8(kKeepsStatistics) != 0 ? Load16(kTeamBestStreaks + team * 102) >> 1 : kNone,
                           streakNow = SignedShort(entry + 22);
            if (int16_t(teamBest) < int32_t(streakNow))
                Call(ctx, base, statistics_set_number, kNone, team, uint32_t(statistics::number::kMostKillsInARow), streakNow);
        }
    }
    // Soon after the last one: one more in a row. Otherwise it is the first one of a new row
    const bool isSoon = int32_t(Load32(entry + 28)) >= int32_t(time);
    Store16(entry + 24, isSoon ? Load16(entry + 24) + 1 : 1);
    // And were they all from the same team?
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    const uint32_t victimTeam = True(hasTeams) ? Load32(TlsElement(ctx, kPlayers, victim, 880) + 312) : kNone;
    if (victimTeam >= 8)
    {
        Store16(entry + 44, kNone);
        Store32(entry + 32, 0);
    }
    else if (isSoon && victimTeam == SignedShort(entry + 44))
        Store32(entry + 32, Load32(entry + 32) + 1);
    else
    {
        Store32(entry + 32, 1);
        Store16(entry + 44, victimTeam);
    }
    // Another weapon: count its hits anew
    if (weapon != Load32(entry + 48))
    {
        Store32(entry + 48, weapon);
        for (uint32_t i = 0; i < 4; ++i)
            Store16(entry + 36 + i * 2, 0);
    }
    const auto Count = [&](uint32_t at) { Store16(entry + at, Load16(entry + at) + 1); };
    if (weapon == kShotgun)
        Count(38);
    else if (weapon == kSniperRifle || weapon == kBeamRifle)
    {
        if (how <= kIntoTheHead)
            Count(36);
    }
    else if (weapon == kSword)
        Count(40);
    // 2 is a kind of damage without a weapon; here it counts like being run over
    else if (weapon == 2 || how == kRunOver)
        Count(42);
    // When it was, for the next time
    Store32(entry + 28, Load32(TlsSlot(ctx, kGameTime) + 12));
    // Who leads has to be found out again
    for (uint32_t i = 0; i < 2; ++i)
        Store32(kLeadersNoted + i * 128, kNone);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals), Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) | 1);
    return hasTeams;
})

// Counts a death: also as suicide, or as betrayal by another player, and begins the rows of kills anew.
//   In:  r3 points: the points of all players and teams
//        r4 the player
//        r5 killer: who did it, or kNone
//        r6 isSuicide: 1 if nobody else has done it
//        r7 isBetrayal: 1 if it was somebody of the same team
//        r8 damage: with what it was done
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229C318, points_player_has_died, {
    const uint32_t points = ctx.r3.u32, player = ctx.r4.u32, killer = ctx.r5.u32, isSuicide = ctx.r6.u32, isBetrayal = ctx.r7.u32;
    const uint32_t damage = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    // One more death
    Call(ctx, base, points_add_to_player, points, player, uint32_t(statistics::kDeaths), 1u, uint32_t(statistics::number::kDeaths), 1u);
    const uint32_t weapon = damage >> 2;
    const uint32_t counted = Call(ctx, base, statistics_count_with_weapon, uint32_t(uint16_t(player)), uint32_t(statistics::kDamageDeaths),
        weapon & 0x3F);
    uint32_t out = 0;
    if (True(isSuicide))
    {
        // Nobody else is to blame
        Call(ctx, base, points_add_to_player, points, player, uint32_t(statistics::kSuicides), 1u, uint32_t(statistics::number::kSuicides), 1u);
        out = Call(ctx, base, statistics_count_with_weapon, uint32_t(uint16_t(player)),
            uint32_t(statistics::kDamageSuicides), weapon & 0x3F);
    }
    else
    {
        out = counted;
        // A friend did it: note that
        if (True(isBetrayal) && killer != kNone)
        {
            if ((Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((uint32_t(uint16_t(killer)) + 29) << 2))) != kNone)
                Call(ctx, base, player_note_betrayal, killer);
            Call(ctx, base, points_add_to_player, points, killer, uint32_t(statistics::kBetrayals), 1u, uint32_t(statistics::number::kBetrayals), 1u);
            out = Call(ctx, base, statistics_count_with_weapon, uint32_t(uint16_t(killer)),
                uint32_t(statistics::kDamageBetrayals), weapon & 0x3F);
            const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880);
            // The one who died may forgive it
            if (Load32(playerData + 712) == kNone)
            {
                Store32(playerData + 712, killer);
                out = Call(ctx, base, player_rules_changed, Signed16(player), 1024u);
            }
        }
    }
    // The rows of hits of the one who died are over
    const uint32_t playerOffset = uint32_t(uint16_t(player)) * 52;
    const uint32_t entry = playerOffset + points;
    Store16(entry + 22, 0);
    Store16(entry + 24, 0);
    Store32(entry + 32, 0);
    Store32(entry + 28, kNone);
    Store16(entry + 36, 0);
    Store16(entry + 38, 0);
    Store16(entry + 40, 0);
    Store16(entry + 42, 0);
    Store32(entry + 48, 0);
    Store16(entry + 44, kNone);
    // Who leads has to be found out again
    for (uint32_t i = 0; i < 2; ++i)
        Store32(kLeadersNoted + i * 128, kNone);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals), Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) | 1);
    return out;
})

// Looks which players stand in a teleporter, and sends them to another one.
//   In:  r3 the teleporter: 112 bytes {+0 its area, .., +96 the object, .., +104 how long until it can be used again, +108 (byte)
//        somebody waits in it}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229CCC0, teleporter_check_players, {
    const uint32_t teleporter = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    // Only a teleporter that sends (10), or one that does both ways (9)
    const uint32_t objectData = Data(ctx, Load32(teleporter + 96)), kind = Load8(SignedShort(objectData + 340) + objectData + 2);
    if (kind != 9 && kind != 10)
        return teleporter;
    const double one = Real(kOne), half = Real(kHalf);
    // Go through all players {the player's data, +4 the table, +8 the player's number, +12 where in the table}
    const uint32_t search = frame.Address(0);
    BeginTableSearch(search + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, iterator_next_skipping_unowned, search)))
    {
        const uint32_t player = Load32(search), number = Load32(search + 8), body = Load32(player + 40);
        // Only who is on foot: nothing holds the character (+16)
        const uint32_t bodyData = body != kNone ? Data(ctx, body) : 0;
        if (bodyData == 0 || Load32(bodyData + 16) != kNone)
            continue;
        // Is the player inside of it?
        if (!True(Call(ctx, base, player_is_in_area, number, teleporter)))
        {
            // Or near it? The same shape, a bit larger
            const uint32_t area = frame.Address(64);
            const auto Grow = [&](uint32_t at, double by) { StoreFloat(area + at, Single(Real(area + at) + by)); };
            Call(ctx, base, memory_copy, area, teleporter, 80u);
            Grow(76, half);
            Grow(12, one);
            Grow(20, half);
            Grow(16, half);
            Grow(8, Load32(area) == 3 ? one : half);
            if (True(Call(ctx, base, player_is_in_area, number, area)))
                Store32(player + 4, Load32(player + 4) | 0x100);
            continue;
        }
        Store32(player + 4, Load32(player + 4) | 0x100);
        // Another console decides
        if (!True(Call(ctx, base, game_is_not_kind_four)))
            continue;
        // Somebody waits in it. But who has come out of here just now may stay
        Store8(teleporter + 108, 1);
        if ((Load32(player + 4) & 0x200) != 0)
            continue;
        // Find an exit and send the player there
        const uint32_t exit = Call(ctx, base, teleporter_choose_exit, teleporter, Load32(player + 40));
        if (True(Call(ctx, base, teleporter_send_object, teleporter, exit, Load32(player + 40))))
        {
            // Tell everybody {.., +4 what has happened, .., +12 and +16 who}
            const uint32_t news = frame.Address(16);
            match_news::Send(ctx, base, news,
                { .kind = match_news::kAnyGame, .which = match_news::any::kHasTeleported, .listener = number, .player = number });
            Store8(teleporter + 108, 0);
        }
        // There are exits, but something stands in front of them
        else if (Load32(teleporter + 104) == 0 && True(Call(ctx, base, teleporter_has_receiver, teleporter)))
            Call(ctx, base, teleporter_tell_blocked, number);
    }
    return ctx.r3.u32;
})

// Looks which loose things, such as weapons and grenades, lie in a teleporter, and sends them to another one.
//   In:  r3 the teleporter: 112 bytes {+0 its area, .., +96 the object, .., +108 (byte) something waits in it}
// (name unconfirmed)
H3_REPLACE_INT(8229CF40, teleporter_check_things, {
    const uint32_t teleporter = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t objectData = Data(ctx, Load32(teleporter + 96));
    const uint32_t kind = Load8(SignedShort(objectData + 340) + objectData + 2);
    // Only one that does both ways (9), or that sends (10)
    if (!(Signed8(kind) == 9 || Signed8(kind) == 10))
        return teleporter;
    // A search through all objects that belong to the match, but not players and such
    Store32(frame.Address(16), 0);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(32), 0);
    Store32(frame.Address(40), 0x86868686);
    Store32(frame.Address(20), 40);
    Store32(frame.Address(28), 0x20000);
    Store32(frame.Address(36), kNone);
    const uint32_t isFound = Call(ctx, base, multiplayer_object_iterator_next, frame.Address(16));
    if (!True(isFound))
        return isFound;
    while (true)
    {
        const uint32_t thing = Load32(frame.Address(36));
        const uint32_t thingData = Call(ctx, base, object_try_and_get_and_verify_type, thing, kNone);
        if (thingData != 0)
        {
            const uint32_t partOffset = SignedShort(thingData + 340);
            // Only an object with settings for matches: its bits say whether it stands in a teleporter
            if (partOffset != kNone)
            {
                const uint32_t part = partOffset + thingData;
                if (part != 0)
                {
                    Call(ctx, base, object_get_origin, thing, frame.Address(0));
                    const uint32_t isInside = Call(ctx, base, area_contains_point, frame.Address(0), teleporter);
                    if (True(isInside))
                    {
                        Store16(part, uint32_t(Load16(part)) | 512);
                        Store8(teleporter + 108, 1);
                        // Bit 1,024: it has just come out of one. Then it must first leave the area
                        if (((uint32_t(Load16(part)) >> 10) & 1) == 0)
                        {
                            const uint32_t exit = Call(ctx, base, teleporter_choose_exit, teleporter, thing);
                            const uint32_t isSent = Call(ctx, base, teleporter_send_object, teleporter, exit, thing);
                            Store8(teleporter + 108, (uint32_t(uint8_t(isSent)) == 0 ? 1u : 0u));
                        }
                    }
                }
            }
        }
        const uint32_t isMore = Call(ctx, base, multiplayer_object_iterator_next, frame.Address(16));
        if (!True(isMore))
            break;
    }
    return ctx.r3.u32;
})

// Looks which vehicles with a player at the wheel are in a teleporter, and sends them to another one.
//   In:  r3 the teleporter
// (name unconfirmed)
H3_REPLACE_INT(8229D0C0, teleporter_check_vehicles, {
    const uint32_t teleporter = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    // Only a teleporter that sends (10), or one that does both ways (9)
    const uint32_t objectData = Data(ctx, Load32(teleporter + 96)), kind = Load8(SignedShort(objectData + 340) + objectData + 2);
    if (kind != 9 && kind != 10)
        return teleporter;
    // Go through all vehicles (kind 1 of objects is bit 2)
    const uint32_t search = frame.Address(16);
    BeginObjectSearch(search, 2);
    while (True(Call(ctx, base, multiplayer_object_iterator_next, search)))
    {
        const uint32_t vehicle = Load32(search + 20), vehicleData = Call(ctx, base, object_try_and_get_and_verify_type, vehicle, kNone);
        if (vehicleData == 0)
            continue;
        // +340 says where its part for multiplayer games is {2 bytes with bits, ..}
        const uint32_t partOffset = SignedShort(vehicleData + 340), part = partOffset + vehicleData;
        if (partOffset == kNone || part == 0)
            continue;
        // It moves on its own, and a player drives it
        const uint32_t data = Data(ctx, vehicle), driver = Load32(data + 664);
        if (Load32(data + 16) != kNone || driver == kNone || Load32(Data(ctx, driver) + 380) == kNone)
            continue;
        // Is it inside of the teleporter?
        Call(ctx, base, object_get_origin, vehicle, frame.Address(0));
        if (!True(Call(ctx, base, area_contains_point, frame.Address(0), teleporter)))
            continue;
        // Somebody waits in it. But who has come out of here just now may stay
        Store16(part, Load16(part) | 0x200);
        Store8(teleporter + 108, 1);
        if ((Load16(part) & 0x400) != 0)
            continue;
        // Find an exit and send it there
        const uint32_t exit = Call(ctx, base, teleporter_choose_exit, teleporter, vehicle),
                       isSent = Call(ctx, base, teleporter_send_object, teleporter, exit, vehicle);
        Store8(teleporter + 108, True(isSent) ? 0 : 1);
    }
    return ctx.r3.u32;
})

// Tells whether one can go into a teleporter.
//   In:  r3 the teleporter
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8229D280, teleporter_is_sender, {
    const uint32_t teleporter = ctx.r3.u32;
    const uint32_t objectData = Data(ctx, Load32(teleporter + 96));
    const uint32_t kind = Load8(SignedShort(objectData + 340) + objectData + 2);
    return Signed8(kind) == 9 || Signed8(kind) == 10 ? 1 : 0;
})

namespace
{
    // Is there another teleporter of the same channel that works both ways (kind 9) or in this direction only?
    //   A teleporter in the list of the match: 112 bytes {.., +96 its object}, +84948 how many there are. In the data of the object +340 says
    //   where the part for multiplayer games is {.., +2 (byte) the kind, .., +5 (byte) the channel}
    bool HasPartner(PPCContext& ctx, uint32_t teleporter, uint32_t kindOfPartner)
    {
        const auto PartOf = [&](uint32_t entry) {
            const uint32_t data = Data(ctx, Load32(entry + 96));
            return SignedShort(data + 340) + data;
        };
        const uint32_t first = TlsSlot(ctx, tls::kGameEngineGlobals) + 0x13DD4,
                       end = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 84948) * 112 + first;
        for (uint32_t other = first; other != end; other += 112)
        {
            if (other == teleporter)
                continue;
            const uint32_t part = PartOf(other), kind = Load8(part + 2);
            if ((kind == 9 || kind == kindOfPartner) && Load8(part + 5) == Load8(PartOf(teleporter) + 5))
                return true;
        }
        return false;
    }

}

// Tells whether there is another teleporter of the same channel where one can go in.
//   In:  r3 the teleporter
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8229D478, teleporter_has_sender, {
    const uint32_t teleporter = ctx.r3.u32;
    return HasPartner(ctx, teleporter, 10) ? 1 : 0;
})

// Tells whether there is another teleporter of the same channel where one comes out.
//   In:  r3 the teleporter
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8229D558, teleporter_has_receiver, {
    const uint32_t teleporter = ctx.r3.u32;
    return HasPartner(ctx, teleporter, 11) ? 1 : 0;
})

// Tells whether a teleporter is made for such an object: players, light, heavy and flying vehicles, and loose things each have a
// setting.
//   In:  r3 the teleporter
//        r4 the object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8229D638, teleporter_lets_through, {
    const uint32_t teleporter = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t objectData = Data(ctx, object);
    const uint32_t objectDataToo = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    uint32_t part = 0;
    if (objectDataToo != 0)
    {
        const uint32_t partOffset = SignedShort(objectDataToo + 340);
        part = partOffset == kNone ? 0 : partOffset + objectDataToo;
    }
    const uint32_t kind = Load8(objectData + 154);
    // One bit for each type of object: 1 a character, 2 a vehicle, 0x1000 a giant
    const uint32_t kindBit = ShiftBit(Signed8(kind));
    // The bits at +6 of the settings: 1 not for players, 2, 4 and 8 for the kinds 6 to 8 of vehicles, 16 for things
    if ((kindBit & 0x1003) != 0)
    {
        if ((kindBit & 2) == 0)
        {
            // A character with a player
            if (Load32(objectData + 380) != kNone)
            {
                const uint32_t ownDataPlayers = Data(ctx, Load32(teleporter + 96));
                return (~(uint32_t(Load8(SignedShort(ownDataPlayers + 340) + ownDataPlayers + 6)))) & 1;
            }
        }
        else if (part != 0)
        {
            const uint32_t partKind = Load8(part + 2);
            // Which kind of vehicle is it?
            if (Signed8(partKind) == 6)
            {
                const uint32_t ownDataHeavy = Data(ctx, Load32(teleporter + 96));
                return ((uint32_t(Load8(SignedShort(ownDataHeavy + 340) + ownDataHeavy + 6))) >> 1) & 1;
            }
            if (Signed8(partKind) == 7)
            {
                const uint32_t ownDataLight = Data(ctx, Load32(teleporter + 96));
                return ((uint32_t(Load8(SignedShort(ownDataLight + 340) + ownDataLight + 6))) >> 2) & 1;
            }
            if (Signed8(partKind) == 8)
            {
                const uint32_t ownData = Data(ctx, Load32(teleporter + 96));
                return ((uint32_t(Load8(SignedShort(ownData + 340) + ownData + 6))) >> 3) & 1;
            }
        }
        return 0;
    }
    if (part == 0)
        return 0;
    const uint32_t thingKind = Load8(part + 2);
    // A loose thing: weapons and grenades (see match_things.h)
    if (Signed8(thingKind) == 2 || Signed8(thingKind) == 3)
    {
        const uint32_t ownDataThings = Data(ctx, Load32(teleporter + 96));
        return ((uint32_t(Load8(SignedShort(ownDataThings + 340) + ownDataThings + 6))) >> 4) & 1;
    }
    return 0;
})

// Tells whether something stands in the way at the other teleporter.
//   In:  r3 the teleporter
//        r4 exit_: the other teleporter
//        r5 the object, or kNone
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8229DA00, teleporter_exit_is_blocked, {
    const uint32_t teleporter = ctx.r3.u32, exit = ctx.r4.u32, object = ctx.r5.u32;
    constexpr uint32_t kCharacterType = 0, kVehicleType = 1, kNoCluster = 255;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Without an object only ask whether something is there
    if (object == kNone)
        return True(Call(ctx, base, teleporter_area_has_something, exit)) ? 1 : 0;
    // Where would it stand? A character needs room for its whole body there
    const uint32_t type = Load8(ObjectEntry(ctx, object) + 3), place = frame.Address(24), cluster = frame.Address(0);
    Call(ctx, base, teleporter_get_exit_place, teleporter, exit, object, place);
    if (type == kCharacterType)
    {
        if (!True(Call(ctx, base, spawn_place_has_room, Load32(Data(ctx, object)), place)))
            return 1;
    }
    else if (type == kVehicleType)
    {
        // (The original looks where a vehicle would be, but does nothing with the answer)
        if (Load32(Data(ctx, object)) == kNone)
            return 1;
        Call(ctx, base, cluster_reference_from_point, cluster, place);
    }
    // Its middle has to be inside of the level, too
    const uint32_t middle = frame.Address(8), origin = frame.Address(40);
    Call(ctx, base, object_get_center_of_mass, object, middle);
    Call(ctx, base, object_get_origin, object, origin);
    for (uint32_t at = 0; at < 12; at += 4)
        StoreFloat(middle + at, Single(Single(Real(place + at) - Real(origin + at)) + Real(middle + at)));
    Call(ctx, base, cluster_reference_from_point, cluster, middle);
    return Load8(cluster) == kNoCluster ? 1 : 0;
})

// Sends an object to another teleporter: it keeps its speed, but flies and looks where the other one points.
//   In:  r3 the teleporter
//        r4 exit_: the other teleporter
//        r5 the object
//   Out: r3 = 1 if it was sent
// (name unconfirmed)
H3_REPLACE_INT(8229DBA0, teleporter_send_object, {
    const uint32_t teleporter = ctx.r3.u32, exit = ctx.r4.u32, object = ctx.r5.u32;
    constexpr uint32_t kCanBeControlled = 0x1003;  // kinds of objects: characters (bit 0), vehicles (bit 1) and giants (bit 12)
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    if (exit == 0 || object == kNone)
        return 0;
    // Does something stand in the way?
    if (True(Call(ctx, base, teleporter_exit_is_blocked, teleporter, exit, object)))
        return 0;
    // Where is the exit, and which way does it look?
    const uint32_t direction = frame.Address(0), velocity = frame.Address(16), place = frame.Address(32), up = frame.Address(48),
                   spin = frame.Address(64);
    Call(ctx, base, object_get_spawn_place, Load32(exit + 96), place, direction, up);
    Call(ctx, base, teleporter_get_exit_place, teleporter, exit, object, place);
    const uint32_t data = Data(ctx, object);
    // It keeps its speed, but moves the way that the exit looks
    Call(ctx, base, object_get_velocities, object, velocity, spin);
    const double x = Real(velocity), y = Real(velocity + 4), z = Real(velocity + 8);
    const double speed = Single(std::sqrt(Single(z * z + Single(y * y + Single(x * x)))));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(velocity + i, Single(Real(direction + i) * speed));
    Call(ctx, base, object_move_and_tell, object, place, direction, up, 0u, 0u);
    Call(ctx, base, object_set_velocities_and_wake, object, velocity, spin);
    // The player looks the same way, but neither up nor down. If nothing is left of the direction then, they look the usual way
    const auto LookThere = [&](uint32_t player) {
        const double zero = Real(kZero);
        StoreFloat(direction + 8, zero);
        Call(ctx, base, vector3d_normalize, direction);
        if (ctx.f1.f64 == zero)
            Copy(direction, kForwardX, 12);
        Call(ctx, base, player_set_facing, player, direction);
    };
    if ((ShiftBit(Signed8(Load8(data + 154))) & kCanBeControlled) != 0)
    {
        const uint32_t unit = Data(ctx, object), player = Load32(unit + 380);
        if (player != kNone)
        {
            LookThere(player);
            Call(ctx, base, player_change_spawn_number, player);
            Call(ctx, base, player_rules_changed, Signed16(player), 0x10000u);
        }
        // A vehicle: its driver looks that way
        else if (Load8(unit + 154) == 1 && Load32(unit + 16) == kNone)
        {
            const uint32_t driver = Load32(unit + 664), driverPlayer = driver != kNone ? Load32(Data(ctx, driver) + 380) : kNone;
            if (driverPlayer != kNone)
                LookThere(driverPlayer);
        }
    }
    // It must not go back at once; and the teleporter rests for a while
    Call(ctx, base, teleporter_mark_object, object);
    Store32(teleporter + 100, Call(ctx, base, teleporter_get_wait_time));
    return 1;
})

// Marks an object and what hangs on it as just sent, so that it isn't sent back at once.
//   In:  r3 the object
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229DDF8, teleporter_mark_object, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t current = object;
    // The object and all that comes after it in the same list (+12)
    while (true)
    {
        const uint32_t objectDataToo = Call(ctx, base, object_try_and_get_and_verify_type, current, kNone);
        uint32_t part = 0;
        if (objectDataToo != 0)
        {
            const uint32_t partOffset = SignedShort(objectDataToo + 340);
            part = partOffset == kNone ? 0 : partOffset + objectDataToo;
        }
        const uint32_t objectData = Data(ctx, current);
        // 512: it is in a teleporter, 1,024: it was just sent
        if (part != 0)
            Store16(part, uint32_t(Load16(part)) | 1536);
        if ((ShiftBit(Signed8(Load8(objectData + 154))) & 0x1003) != 0)
        {
            const uint32_t player = Load32(Data(ctx, current) + 380);
            if (player != kNone)
            {
                const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880);
                Store32(playerData + 4, Load32(playerData + 4) | 768);
            }
        }
        uint32_t outNow = objectDataToo;
        if (Load32(objectData + 16) == kNone && Load32(objectData + 8) != kNone)
        {
            // The original really passes 1 here, not the object
            outNow = Call(ctx, base, teleporter_mark_object, 1u);
        }
        const uint32_t next = Load32(objectData + 12);
        if (next == kNone)
            return outNow;
        current = next;
    }
    return 0;
})

// Tells a player that the other teleporter is blocked ("teleporter blocked").
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229DF00, teleporter_tell_blocked, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Only this player hears it
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kAnyGame, .which = match_news::any::kTeleporterIsBlocked, .listener = player, .player = player });
})

// Tells how many ticks a teleporter needs until it can be used again (the "teleporter recharge time" of the tag for multiplayer).
//   Out: r3 = how many ticks, or 0 if the tag isn't there
// (name unconfirmed)
H3_REPLACE_INT(8229DF60, teleporter_get_wait_time, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (globals == 0)
        return 0;
    // The tag for multiplayer; +16 are the settings for a running match, and in them +280 all the numbers
    const uint32_t settings = TagData(Load32(globals + 416));
    if (settings == 0)
        return 0;
    const uint32_t gameSettings = Load32(settings + 16);
    if (gameSettings == 0)
        return 0;
    const uint32_t constants = Load32(gameSettings + 280);
    if (constants != 0)
    {
        // Seconds into ticks, rounded
        const double seconds = Real(constants + 316);
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        const double half = Real(kHalf);
        return ToWhole(Single(ToReal(ticksPerSecond) * seconds + half));
    }
    return 0;
})

// Finds the teleporter that belongs to an object.
//   In:  r3 the object
//   Out: r3 = the teleporter, or 0
// (name unconfirmed)
H3_REPLACE_INT(8229DFF8, teleporter_find_by_object, {
    const uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return 0;
    // The teleporters of the match: 112 bytes each, and how many there are. +96 is the object that stands for it
    const uint32_t first = TlsSlot(ctx, tls::kGameEngineGlobals) + 0x13DD4, end = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 84948) * 112 + first;
    for (uint32_t teleporter = first; teleporter != end; teleporter += 112)
        if (Load32(teleporter + 96) == object)
            return teleporter;
    return 0;
})

// Prepares the list of teleporters, and lets none of them be in use.
//   In:  r3 teleporters: the list: 32 teleporters of 112 bytes, +3584 how many, +3588 for what, +3592 and +3596 which objects
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229E060, teleporters_initialize, {
    const uint32_t teleporters = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Look for all objects that can be a teleporter
    Store32(teleporters + 3588, 8);
    Store32(teleporters + 3592, 1088);
    Store32(teleporters + 3596, 112);
    const uint32_t cleared = Call(ctx, base, visible_objects_list_update, teleporters);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return cleared;
    if (teleporters == (Load32(teleporters + 3584) * 112 + teleporters))
        return cleared;
    for (uint32_t teleporter = teleporters; teleporter != (Load32(teleporters + 3584) * 112 + teleporters); teleporter += 112)
    {
        const uint32_t isInUse = Call(ctx, base, game_area_is_on, teleporter);
        // (It ends after the first one that was in use)
        if (True(isInUse))
        {
            if (teleporter == 0)
                return isInUse;
            return Call(ctx, base, game_area_switch, teleporter, 0u);
        }
    }
    return ctx.r3.u32;
})

// Tells on which place a player is.
//   In:  r3 the player
//        r4 order: 0 by the round, 1 by the match, others for the moment
//   Out: r3 = the place, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8229E388, leaders_get_player_place, {
    const uint32_t player = ctx.r3.u32, order = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, leaders_get, frame.Address(0), order);
    // {the players in their order, .., +64 the teams, +96 the places of the players, +112 of the teams, +120 how many players,
    // +122 teams}
    const uint32_t count = SignedShort(frame.Address(120));
    if (int32_t(count) <= 0)
        return kNone;
    uint32_t at = frame.Address(0);
    // Look for the player, and give the place that belongs to that line
    for (uint32_t place = 0; int32_t(place) < int32_t(count); ++place)
    {
        if (player == Load32(at))
            return Signed8(Load8(place + frame.Address(96)));
        at = at + 4;
    }
    return kNone;
})

// Tells on which place a team is.
//   In:  r3 the team
//        r4 order: 0 by the round, 1 by the match, others for the moment
//   Out: r3 = the place, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8229E418, leaders_get_team_place, {
    const uint32_t team = ctx.r3.u32, order = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, leaders_get, frame.Address(0), order);
    // {the players in their order, .., +64 the teams, +96 the places of the players, +112 of the teams, +120 how many players,
    // +122 teams}
    const uint32_t count = SignedShort(frame.Address(122));
    if (int32_t(count) <= 0)
        return kNone;
    uint32_t at = frame.Address(64);
    // Look for the team, and give the place that belongs to that line
    for (uint32_t place = 0; int32_t(place) < int32_t(count); ++place)
    {
        if (team == Load32(at))
            return Signed8(Load8(place + frame.Address(112)));
        at = at + 4;
    }
    return kNone;
})

// Gives the players and teams in the order of their points. A list is made only once in each step.
//   In:  r3 out: gets the list, 124 bytes
//        r4 order: 0 for the round, 1 for the match, others for the moment
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229E4A8, leaders_get, {
    const uint32_t out = ctx.r3.u32, order = ctx.r4.u32;
    constexpr uint32_t kPlayerIsBehind = 0x8229EFA0, kTeamIsBehind = 0x8229F058;
    GuestFrame frame(ctx, base, 144);
    // There are three lists, 128 bytes each {since when it is right, +4 the list: 16 players, +64 8 teams, +96 the places of the players,
    // +112 the places of the teams, +120 how many players, +122 how many teams}
    const uint32_t offset = order << 7, list = kLeadersData + offset, teams = kLeadersTeams + offset;
    const uint32_t playerCountAt = kLeadersCount + offset, teamCountAt = kLeadersTeamCount + offset;
    // Only once in a tick; later questions get the same answer
    if (Load32(TlsSlot(ctx, kGameTime) + 12) != Load32(kLeadersNoted + offset))
    {
        // By which rules are they put in order?
        const uint32_t rules = order < 1 ? kOrderByRound : order == 1 ? kOrderByMatch : kOrderNow;
        const auto Sort = [&](uint32_t entries, uint32_t count, uint32_t isBehind, uint32_t request) {
            Store32(request, rules);
            Store8(request + 4, 0);
            if (Signed16(count) >= 2)
                Call(ctx, base, sort_values, entries, Signed16(count), isBehind, request);
        };
        Call(ctx, base, memory_fill, list, 0u, 124u);
        // All players into the list
        BeginTableSearch(frame.Address(20), TlsSlot(ctx, kPlayers));
        const auto NextPlayer = [&] {
            const uint32_t player = Call(ctx, base, data_iterator_next, frame.Address(20));
            Store32(frame.Address(16), player);
            return player != 0;
        };
        while (NextPlayer())
        {
            Store32(list + (SignedShort(playerCountAt) << 2), Load32(frame.Address(24)));
            Store16(playerCountAt, Load16(playerCountAt) + 1);
        }
        Sort(list, Load16(playerCountAt), kPlayerIsBehind, frame.Address(0));
        // Which place has each? Players with the same number share one
        for (uint32_t i = 0; int32_t(i) < Short(playerCountAt); ++i)
            Store8(kLeadersPlaces + offset + i, Call(ctx, base, leaders_get_place, Load32(list + i * 4), list, order));
        // In games with teams the same for the teams that play (one bit for each at +14 of the state of the match)
        const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
        if (EngineOfMatch(ctx) != 0 && (Load32(match) & 8) != 0)
        {
            for (uint32_t team = 0; team < 8; ++team)
            {
                if ((Load16(match + 14) & ShiftBit(team)) == 0)
                    continue;
                Store32(teams + (SignedShort(teamCountAt) << 2), team);
                Store16(teamCountAt, Load16(teamCountAt) + 1);
            }
            Sort(teams, Load16(teamCountAt), kTeamIsBehind, frame.Address(8));
            for (uint32_t i = 0; int32_t(i) < Short(teamCountAt); ++i)
                Store8(kLeadersTeamPlaces + offset + i, Call(ctx, base, leaders_count_teams_ahead, Load32(teams + i * 4), list, order));
        }
        Store32(kLeadersNoted + offset, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    // The asker gets a copy
    return Call(ctx, base, memory_copy, out, list, 124u);
})

// Compares two players by one rule: who is still there, has lives left, or more points, kills, or fewer deaths.
//   In:  r3 first: the first player
//        r4 second: the second player
//        r5 rule: which rule
//        r6 isStarted: 1 once the game has begun
//   Out: r3 = below 0 if the first one is ahead, above 0 if the second one is, or 0
// (name unconfirmed)
H3_REPLACE_INT(8229E930, leaders_compare_players, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, rule = ctx.r5.u32, isStarted = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    const uint32_t points = EngineOfMatch(ctx) != 0 ? match + 0xFEA8 : 0;
    // By how much has the second player more of something? The points of a match are 2 bytes each, 52 bytes for each player
    const auto Compare = [&](uint32_t at) {
        const auto Number = [&](uint32_t player) { return SignedShort(uint32_t(uint16_t(player)) * 52 + points + at); };
        return Number(second) - Number(first);
    };
    const auto DataOf = [&](uint32_t player) { return TlsElement(ctx, kPlayers, player, 880); };
    // Each rule compares one thing. The number is one byte; what is above 20 or below 0 compares nothing
    switch (Signed8(rule))
    {
    case 0:
        // Without teams: who has left the game goes last
        if (True(Call(ctx, base, engine_has_teams)))
            return 0;
        return ((Load32(DataOf(first) + 4) >> 1) & 1) - ((Load32(DataOf(second) + 4) >> 1) & 1);
    case 1:
        // Is the player still in the game?
        return (Load32(DataOf(second) + 4) & 1) - (Load32(DataOf(first) + 4) & 1);
    case 2:
    {
        // Who has no lives left goes last
        const uint32_t firstIsOut = Call(ctx, base, player_has_no_lives, first), secondIsOut = Call(ctx, base, player_has_no_lives, second);
        return (True(firstIsOut) ? 1u : 0u) - (True(secondIsOut) ? 1u : 0u);
    }
    case 4:
        // Rounds that were won, the points of the round, and of the match
        return Compare(14);
    case 5:
        return Compare(0);
    case 6:
        return Compare(2);
    case 7:
        // Kills, once the game has begun
        return True(isStarted) ? Compare(4) : 0;
    case 8:
        // Deaths: fewer are better
        return True(isStarted) ? 0 - Compare(6) : 0;
    case 9:
        // Help with kills
        return True(isStarted) ? Compare(12) : 0;
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 20:
        // These compare the teams of both
        return Call(ctx, base, leaders_compare_teams, Load32(DataOf(first) + 312), Load32(DataOf(second) + 312), rule, isStarted);
    case 19:
    {
        // This one belongs to the kind of game itself: its function 30
        const uint32_t engine = True(isStarted) ? Call(ctx, base, multiplayer_engine_get) : 0;
        return engine != 0 ? CallMethod(ctx, base, engine, 120, first, second, isStarted, DataOf(second), 0u) : 0;
    }
    default:
        return 0;
    }
})

// Compares two teams by one rule.
//   In:  r3 first: the first team
//        r4 team: the second team
//        r5 rule: which rule
//        r6 isStarted: 1 once the game has begun
//   Out: r3 = below 0 if the first one is ahead, above 0 if the second one is, or 0
// (name unconfirmed)
H3_REPLACE_INT(8229EC68, leaders_compare_teams, {
    const uint32_t first = ctx.r3.u32, team = ctx.r4.u32, rule = ctx.r5.u32, isStarted = ctx.r6.u32;
    constexpr uint32_t kTeams = 8, kTeamSize = 24;
    // The rules that compare teams; the lower ones compare players
    enum Rule : int32_t
    {
        kPlays = 10, kHasLives, kPointsNow, kPointsOfRound, kPointsOfMatch, kKills, kFewerDeaths, kBestRow, kNumber, kNothing, kOwnOfMode
    };
    GuestFrame frame(ctx, base, 16);
    // What is counted in this match. (A kind of game without functions of its own has nothing to count)
    const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals);
    const uint32_t counted = EngineOfMatch(ctx) != 0 ? globals + 0xFEA8 : 0;
    if (first >= kTeams || team >= kTeams)
        return 0;
    const bool hasTeams = True(Call(ctx, base, engine_has_teams));
    const int32_t which = int32_t(Signed8(rule));
    if (!hasTeams || first == team || which < kPlays || which > kOwnOfMode)
        return 0;
    // Above 0 if the second one has more
    const auto Compare = [&](uint32_t at) { return uint32_t(Short(counted + team * kTeamSize + at) - Short(counted + first * kTeamSize + at)); };
    switch (which)
    {
    case kPlays:
    {
        // Does anybody play in it?
        const bool firstPlays = True(Call(ctx, base, team_is_active, first)), secondPlays = True(Call(ctx, base, team_is_active, team));
        return uint32_t(int32_t(secondPlays) - int32_t(firstPlays));
    }
    case kHasLives:
    {
        const bool secondIsOut = True(Call(ctx, base, team_has_no_lives, team)), firstIsOut = True(Call(ctx, base, team_has_no_lives, first));
        return uint32_t(int32_t(firstIsOut) - int32_t(secondIsOut));
    }
    case kPointsNow:
        return Compare(846);
    case kPointsOfRound:
        return Compare(832);
    case kPointsOfMatch:
        return Compare(834);
    }
    // These only count once the game has begun. At last the number of the team decides
    if (!True(isStarted))
        return 0;
    switch (which)
    {
    case kKills:
        return Compare(836);
    case kFewerDeaths:
        return uint32_t(-int32_t(Compare(838)));
    case kBestRow:
        return Compare(844);
    case kNumber:
        return first - team;
    case kOwnOfMode:
        if (const uint32_t engine = Call(ctx, base, multiplayer_engine_get); engine != 0)
            return CallMethod(ctx, base, engine, 124, first, team, isStarted, 0u, counted);
    }
    return 0;
})

// Tells what stands for the rules of the game that is played on the network: which kind of shared thing it is.
//   Out: r3 = the kind, or kNone if no such game is played
// (name unconfirmed)
H3_REPLACE_INT(8229F760, engine_get_shared_kind, {
    // There are the kinds 1 to 10, each with a list of functions; this is the one at +236
    const uint32_t engine = EngineOfMatch(ctx);
    if (engine == 0)
        return kNone;
    return CallMethod(ctx, base, engine, 236);
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8229F7B8, engine_does_nothing, {
    return ctx.r3.u32;
})

// Tells under which number the state of the game is known on the network.
//   Out: r3 = the number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8229F810, engine_get_shared_object, {
    // Only while one of the 10 kinds of games is played
    if (EngineOfMatch(ctx) == 0)
        return kNone;
    return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 48);
})

// Tells under which number the state of a player is known on the network.
//   In:  r3 the player
//   Out: r3 = the number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8229F860, engine_get_shared_player_object, {
    const uint32_t player = ctx.r3.u32;
    // Only while one of the 10 kinds of games is played
    if (EngineOfMatch(ctx) == 0)
        return kNone;
    return Load32(((Signed16(player) + 13) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals));
})

// Lets the kind of game that is played take its state from the host.
//   In:  r3 changes: which parts are new
//        r4 size: how many bytes the state has
//        r5 the state
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8229F8C0, engine_state_apply, {
    const uint32_t changes = ctx.r3.u32, size = ctx.r4.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t engine = EngineOfMatch(ctx);
    const uint32_t isTaken = CallMethod(ctx, base, engine, 268, changes, size, state);
    // Bit 4: the state is known now
    if (True(isTaken))
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals), Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) | 4);
    return isTaken;
})

// Collects the players who are told of an event.
//   In:  r3 event: the news: {.., +12 only for this player, or kNone for everybody}
//        r4 out: gets the players, up to 16
//        r6 countOut: gets how many
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A01F8, game_event_find_receivers, {
    const uint32_t event = ctx.r3.u32, out = ctx.r4.u32, countOut = ctx.r6.u32;
    constexpr uint32_t kMostPlayers = 16;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, memory_fill, out, kNone, kMostPlayers * 4);
    const uint32_t onlyPlayer = Load32(event + 12);
    Store32(countOut, 0);
    // For one player only, if there is something to say to that player
    if (onlyPlayer != kNone)
    {
        const uint32_t text = Call(ctx, base, game_event_find_text_for_player, onlyPlayer, event);
        if (text != 0)
            Store32(out, onlyPlayer);
        Store32(countOut, text != 0 ? 1 : 0);
        return text;
    }
    // For everybody: go through all players who take part
    const uint32_t players = frame.Address(0);
    Store32(players + 12, kNone);
    Store32(players + 8, kNone);
    Store32(players + 4, TlsSlot(ctx, kPlayers));
    uint32_t count = 0, hasNext = Call(ctx, base, players_iterator_next_active, players);
    while (True(hasNext) && count < kMostPlayers)
    {
        // Is there a text for this player?
        const uint32_t player = Load32(players + 8);
        if (Call(ctx, base, game_event_find_text_for_player, player, event) != 0)
        {
            Store32(out + count * 4, player);
            ++count;
        }
        hasNext = Call(ctx, base, players_iterator_next_active, players);
    }
    Store32(countOut, count);
    return hasNext;
})

// Finds what is said and shown for an event: the first entry in the tag for multiplayer that fits the event, the listener, and the player who reads
// it.
//   In:  r3 player: who reads it
//        r4 event: the news: {+0 the group, +4 which event, .., +16 the player and +20 the team that have caused it, +24 the player and +28 the
//        team to whom it is done}
//        r5 audience: for whom: 0 the player who has caused it, 1 that team, 2 the player to whom it is done, 3 that team, 4 all
//   Out: r3 = the entry, or 0
// (name unconfirmed)
H3_REPLACE_INT(822A03B8, game_event_find_text, {
    const uint32_t player = ctx.r3.u32, event = ctx.r4.u32, audience = ctx.r5.u32;
    constexpr uint32_t kForge = 5, kGroups = 12, kLists = 136;  // the first list in the settings that all matches share; Forge has none
    constexpr uint32_t kEntrySize = 260;
    // What a text needs, or for whom it isn't: the one who has caused it, their team, the one to whom it was done, and that team. In the event these
    // four stand from +16 on
    enum Who : uint32_t { kCauser = 1, kCauserTeam = 2, kVictim = 3, kVictimTeam = 4 };
    // Each group of events has its own list: 0 general, 1 medals and the like, 2 Slayer, 3 Capture the Flag, 4 Oddball, 6 King of the Hill, 7 VIP,
    // 8 Juggernaut, 9 Territories, 10 Assault, 11 Infection
    const uint32_t group = Load32(event), settings = Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 16);
    if (group == kForge || group >= kGroups)
        return 0;
    const uint32_t list = settings + kLists + (group < kForge ? group : group - 1) * 12;
    const auto InEvent = [&](uint32_t who) { return Load32(event + 16 + (who - kCauser) * 4); };
    // An entry: {.., +4 which event, +6 for whom, .., +24 what it needs, +26 for whom it isn't, .., the texts and the sounds}, 2 bytes each
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); ++i)
    {
        const uint32_t entry = Load32(list + 4) + i * kEntrySize;
        if (SignedShort(entry + 4) != Load32(event + 4) || SignedShort(entry + 6) != audience)
            continue;
        // Is the one that it speaks about known?
        if (const uint32_t needed = Load16(entry + 24); needed >= kCauser && needed <= kVictimTeam && InEvent(needed) == kNone)
            continue;
        // Some are for everybody except the one, or the team, that it is about
        if (const uint32_t excluded = Load16(entry + 26); excluded >= kCauser && excluded <= kVictimTeam)
        {
            const bool isTeam = excluded == kCauserTeam || excluded == kVictimTeam;
            if (InEvent(excluded) == (isTeam ? Load32(TlsElement(ctx, kPlayers, player, 880) + 312) : player))
                continue;
        }
        return entry;
    }
    return 0;
})

// The rules of Capture the Flag tell what their thing looks like: gives the tag of the flag, a weapon, from the general settings of
// multiplayer (+44).
//   Out: r3 = the tag, or kNone if no match is running
// (name unconfirmed)
H3_REPLACE_INT(822A0AD0, flag_match_get_flag_tag, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t isRunning = Call(ctx, base, game_engine_is_running);
    if (!True(isRunning))
        return kNone;
    // The tag with the settings for multiplayer
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (globals == 0)
        return kNone;
    const uint32_t settingsTag = Load32(globals + 416);
    if (settingsTag == kNone)
        return kNone;
    const uint32_t settings = TagData(settingsTag);
    if (settings != 0)
    {
        // Its second part names the things of all kinds of matches: +44 the flag, +76 the bomb
        return Load32(Load32(settings + 16) + 44);
    }
    return kNone;
})

// The rules of Assault tell what their thing looks like: gives the tag of the bomb, a weapon, from the general settings of multiplayer (+76).
//   Out: r3 = the tag, or kNone if no match is running
// (name unconfirmed)
H3_REPLACE_INT(822A0B58, bomb_match_get_bomb_tag, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t isRunning = Call(ctx, base, game_engine_is_running);
    if (!True(isRunning))
        return kNone;
    // The tag with the settings for multiplayer
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (globals == 0)
        return kNone;
    const uint32_t settingsTag = Load32(globals + 416);
    if (settingsTag == kNone)
        return kNone;
    const uint32_t settings = TagData(settingsTag);
    if (settings != 0)
    {
        // Its second part names the things of all kinds of matches: +44 the flag, +76 the bomb
        return Load32(Load32(settings + 16) + 76);
    }
    return kNone;
})

// Tells a player that a match of Assault begins ("game start").
//   In:  r4 player: the player whom it is about
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A0BE0, bomb_match_tell_game_start, {
    const uint32_t player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // "Assault begins"
    return match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kAssault, .which = match_news::assault::kBegins, .listener = player });
})

// Tells everybody that a bomb is back at its place. With only one bomb for both teams the text is a different one.
//   In:  r4 team: whose bomb it is
//        r5 isByPlayer: 1 if a player has done it, 0 if it came back alone
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A0C38, bomb_match_tell_bomb_is_back, {
    const uint32_t team = ctx.r4.u32, isByPlayer = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t event = 0;
    // 17 is about the bomb that belongs to nobody. 3: a player brought the bomb of a team back, 4: it came back alone
    if (((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) >> 1) & 1) != 0)
        event = 17;
    else
        event = (uint32_t(uint8_t(isByPlayer)) == 0 ? 1u : 0u) + 3;
    return match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kAssault, .which = event, .otherTeam = team });
})

// When the time of a round is over, tells whether it still goes on because of a bomb: a player who may take it is near it, or it is armed
// (see round_get_ticks_left).
//   In:  r4 bomb: the object
//        f1 distance: how near is near
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822A0CD0, bomb_match_somebody_is_near, {
    const double distance = ctx.f1.f64;
    const uint32_t bomb = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Is a player of the bomb's own team near it?
    const uint32_t isOwnSideNear = Call(ctx, base, flag_player_is_near, bomb, 0u, 1u);
    uint32_t goesOn = 0;
    if (True(isOwnSideNear))
        goesOn = 1;
    // A bomb for both teams belongs to nobody, so players of all teams count
    if (((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) >> 1) & 1) != 0)
    {
        ctx.f1.f64 = distance;
        const uint32_t isAnybodyNear = Call(ctx, base, flag_player_is_near, bomb, 0u, 0u);
        if (True(isAnybodyNear))
            goesOn = 1;
    }
    // +390 of a weapon is the team that it belongs to (8: nobody). Mark 4: the bomb is armed
    const uint32_t team = SignedShort(Data(ctx, bomb) + 390);
    if (team != kNone && (uint32_t(Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63502)) & 4) != 0)
        return 1;
    return goesOn;
})

// Tells which mark is shown over a player: whoever carries a bomb has a special one.
//   In:  r3 engine: the rules of the match
//        r4 controller: the controller of the one who looks, or kNone
//        r5 the player
//        r6 lookedAt: and r7: only handed on
//        r8 out: gets the mark {.., +4 the color, +8 the picture, .., +16 bits}
//   Out: r3 = 1 if one is shown
// (name unconfirmed)
H3_REPLACE_INT(822A12D8, bomb_match_get_player_mark, {
    const uint32_t engine = ctx.r3.u32, controller = ctx.r4.u32, player = ctx.r5.u32, lookedAt = ctx.r6.u32, isPlain = ctx.r7.u32, out = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isShown = Call(ctx, base, engine_make_player_mark, engine, controller, player, lookedAt, isPlain, out);
    if (!True(isShown))
        return isShown;
    // Bombs, flags and skulls are weapons of kind 1
    const uint32_t bomb = Call(ctx, base, player_find_weapon_of_type, player, 1u);
    if (bomb == kNone)
        return isShown;
    const uint32_t color = Load32(out + 4);
    // 5 is the picture of the bomb. Without a color of its own the mark gets the color 1
    Store32(out + 8, 5);
    if (color == kNone)
        Store32(out + 4, 1);
    Store32(out + 16, Load32(out + 16) | 1);
    return isShown;
})

// Notes that a player has picked up a bomb, and tells everybody.
//   In:  r3 first: given back
//        r4 the weapon
//        r5 unit: who took it
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A1360, bomb_match_bomb_taken, {
    const uint32_t first = ctx.r3.u32, weapon = ctx.r4.u32, unit = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    // Only on the console that leads the match, and only for a bomb (a weapon of kind 1)
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return first;
    const uint32_t weaponData = Data(ctx, weapon);
    if (Load16(TagData(Load32(weaponData)) + 1028) != 1)
        return first;
    const uint32_t team = SignedShort(weaponData + 390);
    const uint32_t unitData = Data(ctx, unit);
    const uint32_t player = Load32(unitData + 380);
    if (team == kNone)
        return first;
    // Mark 1: the bomb isn't at its place any more. Mark 4, armed, goes away
    const uint32_t entry = TlsSlot(ctx, tls::kGameEngineGlobals) + team;
    const uint32_t marks = Load8(entry + 63502);
    Store8(entry + 63502, marks | 1);
    Store8(entry + 63502, (marks | 1) & 0xFB);
    Call(ctx, base, engine_state_note_change, 0x4000u);
    // The time until a lost bomb comes back starts again: no second is over (-1), and no tick of the next one
    if (team <= 8)
    {
        Store16(((team + 0x7BFE) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
        Store16(((team + 0x7C1E) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
        Call(ctx, base, engine_state_note_change, 8192u);
    }
    // The statistics count it, and everybody is told
    const uint32_t noted = Call(ctx, base, statistics_add, uint32_t(uint16_t(Load32(unitData + 380))),
        Load32(TlsElement(ctx, kPlayers, player, 880) + 312), 20u, 1u);
    if (Load32(unitData + 380) == kNone)
        return noted;
    if (team > 8)
        return noted;
    // Who has taken whose bomb
    const uint32_t playerNow = Load32(unitData + 380), playerTeam = Load32(TlsElement(ctx, kPlayers, playerNow, 880) + 312);
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kAssault, .which = match_news::assault::kBombTaken, .player = playerNow, .team = playerTeam, .otherTeam = team });
})

// Notes that a player has dropped a bomb, and tells everybody.
//   In:  r3 engine: the rules of the match
//        r4 the weapon
//        r5 unit: who had it
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A1508, bomb_match_bomb_dropped, {
    const uint32_t engine = ctx.r3.u32, weapon = ctx.r4.u32, unit = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    // Only on the console that leads the match, and only for a bomb (a weapon of kind 1)
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    const uint32_t weaponData = Data(ctx, weapon);
    if (Load16(TagData(Load32(weaponData)) + 1028) != 1)
        return engine;
    const uint32_t team = SignedShort(weaponData + 390);
    if (team > 8)
        return engine;
    const uint32_t unitData = Data(ctx, unit);
    uint32_t out = engine;
    uint32_t engineNow = TlsSlot(ctx, tls::kGameEngineGlobals);
    // From now on the time runs until it comes back
    if ((uint32_t(Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63502)) & 1) != 0)
    {
        Store16(((team + 0x7BFE) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
        const uint32_t noted = Call(ctx, base, engine_state_note_change, 8192u);
        Store16(((team + 0x7C1E) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
        out = noted;
        engineNow = TlsSlot(ctx, tls::kGameEngineGlobals);
    }
    if (Load32(unitData + 380) == kNone)
        return out;
    // While the game itself takes the bomb out of the hands, to plant it, that is no news
    if ((uint32_t(Load16(engineNow + 63444)) & 1) != 0)
        return out;
    // Who has dropped whose bomb
    const uint32_t player = Load32(unitData + 380), playerTeam = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kAssault, .which = match_news::assault::kBombDropped, .player = player, .team = playerTeam, .otherTeam = team });
})

// Tells whether a player may pick up a weapon. Bombs: only the one of the own team, or the one that belongs to nobody, and none that is armed.
//   In:  r4 the player
//        r5 the weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822A1678, bomb_match_may_take_weapon, {
    const uint32_t player = ctx.r4.u32, weapon = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t weaponData = Data(ctx, weapon);
    const uint32_t weaponKind = SignedShort(TagData(Load32(weaponData)) + 1028);
    uint32_t mayTake = 1;
    // Usual weapons: what holds for all kinds of matches
    if (weaponKind != 1)
        mayTake = Call(ctx, base, match_player_may_pick_up, 0u, player);
    if (!True(mayTake))
        return mayTake;
    if (player == kNone)
        return mayTake;
    if (weapon == kNone)
        return mayTake;
    const uint32_t team = SignedShort(weaponData + 390);
    if (weaponKind != 1)
        return mayTake;
    if (team == kNone)
        return mayTake;
    // Mark 4: the bomb is armed, nobody may take it now
    if ((uint32_t(Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63502)) & 4) != 0)
        return 0;
    // +436 of the rules: 2 = one bomb for all, which belongs to nobody (8)
    if (Load16(Load32(kBombRules) + 436) == 2 && team == 8)
        return 1;
    if (team == Load32(TlsElement(ctx, kPlayers, player, 880) + 312))
        return mayTake;
    return 0;
})

// Gives how many seconds a round of Assault may go on after its time is over, if a team is about to win ("sudden death").
//   Out: r3 = the seconds; 0: not at all, -1: as long as it takes
// (name unconfirmed)
H3_REPLACE_INT(822A17A8, bomb_match_get_sudden_death_time, {
    return uint32_t(Load16(Load32(kBombRules) + 442));
})

// Looks after the bombs once in a while: each team has its bomb, and whoever has changed over to another team loses the bomb of the old one.
// The work with the number of the bombs is the same as for flags.
//   Out: r3 = 1 if every team had exactly one bomb
// (name unconfirmed)
H3_REPLACE_INT(822A17B8, bomb_match_check_carriers, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t done = Call(ctx, base, flags_check);
    for (uint32_t team = 0; team < 8; ++team)
    {
        // {the bomb, .., +8 the weapon, +12 the player who carries it}
        const uint32_t bomb = Call(ctx, base, engine_record_find, Signed16(team));
        if (bomb == 0 || Load32(bomb) == kNone)
            continue;
        const uint32_t carrier = Load32(bomb + 12);
        if (carrier == kNone)
            continue;
        const uint32_t weapon = Load32(bomb + 8);
        if (weapon != kNone && Load32(TlsElement(ctx, kPlayers, carrier, 880) + 312) != team)
        {
            // Task 46: the character drops it
            Call(ctx, base, unit_begin_plain_task, weapon, actions::kPrimaryWeaponDrop);
        }
    }
    return done;
})

// Clears what is noted about the bomb of a team when it is at its place again, and lets the other consoles know.
//   In:  r4 the team; 8 = the bomb that belongs to nobody
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A1868, bomb_match_reset_bomb, {
    const uint32_t team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Neither lost (seconds and ticks) ..
    Store16(((team + 0x7BFE) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
    Store16(((team + 0x7C1E) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
    Call(ctx, base, engine_state_note_change, 8192u);
    // .. nor about to be armed ..
    Store32(((team + 0x3DF6) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
    Call(ctx, base, engine_state_note_change, 4096u);
    // .. and none of its marks
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63502, 0);
    return Call(ctx, base, engine_state_note_change, 0x4000u);
})

// Prepares a match of Assault: takes the rules, and no bomb has been touched.
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(822A18E8, bomb_match_begin, {
    GuestFrame frame(ctx, base, 32);
    // The rules of the match, if it is one for several players (2)
    const uint32_t rules = RulesOfMatch(ctx);
    // Checks that they are rules for this kind of match (9 is Assault), and notes where they are
    CallMethod(ctx, base, rules + 4, 32, 9u, kBombRules);
    // Where bombs stand and where they must be brought: all empty
    const uint32_t state = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    if (state != 0)
        Call(ctx, base, bomb_match_construct_places, state);
    Call(ctx, base, memory_fill, state, 0u, 5828u);
    for (uint32_t i = 0, secondsAt = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF7FC; i < 9; ++i, secondsAt += 2)
    {
        // For how many seconds each bomb has been lying, or armed: not at all
        Store16(secondsAt, kNone);
    }
    FillWords(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF7D8, kNone, 9);
    FillWords(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF818, kNone, 9);
    // +436 of the rules: 0 each team has a bomb, 1 only one team has one and the other defends, 2 one bomb for all
    const uint32_t bombKind = SignedShort(Load32(kBombRules) + 436);
    if (bombKind != 1)
    {
        if (bombKind != 2)
        {
            // No bomb has exploded yet
            Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 63428, 0);
            return 1;
        }
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446, uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) | 2);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 63428, 0);
        return 1;
    }
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446, uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) | 1);
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 63428, 0);
    return 1;
})

// Prepares the places for the bombs: nine where they must be brought, and nine where they stand at first (one for each team, one for nobody).
//   In:  r3 state: the state of the match
// (name unconfirmed)
H3_REPLACE_INT(822A1A28, bomb_match_construct_places, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Where they must be brought: 316 bytes for each team
    for (uint32_t i = 0; i < 9; ++i)
        Call(ctx, base, flag_places_construct, state + i * 316);
    // Where they stand at first
    for (uint32_t k = 0; k < 9; ++k)
        Call(ctx, base, flag_places_construct, state + 2844 + k * 316);
    return state;
})

// A match of Assault is over: forgets its rules.
// (name unconfirmed)
H3_REPLACE_INT(822A1A88, bomb_match_end, {
    Store32(kBombRules, 0);
    return ctx.r3.u32;
})

// Looks whether a player who carries a bomb stands where it must be brought, the place of another team. There it has to be armed, which
// takes a few seconds; then it is planted.
//   In:  r4 player: who carries the bomb
//        r5 team: whose bomb it is
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A1A98, bomb_match_try_to_plant, {
    const uint32_t player = ctx.r4.u32, team = ctx.r5.u32;
    GuestFrame frame(ctx, base, 208);
    // Does the player stand in a place of the others?
    const uint32_t isAtGoal = Call(ctx, base, player_is_in_enemy_flag_area, player, frame.Address(0));
    if (!True(isAtGoal))
        return isAtGoal;
    // Mark 4: the bomb is armed. If not, it is armed now, for one tick more
    if ((uint32_t(Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63502)) & 4) == 0)
    {
        const uint32_t armingIndex = team + 0x3DF6;
        const uint32_t offset = armingIndex << 2;
        // The player has only begun: tell everybody (14)
        if (Load32(offset + TlsSlot(ctx, tls::kGameEngineGlobals)) == kNone)
        {
            match_news::Send(ctx, base, frame.Address(16),
                { .kind = match_news::kAssault, .which = 14, .player = player, .team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312) });
        }
        // One tick more. Is it long enough?
        // +446 of the rules: how many seconds it takes to arm a bomb
        const uint32_t rules = Load32(kBombRules);
        const uint32_t secondsNeeded = SignedShort(rules + 446);
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + offset, Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + offset) + 1);
        const uint32_t told = Call(ctx, base, engine_state_note_change, 4096u);
        if (int32_t(Load32(offset + TlsSlot(ctx, tls::kGameEngineGlobals))) < int32_t(ticksPerSecond * secondsNeeded))
            return told;
        // Now it is armed: tell everybody (15). From now on the same number counts how long disarming takes (+448)
        const uint32_t entry = TlsSlot(ctx, tls::kGameEngineGlobals) + team;
        Store8(entry + 63502, uint32_t(Load8(entry + 63502)) | 4);
        Store32(offset + TlsSlot(ctx, tls::kGameEngineGlobals), SignedShort(TlsSlot(ctx, kGameTime) + 4) *
            SignedShort(Load32(kBombRules) + 448));
        match_news::Send(ctx, base, frame.Address(64),
            { .kind = match_news::kAssault, .which = 15, .player = player, .team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312) });
        return Call(ctx, base, engine_state_note_change, 0x4000u);
    }
    // It is armed: put it down here
    const uint32_t bomb = Call(ctx, base, engine_record_find, Signed16(team));
    if (bomb == 0)
        return 0;
    return Call(ctx, base, bomb_match_plant_bomb, Load32(bomb), player, Load32(frame.Address(0)));
})

// Gives a player who carries a bomb other abilities, and again others while the player arms it.
//   In:  r4 the player
//        r5 traits: the player's abilities
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A1C70, bomb_match_add_player_traits, {
    const uint32_t player = ctx.r4.u32, traits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Bombs are weapons of kind 1
    const uint32_t bomb = Call(ctx, base, player_find_weapon_of_type, player, 1u);
    if (bomb == kNone)
        return bomb;
    const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
    // +452 of the rules: for whoever carries a bomb
    const uint32_t added = Call(ctx, base, player_traits_copy, traits, Load32(kBombRules) + 452, 0u);
    // Already armed, or not begun: that is all
    if ((uint32_t(Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63502)) & 4) != 0)
        return added;
    if (int32_t(Load32(((team + 0x3DF6) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals))) <= 0)
        return added;
    // +480: while the bomb is armed
    return Call(ctx, base, player_traits_copy, traits, Load32(kBombRules) + 480, 0u);
})
