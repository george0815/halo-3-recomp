// Functions for more kinds of multiplayer matches: the hills of king of the hill, VIP (each team protects one player) and juggernaut
// (one strong player against all others).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/next_goal.h"
#include "game/screen_marks.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(82206F90, team_get_points);
H3_GAME_FUNCTION(82207148, game_engine_get_points_to_win);
H3_GAME_FUNCTION(822071F0, player_is_waiting);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208668, game_engine_get_round_index);
H3_GAME_FUNCTION(822086C8, game_engine_get_leader);
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(82208C38, player_add_points);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82245250, statistics_note_player_place);
H3_GAME_FUNCTION(8224FC40, game_event_send);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(82278198, teams_assign_to_roles);
H3_GAME_FUNCTION(82278490, team_get_next_active);
H3_GAME_FUNCTION(822E11E0, match_draw_player_marks);
H3_GAME_FUNCTION(822E1300, engine_make_player_mark);
H3_GAME_FUNCTION(822E1798, match_update_player);
H3_GAME_FUNCTION(822E1C60, match_player_killed);
H3_GAME_FUNCTION(822EB060, hills_find_active);
H3_GAME_FUNCTION(822EB330, areas_find_hills);
H3_GAME_FUNCTION(822ECEA0, player_is_vip);
H3_GAME_FUNCTION(822ECF20, player_is_living_vip);
H3_GAME_FUNCTION(822ECFC0, vip_choose_by_chance);
H3_GAME_FUNCTION(822ED118, vip_set);
H3_GAME_FUNCTION(822ED1F8, vip_move_goal);
H3_GAME_FUNCTION(822ED2C0, vip_check_all);
H3_GAME_FUNCTION(822ED458, vip_get_area);
H3_GAME_FUNCTION(822ED550, vip_switch_goal);
H3_GAME_FUNCTION(822ED5E8, vip_choose_next_goal);
H3_GAME_FUNCTION(822ED738, vip_find_active_goal);
H3_GAME_FUNCTION(822ED7B8, vip_clear_goals);
H3_GAME_FUNCTION(822ED920, areas_find_goals_of_vip);
H3_GAME_FUNCTION(822EED20, juggernaut_choose_by_chance);
H3_GAME_FUNCTION(822EEE10, juggernaut_set);
H3_GAME_FUNCTION(822EF068, player_is_juggernaut);
H3_GAME_FUNCTION(822EF0B8, juggernaut_move_goal);
H3_GAME_FUNCTION(822EF180, juggernaut_prepare_goals);
H3_GAME_FUNCTION(822EF3D8, juggernaut_clear_goals);
H3_GAME_FUNCTION(822FE928, game_area_switch);
H3_GAME_FUNCTION(822FE9B8, game_area_is_on);
H3_GAME_FUNCTION(82351830, multiplayer_object_properties_build);
H3_GAME_FUNCTION(82351E38, player_is_in_area);
H3_GAME_FUNCTION(82351ED0, area_show);
H3_GAME_FUNCTION(82352080, area_from_object);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace goals = h3::native::game::goals;  // choosing the next goal
    namespace marks = h3::native::game::marks;  // what is where in a mark on the screen
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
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
    constexpr uint32_t kNobodysCover = 0x8203ACA0;  // 1: how much the color covers of an area that belongs to nobody
    constexpr uint32_t kNobodysRed = 0x8203ACA4;  // 0.5, and the same for green and blue
    constexpr uint32_t kNobodysGreen = 0x8203ACA8;  // 0.5
    constexpr uint32_t kNobodysBlue = 0x8203ACAC;  // 0.5
    constexpr uint32_t kVipRules = 0x828C43CC;  // the settings of VIP
}

// Takes over the state of a match of king of the hill that another console has sent.
//   In:  r3 engine: the rules
//        r4 changes: one bit for each part that was sent
//        r6 the state
//   Out: r3 = 1 if all went well
H3_REPLACE_INT(822EA538, king_state_apply, {
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    constexpr uint32_t kUsualParts = 0x3F, kTakeUsualParts = 256;  // parts that all kinds of matches have, and the function that takes them over
    constexpr uint32_t kSecondsLeft = 58820, kTeamsOnHill = 58824;  // in the state of the match
    GuestFrame frame(ctx, base, 32);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    bool isFine = true;
    if ((changes & kUsualParts) != 0)
        isFine = True(CallMethod(ctx, base, engine, kTakeUsualParts, changes & kUsualParts, state));
    // Which teams are on the hill, and how long until it moves
    if ((changes & 0x40) != 0)
        Store16(Match() + kTeamsOnHill, Load16(state + 46));
    if ((changes & 0x80) != 0)
        Store32(Match() + kSecondsLeft, SignedShort(state + 44));
    return isFine ? 1 : 0;
})

// Gives points to everybody who is on the hill, or away from it, for each full second. There can be extra points for being there alone.
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EA620, king_count_points, {
    constexpr uint32_t kStepsOnHill = 58756, kStepsAway = 58788, kTeamCount = 8;  // in the state of the match: for each team
    constexpr uint32_t kOnHill = 784, kAway = 786, kTeam = 312;                   // at the player: steps on the hill, and away from it
    // Of the rules: who gets the points of a team, and how many
    constexpr uint32_t kWho = 426, kPointsOnHill = 440, kPointsAway = 441, kPointsAlone = 442, kWhoIsThereLongest = 3;
    constexpr uint32_t kSecondsOnHill = 29, kSecondsAlone = 30;                   // numbers in the statistics
    GuestFrame frame(ctx, base, 192);
    // A list to go through all players: {the player, the table, the player's number, ..}
    const uint32_t players = frame.Address(16), others = frame.Address(0);
    const auto Begin = [&](uint32_t list) {
        Store32(list + 12, kNone);
        Store32(list + 8, kNone);
        Store32(list + 4, TlsSlot(ctx, kPlayers));
    };
    const auto Next = [&](uint32_t list) { return True(Call(ctx, base, iterator_next_skipping_unowned, list)); };
    const auto IsFullSecond = [&](uint32_t steps) { return Remainder(steps, SignedShort(TlsSlot(ctx, kGameTime) + 4)) == 0; };

    // Who is on the hill? One bit for each player and each team
    const bool hasTeams = True(Call(ctx, base, engine_has_teams));
    uint32_t playersOnHill = 0, teamsOnHill = 0;
    for (Begin(players); Next(players);)
    {
        const uint32_t player = Load32(players), team = Load32(player + kTeam);
        if (Load16(player + kOnHill) == 0)
            continue;
        if (hasTeams && team < kTeamCount)
            teamsOnHill |= ShiftBit(team);
        playersOnHill |= ShiftBit(Load32(players + 8) & 0xFF);
    }
    const uint32_t onHill = hasTeams ? teamsOnHill : playersOnHill;
    const bool isAlone = onHill != 0 && (onHill & (onHill - 1)) == 0;  // exactly one bit
    // Only while the match runs
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning))
        return isRunning;
    const auto PointsFor = [&](bool isOnHill) {
        const uint32_t rules = Load32(kKingRules);
        if (!isOnHill)
            return Signed8(Load8(rules + kPointsAway));
        return Signed8(Load8(rules + kPointsOnHill)) + (isAlone ? Signed8(Load8(rules + kPointsAlone)) : 0);
    };

    if (hasTeams)
    {
        // The time counts for the whole team; when one of its members is on the hill, the team is
        for (uint32_t team = 0; team < kTeamCount; ++team)
        {
            const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals), stepsOnHill = match + kStepsOnHill + team * 4,
                stepsAway = match + kStepsAway + team * 4;
            const bool isOnHill = (ShiftBit(team) & teamsOnHill) != 0;
            const uint32_t counted = isOnHill ? stepsOnHill : stepsAway;
            Store32(isOnHill ? stepsAway : stepsOnHill, 0);
            Store32(counted, Load32(counted) + 1);
            const uint32_t points = PointsFor(isOnHill), stepsAt = isOnHill ? kOnHill : kAway;
            if (!IsFullSecond(Load32(counted)) || points == 0)
                continue;
            const auto OnlyLongest = [&] { return Load16(Load32(kKingRules) + kWho) == kWhoIsThereLongest; };
            for (Begin(players); Next(players);)
            {
                const uint32_t player = Load32(players), number = Load32(players + 8);
                if (Load32(player + kTeam) != team || Load16(player + stepsAt) == 0)
                    continue;
                // Was another one of the team there longer (or as long, and has a higher number)?
                bool isLongest = true;
                if (OnlyLongest())
                    for (Begin(others); isLongest && Next(others);)
                    {
                        const uint32_t other = Load32(others);
                        const int32_t steps = Short(player + stepsAt), otherSteps = Short(other + stepsAt);
                        if (other == player || Load32(other + kTeam) != Load32(player + kTeam) || otherSteps == 0)
                            continue;
                        isLongest = otherSteps < steps || (otherSteps == steps && int16_t(number) >= int16_t(Load32(others + 8)));
                    }
                if (!isLongest)
                    continue;
                Call(ctx, base, player_add_points, number, points);
                if (OnlyLongest())
                {
                    // One is enough. The time begins again, so that the next point is for somebody else
                    Store16(player + stepsAt, 1);
                    break;
                }
            }
        }
    }
    else
    {
        for (Begin(players); Next(players);)
        {
            const uint32_t player = Load32(players);
            const bool isOnHill = Load16(player + kOnHill) != 0;
            const uint32_t steps = SignedShort(player + (isOnHill ? kOnHill : kAway)), points = Signed16(PointsFor(isOnHill));
            if (steps == 0 || !IsFullSecond(steps) || points == 0)
                continue;
            const uint32_t number = Load32(players + 8);
            Call(ctx, base, statistics_note_player_place, number, 4u, kNone);
            Call(ctx, base, player_add_points, number, points);
        }
    }

    // The statistics count the full seconds of each player
    for (Begin(players); Next(players);)
    {
        const uint32_t steps = SignedShort(Load32(players) + kOnHill);
        if (!IsFullSecond(steps) || steps == 0)
            continue;
        const uint32_t number = Load32(players + 8);
        const auto Count = [&](uint32_t what) {
            const uint32_t team = True(Call(ctx, base, engine_has_teams)) ? Load32(TlsElement(ctx, kPlayers, number, 880) + kTeam) : kNone;
            Call(ctx, base, statistics_add, number & 0xFFFF, team, what, 1u);
        };
        Count(kSecondsOnHill);
        if (isAlone)
            Count(kSecondsAlone);
    }
    return 0;
})

// Finds out to which teams some players belong.
//   In:  r3 players: one bit for each player
//   Out: r3 = one bit for each team
H3_REPLACE_INT(822EAB60, players_get_teams, {
    constexpr uint32_t kMostPlayers = 16, kMostTeams = 16, kTeam = 312;
    const uint32_t players = ctx.r3.u32;
    uint32_t teams = 0;
    // The table of players {.., +36 the size of an entry, .., +56 how many, .., +68 the entries}
    const uint32_t table = TlsSlot(ctx, kPlayers);
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        if ((players >> i & 1) == 0 || int32_t(i) >= int32_t(Load32(table + 56)))
            continue;
        const uint32_t player = Load32(table + 68) + Load32(table + 36) * i;
        // An entry that begins with 0 is empty
        if (Load16(player) == 0)
            continue;
        if (const uint32_t team = Load32(player + kTeam); team < kMostTeams)
            teams |= 1u << team;
    }
    return teams;
})

// Looks for the hills of the map. If one of them is switched on, it is switched off.
//   In:  r3 hills: the list of hills, 100 bytes each: +1000 how many
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EAE88, hills_prepare, {
    const uint32_t hills = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // What to look for: places of no single team (8), of the kinds 1088 (0x440), made of objects of the kind 2048 (0x800)
    Store32(hills + 1004, 8);
    Store32(hills + 1008, 1088);
    Store32(hills + 1012, 2048);
    const uint32_t found = Call(ctx, base, areas_find_hills, hills);
    // Only the console that leads the match switches hills
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return found;
    const uint32_t hill = Call(ctx, base, hills_find_active, hills);
    if (hill == 0)
        return 0;
    return Call(ctx, base, game_area_switch, hill, 0u);
})

// Chooses the next hill, one after the other or by chance, and switches it on. The old one is switched off.
//   In:  r3 list: the hills, 100 bytes each {.., +96 the object that marks it, .., +1000 how many}
//        r4 inOrder: 1 for one after the other, 0 for a hill by chance
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EAF10, hills_choose_next, {
    const uint32_t list = ctx.r3.u32, inOrder = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr goals::Kind kHills = {100, 1000, hills_find_active, game_area_switch};
    return goals::ChooseNext(ctx, base, kHills, list, inOrder);
})

// Finds the hill that is switched on.
//   In:  r3 hills: the list of hills, 100 bytes each: +1000 how many
//   Out: r3 = the hill, or 0
H3_REPLACE_INT(822EB060, hills_find_active, {
    const uint32_t hills = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // 100 bytes for each hill, one behind the other. Take the first one that is on
    const uint32_t end = Load32(hills + 1000) * 100 + hills;
    for (uint32_t hill = hills; hill != end; hill += 100)
        if (True(Call(ctx, base, game_area_is_on, hill)))
            return hill;
    return 0;
})

// Counts how many bits of a number are 1. It adds neighbours: first single bits, then pairs, then groups of four and eight.
//   In:  r3 the number; only the lower 16 bits count
//   Out: r3 = how many
H3_REPLACE_INT(822EB0E0, bits_count_16, {
    const uint32_t number = ctx.r3.u32;
    uint32_t count = number & 0xFFFF;
    count = ((count >> 1) & 0x5555) + (count & 0x5555);
    count = ((count >> 2) & 0x3333) + (count & 0x3333);
    count = ((count >> 4) & 0x0F0F) + (count & 0x0F0F);
    // At last the two halves of the 16 bits
    return (count >> 8) + (count & 0xFF);
})

// Empties the ten places in the list of hills: no object, and no color.
//   In:  r3 hills: the list, 100 bytes each
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EB160, hills_clear, {
    constexpr uint32_t kHills = 10, kHillSize = 100;
    const uint32_t hills = ctx.r3.u32;
    for (uint32_t i = 0; i < kHills; ++i)
    {
        // A hill {80 bytes about its shape, +80 its color (how much it covers, red, green, blue), +96 the object that marks it}
        const uint32_t hill = hills + i * kHillSize;
        Store32(hill + 80, Load32(kNobodysCover));
        Store32(hill + 84, Load32(kNobodysRed));
        Store32(hill + 88, Load32(kNobodysGreen));
        Store32(hill + 92, Load32(kNobodysBlue));
        Store32(hill + 96, kNone);
    }
    return hills;
})

// Tells which team has the VIP, if only one team has one.
//   Out: r3 = the team, or kNone
H3_REPLACE_INT(822EB578, vip_get_team, {
    return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57772);
})

// Prepares a match of VIP: asks for the settings, and forgets all VIPs and goals.
//   Out: r3 = always 1
H3_REPLACE_INT(822EB598, vip_initialize, {
    GuestFrame frame(ctx, base, 64);
    const uint32_t vips = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    // No goals, and none of the eight teams has a VIP
    if (vips != 0)
    {
        Call(ctx, base, vip_clear_goals, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE430);
        // +59664 how many goals; behind it what to look for
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59664, 0);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59672, 0);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59676, 0);
        FillWords(vips, kNone, 8);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57772, kNone);
    }
    // Kind 2: a level with a match. Function 8 of its settings gives those of one kind of game, 6 for VIP
    const uint32_t match = RulesOfMatch(ctx);
    CallMethod(ctx, base, match + 4, 32, 6u, kVipRules);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57772, kNone);
    FillWords(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C, kNone, 8);
    return 1;
})

// Prepares a round of VIP: looks for the goals, decides which team has a VIP if there is only one, and chooses the VIPs.
//   Out: r3 = always 1
H3_REPLACE_INT(822EB680, vip_begin_round, {
    constexpr uint32_t kOneTeamHasVip = 1 << 0, kHasGoals = 1 << 1;   // bits of the rules
    constexpr uint32_t kTeams = 8, kTeamWithVip = 57772;   // a place in the state of the match
    constexpr uint32_t kVipHasChanged = 0x10000000;                   // what the other consoles are told
    GuestFrame frame(ctx, base, 112);
    const auto Match = [&](uint32_t offset) { return TlsSlot(ctx, tls::kGameEngineGlobals) + offset; };
    // On a client all this comes from the host
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };

    // The VIPs have to go somewhere: look for the goals
    if ((Load16(Load32(kVipRules) + 434) & kHasGoals) != 0)
    {
        const uint32_t goals = Match(58416);
        Store32(Match(59668), 8);
        Store32(Match(59672), 1088);
        Store32(Match(59676), 0x8000);
        Call(ctx, base, areas_find_goals_of_vip, goals);
        // All are switched off at first
        if (!IsClient())
            if (const uint32_t goal = Call(ctx, base, vip_find_active_goal, goals); goal != 0)
                Call(ctx, base, vip_switch_goal, goal, 0u);
    }
    if (IsClient())
        return 1;
    Call(ctx, base, vip_move_goal, 0u);
    if ((Load16(Load32(kVipRules) + 434) & kOneTeamHasVip) == 0)
    {
        // Each team has a VIP
        Call(ctx, base, teams_assign_to_roles);
        for (uint32_t team = 0; team < kTeams; ++team)
            Call(ctx, base, vip_choose_by_chance, team);
        return 1;
    }

    // Only one team has a VIP
    for (uint32_t team = 0; team < kTeams; ++team)
        Call(ctx, base, vip_set, team, kNone);
    const bool isFirstRound = Call(ctx, base, game_engine_get_round_index) == 0;
    // All teams that take part
    uint32_t teams[kTeams], count = 0;
    const auto CollectTeams = [&] {
        for (uint32_t team = 0, bits = Load16(Match(12)); team < kTeams; ++team)
            if ((ShiftBit(team) & bits) != 0)
                teams[count++] = team;
    };
    if (isFirstRound)
    {
        // The first round: one of the teams by chance (this is how the game makes all of its random numbers)
        CollectTeams();
        if (count > 0)
        {
            const uint32_t random = Load32(TlsSlot(ctx, tls::kRandomState)) * 0x19660D + 0x3C6EF35F;
            Store32(TlsSlot(ctx, tls::kRandomState), random);
            Store32(Match(kTeamWithVip), teams[(random >> 16) * count >> 16]);
        }
    }
    else
    {
        // Later rounds: the next team, and after the last one the first again
        const uint32_t next = Call(ctx, base, team_get_next_active, Load32(Match(kTeamWithVip)));
        Store32(Match(kTeamWithVip), next);
        if (next == kNone)
        {
            CollectTeams();
            Store32(Match(kTeamWithVip), count > 0 ? teams[0] : kNone);
        }
        // The news {the group of messages, which one, .., +20 the team, ..}: another team has the VIP now
        const uint32_t news = frame.Address(32);
        match_news::Send(ctx, base, news, { .kind = match_news::kVip, .which = match_news::vip::kNewDefenders, .team = Load32(Match(kTeamWithVip)) });
    }
    Call(ctx, base, teams_assign_to_roles);
    Call(ctx, base, engine_state_note_change, kVipHasChanged);
    Call(ctx, base, vip_choose_by_chance, 0u);
    return 1;
})

// Sends the news that a match of VIP begins, and tells which team has the VIP.
//   In:  r4 player: the player whom it is about
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EB970, vip_event_send, {
    const uint32_t argument = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // Only the console that leads the match sends news
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return argument;
    // "VIP begins"
    const uint32_t sent = match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kVip, .which = match_news::vip::kBegins, .listener = player });
    // Bit 1 of the rules: only one team has a VIP
    if ((uint32_t(Load16(Load32(kVipRules) + 434)) & 1) == 0)
        return sent;
    // Only in the first round
    const uint32_t round = Call(ctx, base, game_engine_get_round_index);
    if (round != 0)
        return round;
    // And which team has the VIP
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kVip, .which = match_news::vip::kNewDefenders, .listener = player,
            .team = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57772) });
})

// A player has got another handle: if the player was a VIP, the new handle is the VIP.
//   In:  r3 engine: the rules
//        r4 oldPlayer: the player so far
//        r5 newPlayer: the player from now on
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EBA60, vip_replace_player, {
    const uint32_t engine = ctx.r3.u32, oldPlayer = ctx.r4.u32, newPlayer = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    uint32_t left = engine;
    // The VIPs of the eight teams, one number for each
    for (uint32_t team = 0, at = 0xE18C; team < 8; ++team, at += 4)
    {
        if (Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + at) == oldPlayer)
        {
            // It also tells the other consoles
            left = Call(ctx, base, vip_set, team, newPlayer);
        }
    }
    return left;
})

// A player leaves the match, or the team. A VIP has to be replaced. If only one is left in the team, that one is the VIP.
//   In:  r4 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EBAF0, vip_player_leave, {
    const uint32_t leftover = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // Only the console that leads the match may do it
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return leftover;
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning))
        return isRunning;
    // The VIPs of the eight teams, one number for each. If the one who goes was one, nobody is it now, or the rules choose somebody else at once
    for (uint32_t i = 0; i < 8; ++i)
        if (Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C + i * 4) == player)
        {
            Call(ctx, base, vip_set, i, kNone);
            Call(ctx, base, vip_check_all);
        }
    const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312), role = Call(ctx, base, team_get_role, team);
    if (role == 8)
        return role;
    // How many players does the team still have?
    const uint32_t players = frame.Address(0);
    Store32(players + 4, TlsSlot(ctx, kPlayers));
    Store32(players + 12, kNone);
    Store32(players + 8, kNone);
    uint32_t count = 0;
    while (True(Call(ctx, base, players_iterator_next_active, players)))
        if (Load32(Load32(players) + 312) == team)
            ++count;
    // Only one is left: this is the VIP now, if each team has one
    if (count != 1 || (Load16(Load32(kVipRules) + 434) & 1) != 0)
        return ctx.r3.u32;
    return Call(ctx, base, vip_set, Call(ctx, base, team_get_role, team), player);
})

// Gives a player the special abilities from the settings: for the VIP, for those near their VIP, and for the team that has one.
//   In:  r3 engine: the rules
//        r4 the player
//        r5 traits: where the abilities go
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EBC38, vip_get_player_traits, {
    constexpr uint32_t kPlayerBytes = 880, kNoRole = 8, kAreaBytes = 80;
    // The rules hold three groups of abilities
    constexpr uint32_t kForTeam = 450, kNearVip = 478, kForVip = 506;
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32, traits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t vipPlaceAt = frame.Address(0);
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return engine;
    // {.., +40 the body, .., +312 the team}
    const auto HasBody = [&ctx](uint32_t who) { return who != kNone && Load32(TlsElement(ctx, kPlayers, who, kPlayerBytes) + 40) != kNone; };
    const auto Give = [&](uint32_t group) { return Call(ctx, base, player_traits_copy, traits, Load32(kVipRules) + group, 0u); };
    if (Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, kPlayerBytes) + 312)) == kNoRole)
        return kNoRole;
    // The VIP gets those of a VIP, also while waiting to come back
    if (True(Call(ctx, base, player_is_vip, player, vipPlaceAt)) && (HasBody(player) || True(Call(ctx, base, player_is_waiting, player))))
        return Give(kForVip);
    // All others: is the own VIP near? {.., +57740 the VIP of each team, .., +57776 the area around each}
    const uint32_t vipPlace = Load32(vipPlaceAt), globals = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (HasBody(Load32(globals + 57740 + vipPlace * 4))
        && True(Call(ctx, base, player_is_in_area, player, globals + 57776 + vipPlace * kAreaBytes)))
        return Give(kNearVip);
    // Only one team has a VIP (bit 0), and it is this one, the first
    if ((Load16(Load32(kVipRules) + 434) & 1) != 0 && vipPlace == 0)
        return Give(kForTeam);
    return ctx.r3.u32;
})

// Does what is needed in a match of VIP when a player was killed: points, statistics and a medal for killing a VIP, points for kills by
// a VIP, and the choice of a new VIP.
//   In:  r4 killer: who did it
//        r6 victim: who was killed
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill
//        r9 seventh: handed on
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EBE10, vip_player_killed, {
    const uint32_t killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32, how = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 160);

    // First what every kind of match does. The rest is for the host only
    const uint32_t usual = Call(ctx, base, match_player_killed, 0u, killer, 0u, victim, isBetrayal, how, seventh);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return usual;

    // The rules of VIP. Points are one signed byte each
    constexpr uint32_t kEndings = 434, kForKill = 436, kForVip = 437, kForKillByVip = 438, kForDeathAsVip = 439;
    constexpr uint32_t kForSuicide = 441, kForBetrayal = 442, kForVipSuicide = 443, kNextVip = 444;
    auto givePoints = [&](uint32_t player, uint32_t pointsAt) { return Call(ctx, base, player_add_points, player,
        Signed8(Load8(pointsAt))); };
    // Adds 1 to a number of the killer's statistics
    auto countForKiller = [&](uint32_t which) {
        const uint32_t team = Load32(TlsElement(ctx, kPlayers, killer, 880) + 312);
        return Call(ctx, base, statistics_add, uint32_t(uint16_t(killer)), team, which, 1u);
    };
    constexpr uint32_t kVipsKilled = 34, kKillsAsVip = 35;  // these numbers

    const bool byHimself = killer == victim || killer == kNone;
    const uint32_t teamAt = frame.Address(0);
    const uint32_t wasVip = Call(ctx, base, player_is_vip, victim, teamAt);
    bool mustEnd = false;
    uint32_t last = wasVip;
    if (True(wasVip))
    {
        // A VIP was killed. Prepare the news: who was killed, and the team's number
        const uint32_t vipTeam = Load32(teamAt);
        const uint32_t news = frame.Address(16);
        match_news::Fill(news, { .kind = match_news::kVip, .which = match_news::vip::kVipDied, .otherPlayer = victim,
                                   .otherTeam = SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + (vipTeam + 8) * 2) });
        const uint32_t rules = Load32(kVipRules);
        mustEnd = ((Load16(rules + kEndings) >> 2) & 1) != 0;

        // The points for it, and a medal. There are more if the killer is a VIP, too
        if (!byHimself && !True(isBetrayal))
        {
            // It was a killer of another team: that is other news
            Store32(news + match_news::kPlayer, killer);
            Store32(news + 4, match_news::vip::kVipKilled);
            givePoints(killer, rules + kForVip);
            countForKiller(kVipsKilled);
            constexpr uint32_t kMedal = 48;
            Store32(frame.Address(0), 0);
            Call(ctx, base, give_medal, kMedal, uint32_t(uint16_t(killer)), killer, victim, frame.Address(0));
            if (True(Call(ctx, base, player_is_living_vip, killer, 0u)))
            {
                givePoints(killer, Load32(kVipRules) + kForKillByVip);
                countForKiller(kKillsAsVip);
            }
        }
        // Who kills the VIP of the own team loses as many points as a VIP who kills oneself
        else if (!byHimself)
            givePoints(killer, rules + kForVipSuicide);

        // Tell everybody, and take points from the VIP
        Call(ctx, base, game_event_send, news);
        last = givePoints(victim, Load32(kVipRules) + kForDeathAsVip);

        // If the round goes on, a new VIP is needed: another player of the team by chance, or first nobody. Then it will be the next one
        // who comes back (1), or the next one who is killed by an enemy (2)
        const uint32_t rulesNow = Load32(kVipRules);
        if (((Load16(rulesNow + kEndings) >> 2) & 1) == 0)
        {
            const uint32_t nextVip = Load8(rulesNow + kNextVip);
            if (nextVip == 0)
                last = Call(ctx, base, vip_choose_by_chance, vipTeam);
            else if (nextVip == 1 || (nextVip == 2 && !byHimself && !True(isBetrayal)))
                last = Call(ctx, base, vip_set, vipTeam, kNone);
        }
    }
    else if (!True(isBetrayal))
    {
        // An ordinary player was killed: more points if a VIP did it
        if (True(Call(ctx, base, player_is_living_vip, killer, 0u)))
        {
            givePoints(killer, Load32(kVipRules) + kForKillByVip);
            last = countForKiller(kKillsAsVip);
        }
        else
            last = givePoints(killer, Load32(kVipRules) + kForKill);
        // The victim's team has no VIP: with kind 2 it is the victim from now on
        const uint32_t team = Load32(teamAt);
        const bool hasNoVip = team == 8 || Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740 + team * 4) == kNone;
        if (hasNoVip && Load8(Load32(kVipRules) + kNextVip) == 2)
        {
            last = Call(ctx, base, engine_round_counts);
            if (True(last))
                last = Call(ctx, base, vip_set, team, victim);
        }
    }

    // Points that are lost by killing oneself, or somebody of the own team who isn't the VIP (that was done above)
    const uint32_t rules = Load32(kVipRules);
    if (byHimself)
    {
        const uint32_t isVip = Call(ctx, base, player_is_vip, victim, teamAt);
        last = givePoints(victim, rules + (True(isVip) ? kForVipSuicide : kForSuicide));
    }
    else if (True(isBetrayal))
    {
        last = Call(ctx, base, player_is_vip, victim, teamAt);
        if (!True(last))
            last = givePoints(killer, rules + kForBetrayal);
    }

    // The rules may say that the round ends with the VIP's death
    if (mustEnd)
        last = Call(ctx, base, round_end, kNone, 0u, 23u);
    return last;
})

// A player comes back. If the settings say so, and the team has no VIP, this player is the new one.
//   In:  r4 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EC1A8, vip_player_spawn, {
    const uint32_t argument = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // +444 who is the next VIP: 0 by chance, 1 who comes back next, 2 who kills next, 3 it doesn't change
    if (Load8(Load32(kVipRules) + 444) != 1)
        return argument;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return argument;
    const uint32_t teamPlace = Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, 880) + 312));
    // 8: the player has no team. Or does it have a VIP already?
    if (!(teamPlace == 8 || Load32(((teamPlace + 0x3863) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals)) == kNone))
        return teamPlace;
    return Call(ctx, base, vip_set, teamPlace, player);
})

// If a player is a living VIP, tells everybody and counts it for the statistics.
//   In:  r4 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EC260, vip_note_new_vip, {
    const uint32_t player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // 0: the team isn't asked for
    const uint32_t isVip = Call(ctx, base, player_is_living_vip, player, 0u);
    if (!True(isVip))
        return isVip;
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning))
        return isRunning;
    if (player == kNone)
        return isRunning;
    // Tell everybody who is the VIP now
    match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kVip, .which = match_news::vip::kNewVip, .player = player });
    // Number 38 of the statistics: how often one was the VIP
    return Call(ctx, base, statistics_add, uint32_t(uint16_t(player)), Load32(TlsElement(ctx, kPlayers, player, 880) + 312), 38u, 1u);
})

// Puts a mark on the screen where the goal of the VIP is.
//   In:  r3 engine: the rules
//        r4 screen: which part of the screen, or kNone
//        r5 ownPlayer: the player whose view it is
//   Out: r3 = what the usual part leaves
H3_REPLACE_INT(822EC328, vip_draw_goal_mark, {
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, ownPlayer = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t mark = frame.Address(0);
    // Without a goal that is switched on there is no mark, and between two rounds there is none either
    const uint32_t goal = Call(ctx, base, vip_find_active_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE430);
    if (goal != 0 && True(Call(ctx, base, engine_round_counts)))
    {
        const uint32_t player = screen != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (screen + 46) * 4) : kNone;
        Store32(mark + marks::kBits, 65);
        Store16(mark + marks::kLetters, 0);
        Store32(mark + marks::kKind, marks::kThingOrPlace);
        Store32(mark + marks::kPicture, marks::kGoal);
        const bool isVip = True(Call(ctx, base, player_is_living_vip, player, 0u));
        Store32(mark + marks::kObject, 0);
        StoreFloat(mark + marks::kHowClear, Real(kOne));
        // Only the VIP has to go there
        Store32(mark + marks::kWhose, isVip ? marks::kOwn : marks::kNobodys);
        Copy(mark + marks::kPlace, goal + 64, 12);  // the middle of the goal
        marks::ShowMark(ctx, base, screen, mark);
    }
    // Then the marks over the players, as in every kind of match
    return Call(ctx, base, match_draw_player_marks, engine, screen, ownPlayer);
})

// Makes the mark over a player's head. A VIP gets a special one.
//   In:  r3 engine: the rules
//        r4 screen: the controller
//        r5 the player
//        r6 lookedAt: the player whom they aim at, or kNone
//        r7 isPlain: (byte) 1 for a mark without a picture
//        r8 the mark: +4 the picture, +8 the kind, +16 bits
//   Out: r3 = 1 if there is a mark
H3_REPLACE_INT(822EC438, vip_get_player_mark, {
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, player = ctx.r5.u32, lookedAt = ctx.r6.u32, isPlain = ctx.r7.u32, mark = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isShown = Call(ctx, base, engine_make_player_mark, engine, screen, player, lookedAt, isPlain, mark);
    if (!True(isShown))
        return isShown;
    const uint32_t isVip = Call(ctx, base, player_is_living_vip, player, 0u);
    if (!True(isVip))
        return isShown;
    const uint32_t picture = Load32(mark + 4);
    // Kind 9. If the usual part has chosen no picture, it is number 1
    Store32(mark + 8, 9);
    if (picture == kNone)
        Store32(mark + 4, 1);
    // Bits 1 and 64 of the mark; what they do is not known here
    Store32(mark + 16, Load32(mark + 16) | 65);
    return isShown;
})

// Fills in what a player sees on the screen: whether the player is the VIP (bit 1), or near the own VIP (bit 2).
//   In:  r4 the player
//        r5 display: what is shown: +420 the bits
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EC4B0, vip_fill_player_display, {
    const uint32_t player = ctx.r4.u32, display = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(0), 8);
    const uint32_t isVip = Call(ctx, base, player_is_living_vip, player, frame.Address(0));
    if (True(isVip))
    {
        Store32(display + 420, Load32(display + 420) | 1);
        return isVip;
    }
    // 8: the player has no team
    const uint32_t teamPlace = Load32(frame.Address(0));
    if (teamPlace == 8)
        return isVip;
    // Does the VIP have a body?
    const uint32_t vip = Load32(((teamPlace + 0x3863) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals));
    if (vip == kNone || Load32(TlsElement(ctx, kPlayers, vip, 880) + 40) == kNone)
        return isVip;
    // Around each VIP is an area (80 bytes for each team), which vip_player_update makes new in each tick
    const uint32_t isNear = Call(ctx, base, player_is_in_area, player, teamPlace * 80 + TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE1B0);
    if (!True(isNear))
        return isNear;
    Store32(display + 420, Load32(display + 420) | 2);
    return isNear;
})

// The regular work of a match of VIP: draws the goals that are not in use, checks the VIPs, and moves the goal after some time.
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EC5B0, vip_update, {
    GuestFrame frame(ctx, base, 96);
    // Show the places of the goals
    // Bit 2 of the rules: there are goals to which the VIP has to go
    if (((uint32_t(Load16(Load32(kVipRules) + 434)) >> 1) & 1) != 0)
    {
        Call(ctx, base, areas_find_goals_of_vip, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE430);
        // 104 bytes for each goal {80 bytes about its shape, +80 color, +96 the object that marks it, +100 (byte) which teams have
        // reached it}
        const uint32_t goals = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE430;
        if (goals != (Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59664) * 104 + goals))
        {
            for (uint32_t goal = goals; goal != (Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59664) * 104 + goals); goal += 104)
            {
                const uint32_t isActive = Call(ctx, base, game_area_is_on, goal);
                if (True(isActive))
                    Call(ctx, base, area_show, goal, goal + 80, Load32(goal + 96));
            }
        }
    }
    // All else is done by the console that leads the match
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    const uint32_t left = Call(ctx, base, vip_check_all);
    const uint32_t rules = Load32(kVipRules);
    if (((uint32_t(Load16(rules + 434)) >> 1) & 1) == 0)
        return left;
    // +445 when the goal moves: 0 never, 1 to 8 after some time, 9 when somebody has reached it, 10 when there is a new VIP
    const uint32_t timeKind = Load8(rules + 445);
    // The times to choose from, in seconds
    Store32(frame.Address(0), 0);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(40), 0);
    Store32(frame.Address(4), 10);
    Store32(frame.Address(8), 15);
    Store32(frame.Address(12), 30);
    Store32(frame.Address(16), 60);
    Store32(frame.Address(20), 120);
    Store32(frame.Address(24), 180);
    Store32(frame.Address(28), 240);
    Store32(frame.Address(32), 300);
    const uint32_t seconds = Load32(std::rotl(timeKind, 2) + frame.Address(0));
    const uint32_t stepsPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const uint32_t steps = seconds * stepsPerSecond;
    if (int32_t(steps) <= 0)
        return left;
    // The time since the round began. A multiple of the chosen time: the goal moves
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const uint32_t roundBegin = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57612);
    const uint32_t sinceBegin = now - roundBegin;
    const uint32_t sinceBeginNow = int32_t(sinceBegin) < 0 ? 0 : sinceBegin;
    if (Remainder(sinceBeginNow, steps) != 0)
        return left;
    return Call(ctx, base, vip_move_goal, 1u);
})

// Looks after a player in a match of VIP: a VIP who reaches the goal gets points, and the time as a VIP or near one is counted.
//   In:  r3 engine: the rules
//        r4 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EC750, vip_player_update, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32;
    constexpr uint32_t kClosestTo = 0xE1B0, kGoals = 0xE430, kGoalBytes = 104, kVips = 0xE18C, kNobodysTeam = 8;
    constexpr uint32_t kAsSoonAsReached = 9, kTimeAsGuard = 36, kTimeAsVip = 37;
    GuestFrame frame(ctx, base, 144);
    const auto Match = [&](uint32_t at) { return TlsSlot(ctx, tls::kGameEngineGlobals) + at; };
    const auto Entry = [&](uint32_t who) { return TlsElement(ctx, kPlayers, who, 880); };
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    // Once per second the statistics are counted up
    const auto CountSecond = [&](uint32_t which, uint32_t left) {
        if (Remainder(Load32(TlsSlot(ctx, kGameTime) + 12), SignedShort(TlsSlot(ctx, kGameTime) + 4)) != 0)
            return left;
        return Call(ctx, base, statistics_add, player & 0xFFFF, Load32(Entry(player) + 312), which, 1u);
    };
    Call(ctx, base, match_update_player, engine, player);
    const uint32_t isVip = Call(ctx, base, player_is_living_vip, player, frame.Address(0)), team = Load32(frame.Address(0));
    if (!True(isVip))
    {
        // All others: count the time near the own VIP
        if (IsClient())
            return isVip;
        const uint32_t isRunning = Call(ctx, base, engine_round_counts);
        if (!True(isRunning) || team == kNobodysTeam)
            return isRunning;
        const uint32_t vip = Load32(Match(kVips + team * 4));
        if (vip == kNone || Load32(Entry(vip) + 40) == kNone)
            return isRunning;
        const uint32_t isNear = Call(ctx, base, player_is_in_area, player, Match(kClosestTo + team * 80));
        return True(isNear) ? CountSecond(kTimeAsGuard, isNear) : isNear;
    }
    // The area around the VIP goes along with the body
    const uint32_t area = Call(ctx, base, vip_get_area, Match(kClosestTo + team * 80), Load32(Entry(player) + 40));
    if (IsClient())
        return area;
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning))
        return isRunning;
    // Bit 1 of the rules: there are goals. Has the VIP reached one that the team hasn't reached yet?
    uint32_t left = isRunning, goal = 0;
    if ((Load16(Load32(kVipRules) + 434) & 2) != 0)
        left = goal = Call(ctx, base, vip_find_active_goal, Match(kGoals));
    const uint32_t teamBit = ShiftBit(team);
    if (goal != 0 && (Load8(goal + 100) & teamBit) == 0)
    {
        left = Call(ctx, base, player_is_in_area, player, goal);
        if (True(left))
        {
            // +440 the points for it
            Call(ctx, base, player_add_points, player, Signed8(Load8(Load32(kVipRules) + 440)));
            Store8(goal + 100, Load8(goal + 100) | teamBit);
            // Tell the other consoles that this goal has changed: bits 15 to 26 are the twelve goals
            Call(ctx, base, engine_state_note_change, ShiftBit(uint32_t(int32_t(goal - Match(kGoals)) / int32_t(kGoalBytes)) + 15));
            // And tell the players who has reached it
            const uint32_t news = frame.Address(16);
            left = match_news::Send(ctx, base, news,
                { .kind = match_news::kVip, .which = match_news::vip::kHasArrived, .player = player, .team = Load32(Entry(player) + 312) });
            // +445 when the goal moves: as soon as somebody has reached it, unless this team has won
            if (Load8(Load32(kVipRules) + 445) == kAsSoonAsReached)
            {
                const uint32_t points = Call(ctx, base, team_get_points, Load32(news + 20));
                left = Call(ctx, base, game_engine_get_points_to_win);
                if (int32_t(points) < int32_t(left))
                    left = Call(ctx, base, vip_move_goal, 1u);
            }
        }
    }
    return CountSecond(kTimeAsVip, left);
})

// Checks that every team that needs a VIP has one.
//   In:  r3 before: only given back if there is nothing to do
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ECAD0, vip_check_all_again, {
    return Call(ctx, base, vip_check_all);
})

// If only one team has a VIP, finds out which one it is in this round: the teams take turns.
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ECAD8, vip_choose_team_for_round, {
    const uint32_t argument = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Bit 1 of the rules: only one team has a VIP
    if ((uint32_t(Load16(Load32(kVipRules) + 434)) & 1) == 0)
        return argument;
    // Which round it is, from 0 on. Go on by one team for each round; after the last team comes the first
    const uint32_t round = SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 57610);
    uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    uint32_t team = kNone;
    for (uint32_t i = 0; int32_t(i) <= int32_t(round); ++i)
    {
        team = Call(ctx, base, team_get_next_active, team);
        if (team == kNone)
            team = Call(ctx, base, team_get_next_active, team);
    }
    Store32(match + 57772, team);
    // Tell the other consoles
    return Call(ctx, base, engine_state_note_change, 0x10000000u);
})

// Fills in the state of a match of VIP as it is before anything was sent over the network.
//   In:  r3 engine: the rules
//        r5 state: the state (76 bytes): +44 the VIPs, +60 who has reached the goals, +72 the team
//        r6 only handed on
//        r7 fifth
//   Out: r3 = what the usual part leaves
H3_REPLACE_INT(822ECB78, vip_state_clear, {
    const uint32_t engine = ctx.r3.u32, state = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32;
    // Nothing is noted yet in any of the 8 places
    for (uint32_t i = 0; i < 8; ++i)
        Store16(state + 44 + i * 2, kNone);
    SetToZero(state + 60, 12);
    // No goal is reached yet, and no team has the VIP
    Store32(state + 72, kNone);
    // The usual part does the first 44 bytes
    return CallMethod(ctx, base, engine, 248, state, state, fourth, fifth, 0u, kNone, 12u);
})

// Compares a match of VIP with the state that was last sent to the other consoles, and copies what has changed.
//   In:  r3 engine: the rules
//        r4 changesAt: one bit for each part: which ones to look at; gets those that have changed
//        r6 state: the state that was sent
//   Out: r3 = always 1
H3_REPLACE_INT(822ECBC8, vip_state_collect, {
    const uint32_t engine = ctx.r3.u32, changesAt = ctx.r4.u32, state = ctx.r6.u32;
    constexpr uint32_t kVipHasChanged = 0x10000000;
    GuestFrame frame(ctx, base, 48);
    const auto Match = [&](uint32_t at) { return TlsSlot(ctx, tls::kGameEngineGlobals) + at; };
    const auto IsWanted = [&](uint32_t bit) { return (Load32(changesAt) & bit) != 0; };
    // Bits 0 to 5: the parts that are the same in every kind of match
    const uint32_t common = Load32(changesAt) & 0x3F;
    Store32(frame.Address(0), 0);
    if (common != 0)
        CallMethod(ctx, base, engine, 252, common, frame.Address(0), state);
    uint32_t changes = Load32(frame.Address(0));
    // Bits 6 to 13: the VIPs of the eight teams. Only the lower half of the handle is sent, the place in the table. (It is compared with its sign,
    // so nobody, 0xFFFF, always counts as a change)
    for (uint32_t team = 0; team < 8; ++team)
    {
        const uint32_t bit = 1u << (6 + team), kept = state + 44 + team * 2;
        if (!IsWanted(bit))
            continue;
        const uint32_t vip = Load32(Match(0xE18C + team * 4)) & 0xFFFF;
        if (SignedShort(kept) == vip)
            continue;
        Store16(kept, vip);
        changes |= bit;
        Store32(frame.Address(0), changes);
    }
    // Bits 15 to 26: which teams have reached each goal
    for (uint32_t goal = 0; int32_t(goal) < int32_t(Load32(Match(59664))); ++goal)
    {
        const uint32_t bit = ShiftBit(15 + goal), kept = state + 60 + goal;
        if (!IsWanted(bit))
            continue;
        const uint32_t reachedBy = Load8(Match(0xE494 + goal * 104));
        if (Load8(kept) == reachedBy)
            continue;
        Store8(kept, reachedBy);
        changes |= bit;
        Store32(frame.Address(0), changes);
    }
    // Which team has the VIP
    if (IsWanted(kVipHasChanged) && Load32(state + 72) != Load32(Match(57772)))
    {
        Store32(state + 72, Load32(Match(57772)));
        changes |= kVipHasChanged;
    }
    Store32(changesAt, changes);
    return 1;
})

// Takes over the state of a match of VIP that another console has sent.
//   In:  r3 engine: the rules
//        r4 changes: one bit for each part that was sent
//        r6 the state
//   Out: r3 = 1 if all went well
H3_REPLACE_INT(822ECD48, vip_state_apply, {
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t isFine = 1;
    if ((changes & 0x3F) != 0)
    {
        const uint32_t isTaken = CallMethod(ctx, base, engine, 256, changes & 0x3F, state, state);
        isFine = (uint32_t(uint8_t(isTaken)) != 0 ? 1u : 0u);
    }
    // The VIPs of the eight teams: only their numbers were sent, so make handles from them
    for (uint32_t team = 0, vipAt = 0xE18C; team < 8; ++team, vipAt += 4)
    {
        if ((ShiftBit(team + 6) & changes) != 0)
        {
            const uint32_t playerNumber = SignedShort(state + 44 + team * 2);
            // The upper half of a handle is the number at the start of the player's entry
            const uint32_t vip = playerNumber != kNone
                ? std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * playerNumber + Load32(TlsSlot(ctx, kPlayers) + 68))),
                16) | playerNumber : kNone;
            Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + vipAt, vip);
        }
    }
    // Which teams have reached each goal
    for (uint32_t goal = 0; goal < 12; ++goal)
    {
        // 58516 = 58416 + 100: which teams have reached the first goal
        if ((ShiftBit(goal + 15) & changes) != 0)
            Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + goal * 104 + 58516, Load8(goal + state + 60));
    }
    if ((changes & 0x10000000) == 0)
        return isFine;
    // Which team has the VIP
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57772, Load32(state + 72));
    return isFine;
})

// Says whether a player is the VIP of the own team.
//   In:  r3 the player
//        r4 teamAt: gets the place of the team, or 0 if that is not wanted
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822ECEA0, player_is_vip, {
    const uint32_t player = ctx.r3.u32, teamAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t teamPlace = Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, 880) + 312));
    if (teamAt != 0)
        Store32(teamAt, teamPlace);
    return teamPlace == 8 || Load32(((teamPlace + 0x3863) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals)) != player ? 0 : 1;
})

// Says whether a player is the VIP of the own team and is alive.
//   In:  r3 the player, or kNone
//        r4 teamAt: gets the place of the team, or 0 if that is not wanted
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822ECF20, player_is_living_vip, {
    const uint32_t player = ctx.r3.u32, teamAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (teamAt != 0)
        Store32(teamAt, 8);
    if (player == kNone)
        return 0;
    const uint32_t isVip = Call(ctx, base, player_is_vip, player, teamAt);
    // +40 the body; it is -1 while the player has none
    if (True(isVip) && (Load32(TlsElement(ctx, kPlayers, player, 880) + 40) + 1) != 0)
        return 1;
    return 0;
})

// Makes one player of a team the VIP, by chance, but not the one who is it now, unless there is nobody else.
//   In:  r3 the place of the team
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822ECFC0, vip_choose_by_chance, {
    constexpr uint32_t kMostPlayers = 16, kNoTeam = 8, kVipOfTeams = 0xE18C, kMarkOfTeam = 312;
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t iterator = frame.Address(0);  // {the player's data, players, handle, index}
    const uint32_t list = frame.Address(16);
    Store32(iterator + 12, kNone);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, TlsSlot(ctx, kPlayers));

    // Make a list of all players of the team except the VIP
    uint32_t vip = kNone, count = 0;
    while (True(Call(ctx, base, players_iterator_next_active, iterator)) && count < kMostPlayers)
    {
        if (Call(ctx, base, team_get_role, Load32(Load32(iterator) + kMarkOfTeam)) != team)
            continue;
        const uint32_t player = Load32(iterator + 8);
        const uint32_t its = Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, 880) + kMarkOfTeam));
        if (its != kNoTeam && Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kVipOfTeams + its * 4) == player)
            vip = player;
        else
            Store32(list + count++ * 4, player);
    }
    // Take one of them by chance. Nobody? Then the VIP again
    if (count != 0)
        vip = Load32(list + NextRandomBelow(TlsSlot(ctx, tls::kRandomState), int32_t(count)) * 4);
    return Call(ctx, base, vip_set, team, vip);
})

// Makes a player the VIP of a team, and notes that the other consoles must be told.
//   In:  r3 team: the place of the team
//        r4 the player, or kNone for nobody
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ED118, vip_set, {
    const uint32_t team = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Bit 1 of the rules: only one team has a VIP (+57772); no other team gets one
    const uint32_t rules = Load32(kVipRules);
    const uint32_t isOtherTeam = (uint32_t(Load16(rules + 434)) & 1) != 0
        && Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57772) != SignedShort(((team + 8) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals)) ? 1u : 0u;
    const uint32_t index = team + 0x3863;
    const uint32_t offset = index << 2;
    if (player == Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + offset))
        return team;
    if (True(isOtherTeam))
        return team;
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    // +445 when the goal moves: 10 when there is a new VIP
    if (True(isRunning) && player != kNone && Load8(rules + 445) == 10)
        Call(ctx, base, vip_move_goal, 1u);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + offset, player);
    // Bits 6 to 13 are the VIPs of the eight teams
    return Call(ctx, base, engine_state_note_change, ShiftBit(team + 6));
})

// Chooses another goal for the VIPs, if the settings have goals.
//   In:  r3 isAnnounced: 1 to tell everybody
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ED1F8, vip_move_goal, {
    const uint32_t isAnnounced = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t rules = Load32(kVipRules);
    // Bit 2 of the rules: there are goals. +446: one after the other, else by chance
    if (((uint32_t(Load16(rules + 434)) >> 1) & 1) == 0)
        return isAnnounced;
    const uint32_t left = Call(ctx, base, vip_choose_next_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE430,
        (uint32_t(Load8(rules + 446)) != 0 ? 1u : 0u));
    if (!True(isAnnounced))
        return left;
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    // Nobody hears of it before the match runs
    if (!True(isRunning))
        return isRunning;
    return match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kVip, .which = match_news::vip::kGoalHasMoved });
})

// Checks for each of the eight teams that its VIP is still there and still in the team. If not, a new one is chosen.
//   In:  r3 before: only given back if there is nothing to do
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ED2C0, vip_check_all, {
    constexpr uint32_t kTeams = 8, kPlayerSize = 880, kIsLeaving = 1 << 1;
    constexpr uint32_t kOnlyFirstTeam = 1 << 0;                 // a bit of the rules: only the first team has a VIP
    enum NextVip : uint32_t { kByChance = 0, kAlsoByChance = 3 };  // how the next one is chosen; the others wait for something to happen
    GuestFrame frame(ctx, base, 48);
    const auto Vip = [&](uint32_t team) { return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C + team * 4); };
    // Is this player still there? {.., +36 the size of an entry, .., +56 how many, .., +68 the entries}. An entry begins with a number that
    // is the upper half of the player's handle, too, and changes when somebody else gets the place
    const auto IsThere = [&](uint32_t player) {
        const uint32_t players = TlsSlot(ctx, kPlayers), index = player & 0xFFFF;
        if (int32_t(index) >= int32_t(Load32(players + 56)))
            return false;
        const uint32_t salt = Load16(Load32(players + 68) + Load32(players + 36) * index);
        return salt != 0 && salt == player >> 16 && (Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 4) & kIsLeaving) == 0;
    };
    const auto TeamOf = [&](uint32_t player) {
        const uint32_t data = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player);
        return Call(ctx, base, team_get_role, Load32(data + 312));
    };
    for (uint32_t team = 0; team < kTeams; ++team)
    {
        const auto MayHaveOne = [&] { return team == 0 || (Load16(Load32(kVipRules) + 434) & kOnlyFirstTeam) == 0; };
        const uint32_t vip = Vip(team);
        const bool isGone = vip != kNone && (!IsThere(vip) || TeamOf(vip) != team);
        if (isGone || !MayHaveOne())
            Call(ctx, base, vip_set, team, kNone);
        // A team without a VIP gets one, if the settings say so
        const uint32_t nextVip = Load8(Load32(kVipRules) + 444);
        if (MayHaveOne() && (nextVip == kByChance || nextVip == kAlsoByChance) && Vip(team) == kNone)
            Call(ctx, base, vip_choose_by_chance, team);
    }
    return 0;
})

// Makes the area around a VIP in which the others of the team get special abilities. Its size comes from the settings.
//   In:  r3 area: where the area goes (80 bytes)
//        r4 unit: the VIP's body, or kNone
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ED458, vip_get_area, {
    const uint32_t area = ctx.r3.u32, unit = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    if (unit == kNone)
        return area;
    Store16(frame.Address(16), 0);
    Store8(frame.Address(22), 0);
    Store16(frame.Address(24), 0);
    const uint32_t isRunning = Call(ctx, base, game_engine_is_running);
    uint32_t objectTag = kNone;
    if (True(isRunning))
    {
        // The game's settings for matches hold the usual kinds of objects; one of them serves as the pattern of the area
        const uint32_t globals = Load32(kGameGlobalsTag);
        if (globals != 0)
        {
            const uint32_t multiplayerTag = Load32(globals + 416);
            if (multiplayerTag != kNone)
            {
                const uint32_t definition = TagData(multiplayerTag);
                if (definition != 0)
                    objectTag = Load32(Load32(definition + 16) + 92);
            }
        }
    }
    // Take over what this object is like (+240 of its tag) ..
    Call(ctx, base, multiplayer_object_properties_build, frame.Address(16), 0u, Load32(TagData(objectTag) + 240), 0u);
    const uint32_t rules = Load32(kVipRules);
    // .. but not its size: +448 of the rules says how far around the VIP
    const uint32_t radius = SignedShort(rules + 448);
    const double radiusSingle = ToReal(radius);
    StoreFloat(frame.Address(40), radiusSingle);
    StoreFloat(frame.Address(36), radiusSingle);
    return Call(ctx, base, area_from_object, unit, frame.Address(16), area);
})

// Switches a goal of the VIPs on or off. When it is switched on, no team has reached it yet.
//   In:  r3 the goal
//        r4 isOn: 1 to switch it on
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822ED550, vip_switch_goal, {
    const uint32_t goal = ctx.r3.u32, isOn = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // +100: which teams have reached it
    if (True(isOn))
    {
        Store8(goal + 100, 0);
        const uint32_t offset = goal - TlsSlot(ctx, tls::kGameEngineGlobals);
        const uint32_t inList = offset - 58416;
        // Tell the other consoles: bits 15 to 26 are the twelve goals
        Call(ctx, base, engine_state_note_change, ShiftBit(uint32_t(int32_t(inList) / 104) + 15));
    }
    return Call(ctx, base, game_area_switch, goal, isOn);
})

// Chooses the next goal of the VIPs, one after the other or by chance, and switches it on. The old one is switched off.
//   In:  r3 list: the goals, 104 bytes each {.., +96 the object that marks it, .., +1248 how many}
//        r4 inOrder: 1 for one after the other, 0 for a goal by chance
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ED5E8, vip_choose_next_goal, {
    const uint32_t list = ctx.r3.u32, inOrder = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr goals::Kind kGoalsOfVip = {104, 1248, vip_find_active_goal, vip_switch_goal};
    return goals::ChooseNext(ctx, base, kGoalsOfVip, list, inOrder);
})

// Finds the goal that is switched on.
//   In:  r3 goals: the list of goals, 104 bytes each: +1248 how many
//   Out: r3 = the goal, or 0
H3_REPLACE_INT(822ED738, vip_find_active_goal, {
    const uint32_t goals = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // 104 bytes for each goal, one behind the other. Take the first one that is on
    const uint32_t end = Load32(goals + 1248) * 104 + goals;
    for (uint32_t goal = goals; goal != end; goal += 104)
        if (True(Call(ctx, base, game_area_is_on, goal)))
            return goal;
    return 0;
})

// Empties the twelve places in the list of goals: no object, no color, and reached by nobody.
//   In:  r3 goals: the list, 104 bytes each
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ED7B8, vip_clear_goals, {
    constexpr uint32_t kGoals = 12, kGoalSize = 104;
    const uint32_t goals = ctx.r3.u32;
    for (uint32_t i = 0; i < kGoals; ++i)
    {
        // A goal {80 bytes about its shape, +80 its color (how much it covers, red, green, blue), +96 the object that marks it, +100
        // (byte) which teams have reached it}
        const uint32_t goal = goals + i * kGoalSize;
        Store32(goal + 80, Load32(kNobodysCover));
        Store32(goal + 84, Load32(kNobodysRed));
        Store32(goal + 88, Load32(kNobodysGreen));
        Store32(goal + 92, Load32(kNobodysBlue));
        Store32(goal + 96, kNone);
        Store8(goal + 100, 0);
    }
    return goals;
})

// Prepares a match of juggernaut: asks for the settings, and forgets the juggernaut, the goals and the kills.
//   Out: r3 = always 1
H3_REPLACE_INT(822EDB68, juggernaut_initialize, {
    GuestFrame frame(ctx, base, 32);
    // Kind 2: a level with a match. Function 8 of its settings gives those of one kind of game, 7 for juggernaut
    const uint32_t match = RulesOfMatch(ctx);
    CallMethod(ctx, base, match + 4, 32, 7u, kJuggernautRules);
    const uint32_t state = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    if (state == 0)
        return 1;
    // +57740 who is the juggernaut, +57748 how long this one still waits for the abilities
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57744, 0);
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 57746, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740, kNone);
    // 12 goals of 100 bytes, and at +58952 how many there are
    Call(ctx, base, juggernaut_clear_goals, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58952, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58960, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58964, 0);
    // How many each of the 16 players has killed as the juggernaut
    SetToZero(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE658, 64);
    return 1;
})

// Prepares a round of juggernaut: looks for the goals, and chooses the first juggernaut by chance, or nobody if the first kill decides.
//   Out: r3 = always 1
H3_REPLACE_INT(822EDC28, juggernaut_begin_round, {
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, juggernaut_prepare_goals, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198, 0u, 0x10000u);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 1;
    // +436 who is the first: 0 by chance, 1 who kills first, 2 who dies first
    if (Load8(Load32(kJuggernautRules) + 436) == 0)
    {
        Call(ctx, base, juggernaut_choose_by_chance);
        // Bit 4 of the rules: there are goals to which the juggernaut has to go
        if ((uint32_t(Load8(Load32(kJuggernautRules) + 438)) & 4) != 0)
            Call(ctx, base, juggernaut_move_goal, 0u);
        return 1;
    }
    // Nobody is it yet; tell the other consoles if somebody was
    if (Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740) != kNone)
    {
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740, kNone);
        Call(ctx, base, engine_state_note_change, 64u);
    }
    if ((uint32_t(Load8(Load32(kJuggernautRules) + 438)) & 4) != 0)
        Call(ctx, base, juggernaut_move_goal, 0u);
    return 1;
})

// Sends the news that a match of juggernaut begins.
//   In:  r4 player: the player whom it is about
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822EDCF0, juggernaut_tell_game_start, {
    const uint32_t argument = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Only the console that leads the match sends news
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return argument;
    // "Juggernaut begins"
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kJuggernaut, .which = match_news::juggernaut::kBegins, .listener = player });
})

// Gives the juggernaut the special abilities from the settings.
//   In:  r4 the player
//        r5 traits: where the abilities go
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EDD78, juggernaut_get_player_traits, {
    const uint32_t argument = ctx.r3.u32, player = ctx.r4.u32, traits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // +57740 who is the juggernaut, +57748 how long this one still waits for the abilities
    if (player == kNone || player != Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740)
        || Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748) != 0)
        return argument;
    // Without a body there are abilities only while the player waits to come back
    if (player == kNone || Load32(TlsElement(ctx, kPlayers, player, 880) + 40) == kNone)
    {
        const uint32_t isWaiting = Call(ctx, base, player_is_waiting, player);
        if (!True(isWaiting))
            return isWaiting;
    }
    return Call(ctx, base, player_traits_copy, traits, Load32(kJuggernautRules) + 448, 0u);
})

// Does what is needed in a match of juggernaut when a player was killed: points, statistics and medals, and the choice of the next
// juggernaut.
//   In:  r3 and r5 only handed on; r4 who did it, or NONE; r6 who was killed; r7 (byte) 1 if both are in the same team;
//        r8 one bit for each special thing about the kill; r9 only handed on
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822EDE48, juggernaut_player_killed, {
    // The rules: +436 who is the first juggernaut, +437 who is the next, +438 bits, and points for: +441 a kill among others, +442 killing the
    // juggernaut, +443 a kill as the juggernaut, +445 killing oneself, +446 a betrayal
    constexpr uint32_t kFirst = 436, kNext = 437;
    enum : uint32_t { kFirstKiller = 1, kFirstVictim = 2 };
    enum : uint32_t { kWhoKillsJuggernaut = 0, kWhomJuggernautKills = 1, kDoesNotChange = 2, kByChance = 3 };
    constexpr uint32_t kAllAgainstJuggernaut = 1;
    constexpr uint32_t kJuggernaut = 57740, kKillsAsJuggernaut = 58968;  // of the match: who it is; for each player the kills as one
    // Medals, and numbers of the statistics
    constexpr uint32_t kFiveKillsAsJuggernaut = 25, kTenKillsAsJuggernaut = 26, kJuggernautWasKilled = 49;
    constexpr uint32_t kCountsJuggernautsKilled = 39, kCountsKillsAsJuggernaut = 40;
    constexpr uint32_t kEndReason = 17;
    const uint32_t killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32;
    const uint32_t how = ctx.r8.u32, seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t zero = frame.Address(0), news = frame.Address(16);
    Call(ctx, base, match_player_killed, 0u, killer, 0u, victim, isBetrayal, how, seventh);
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    if (IsClient())
        return ctx.r3.u32;

    uint32_t rules = Load32(kJuggernautRules);
    const bool isKillOfOther = killer != kNone && killer != victim;
    const auto Is = [&](uint32_t player) { return True(Call(ctx, base, player_is_juggernaut, player)); };
    const auto CanComeBack = [&](uint32_t player) { return !True(Call(ctx, base, player_has_no_lives, player)); };
    const auto GivePoints = [&](uint32_t player, uint32_t points) {
        Call(ctx, base, player_add_points, player, Signed8(Load8(rules + points)));
    };
    const auto Count = [&](uint32_t what) { Call(ctx, base, statistics_add, killer & 0xFFFF, kNone, what, 1u); };
    const auto GiveMedal = [&](uint32_t medal) {
        Store32(zero, 0);
        Call(ctx, base, give_medal, medal, killer & 0xFFFF, killer, victim, zero);
    };
    const auto MakeJuggernaut = [&](uint32_t player) {
        Call(ctx, base, juggernaut_set, player);
        rules = Load32(kJuggernautRules);
    };
    const auto ChooseByChance = [&] {
        Call(ctx, base, juggernaut_choose_by_chance);
        rules = Load32(kJuggernautRules);
    };

    // Neither of them is the juggernaut: ordinary points for a kill, if not all stand together
    if ((Load8(rules + 438) & kAllAgainstJuggernaut) == 0 && !Is(killer) && !Is(victim) && isKillOfOther && !True(isBetrayal))
    {
        GivePoints(killer, 441);
        rules = Load32(kJuggernautRules);
    }

    if (Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kJuggernaut) == kNone)
    {
        // There is no juggernaut yet: the first killer, or the first victim, can become it
        const uint32_t who = Load8(rules + kFirst);
        if (who == kFirstKiller && killer != victim)
            MakeJuggernaut(killer);
        else if (who == kFirstVictim && CanComeBack(victim))
            MakeJuggernaut(victim);
    }
    else if (Is(killer) && killer != victim)
    {
        // The juggernaut has killed somebody
        GivePoints(killer, 443);
        Count(kCountsKillsAsJuggernaut);
        if (killer != kNone)
        {
            const uint32_t killsAt = TlsSlot(ctx, tls::kGameEngineGlobals) + kKillsAsJuggernaut + (killer & 0xFFFF) * 4, kills = Load32(killsAt) + 1;
            Store32(killsAt, kills);
            if (kills == 5)
                GiveMedal(kFiveKillsAsJuggernaut);
            else if (kills == 10)
                GiveMedal(kTenKillsAsJuggernaut);
        }
        rules = Load32(kJuggernautRules);
        if (Load8(rules + kNext) == kWhomJuggernautKills && CanComeBack(victim))
            MakeJuggernaut(victim);
    }
    else if (Is(victim))
    {
        // The juggernaut was killed
        if (isKillOfOther)
        {
            GivePoints(killer, 442);
            Count(kCountsJuggernautsKilled);
            GiveMedal(kJuggernautWasKilled);
            if (!IsClient())
            {
                // The news {which match, what, .., +16 who did it, +20 the team, +24 the victim, +28 the team, ..}
                const auto TeamOf = [&](uint32_t player) { return Load32(TlsElement(ctx, kPlayers, player, 880) + 312); };
                match_news::Send(ctx, base, news,
                    { .kind = match_news::kJuggernaut, .which = match_news::juggernaut::kJuggernautKilled, .player = killer, .team = TeamOf(killer),
                        .otherPlayer = victim, .otherTeam = TeamOf(victim) });
            }
            rules = Load32(kJuggernautRules);
            if (Load8(rules + kNext) == kWhoKillsJuggernaut)
                MakeJuggernaut(killer);
        }
        else if (Load8(rules + kNext) == kWhoKillsJuggernaut)
            ChooseByChance();  // nobody has killed it (a fall, for example)

        const uint32_t next = Load8(rules + kNext);
        if (next == kByChance)
            ChooseByChance();
        else if (!CanComeBack(victim) && (next == kWhomJuggernautKills || next == kDoesNotChange))
        {
            // The juggernaut can't come back, and nobody else becomes it: the round ends
            Call(ctx, base, round_end, Call(ctx, base, game_engine_get_leader), 0u, kEndReason);
            rules = Load32(kJuggernautRules);
        }
    }

    // At last, fewer points for a betrayal, or for killing oneself
    if (!isKillOfOther)
        GivePoints(victim, 445);
    else if (True(isBetrayal))
        GivePoints(killer, 446);
    return ctx.r3.u32;
})

// Says whether two teams are enemies. If the settings say so, all others stand together against the juggernaut.
//   In:  r4 team: the first team
//        r5 otherTeam: the second team
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822EE200, juggernaut_teams_are_enemies, {
    const uint32_t team = ctx.r4.u32, otherTeam = ctx.r5.u32;
    // Bit 1 of the rules: all stand together against the juggernaut. Without it only the own team are friends
    if ((uint32_t(Load8(Load32(kJuggernautRules) + 438)) & 1) == 0)
    {
        const uint32_t difference = otherTeam - team;
        return (difference != 0 ? 1u : 0u);
    }
    const uint32_t juggernaut = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740);
    if (juggernaut == kNone)
    {
        const uint32_t difference = otherTeam - team;
        return (difference != 0 ? 1u : 0u);
    }
    // The juggernaut doesn't wait for the abilities any more
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748)) > 0)
        return 0;
    const uint32_t juggernautTeam = Load32(TlsElement(ctx, kPlayers, juggernaut, 880) + 312);
    if (juggernautTeam == team)
    {
        const uint32_t difference = otherTeam - team;
        return (difference != 0 ? 1u : 0u);
    }
    if (juggernautTeam == otherTeam)
    {
        const uint32_t difference = otherTeam - team;
        return (difference != 0 ? 1u : 0u);
    }
    return 0;
})
