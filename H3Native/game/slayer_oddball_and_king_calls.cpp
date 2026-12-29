// Functions for three kinds of multiplayer matches: slayer (points for kills), oddball (hold the skull) and king of the hill.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_matches.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(82207890, player_get_place);
H3_GAME_FUNCTION(822078F8, team_get_place);
H3_GAME_FUNCTION(82207960, teams_are_all_first);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208C38, player_add_points);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(8220A3E8, game_engine_delete_goals);
H3_GAME_FUNCTION(8220C140, multiplayer_text_get);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82245250, statistics_note_player_place);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(8226A598, king_hill_time);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(822A38A8, flag_places_find_active);
H3_GAME_FUNCTION(822E0F78, match_team_change_points);
H3_GAME_FUNCTION(822E1300, engine_make_player_mark);
H3_GAME_FUNCTION(822E1798, match_update_player);
H3_GAME_FUNCTION(822E1C00, match_player_may_pick_up);
H3_GAME_FUNCTION(822E1C60, match_player_killed);
H3_GAME_FUNCTION(822E7150, match_areas_contain_player);
H3_GAME_FUNCTION(822E7208, areas_find_goals_of_flags);
H3_GAME_FUNCTION(822E8EF0, oddball_clear_skulls);
H3_GAME_FUNCTION(822EAB60, players_get_teams);
H3_GAME_FUNCTION(822EAE88, hills_prepare);
H3_GAME_FUNCTION(822EAF10, hills_choose_next);
H3_GAME_FUNCTION(822EB060, hills_find_active);
H3_GAME_FUNCTION(822EB160, hills_clear);
H3_GAME_FUNCTION(822FE928, game_area_switch);
H3_GAME_FUNCTION(82351E38, player_is_in_area);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::vars;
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
    constexpr uint32_t kAlmostNothing2 = 0x8202490C;  // 0.0001
    constexpr uint32_t kZeroY = 0x8203AA94;  // 0 (the second number of a position)
    constexpr uint32_t kZeroZ = 0x8203AA98;  // 0 (the third number of a position)
    constexpr uint32_t kSlayerRules = 0x828C43C0;  // the settings of slayer: points for each kind of kill
}

// Says whether a player's body is close to a point.
//   In:  r3 the player
//        r4 point: the point (three numbers)
//        f1 distanceSquared: how close, multiplied with itself
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822E6E48, player_is_near_point, {
    const double distanceSquared = ctx.f1.f64;
    const uint32_t player = ctx.r3.u32, point = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // 880 bytes for each player; +40 is the body
    const uint32_t body = Load32(TlsElement(ctx, kPlayers, player, 880) + 40);
    if (body == kNone)
        return 0;
    Call(ctx, base, object_get_origin, body, frame.Address(0));
    const double x = Real(frame.Address(0));
    const double pointX = Real(point);
    const double z = Real(frame.Address(8));
    const double pointZ = Real(point + 8);
    const double y = Real(frame.Address(4));
    const double pointY = Real(point + 4);
    // Compare the squares of the distances, which saves a square root
    const double dy = Single(pointY - y);
    const double dx = Single(pointX - x);
    const double dz = Single(pointZ - z);
    if (Single(dy * dy + Single(dx * dx + Single(dz * dz))) < distanceSquared)
        return 1;
    return 0;
})

// Says whether a player stands in one of the areas that belong to the flag of another team.
//   In:  r3 the player
//        r4 areaAt: gets the address of the area, or 0 if that is not wanted
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822E7020, player_is_in_enemy_flag_area, {
    const uint32_t player = ctx.r3.u32, areaAt = ctx.r4.u32;
    constexpr uint32_t kPlayerBytes = 880, kPlaces = 9, kNobodysPlace = 8, kFlagAreas = 57740, kPlaceBytes = 316;
    GuestFrame frame(ctx, base, 80);
    // Each team has a place in the list of areas, and the last one belongs to nobody
    const uint32_t ownPlace = Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, kPlayerBytes) + 312));
    for (uint32_t i = 0; i < kPlaces; ++i)
        if (i != ownPlace && i != kNobodysPlace
            && True(Call(ctx, base, match_areas_contain_player, TlsSlot(ctx, tls::kGameEngineGlobals) + kFlagAreas + i * kPlaceBytes, player,
                areaAt)))
            return 1;
    return 0;
})

// Prepares a list of areas that matter in a match: notes the team and the kind, and looks for the areas in the level.
//   In:  r3 areas: the list: up to three areas of 100 bytes, +304 the team, +308 bits, +312 the kind
//        r5 kind: which kind of area
//        r6 the team
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E70D0, match_areas_prepare, {
    const uint32_t areas = ctx.r3.u32, kind = ctx.r5.u32, team = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Whose areas and of which kind
    Store32(areas + 304, team);
    Store32(areas + 308, 1088);
    Store32(areas + 312, kind);
    const uint32_t found = Call(ctx, base, areas_find_goals_of_flags, areas);
    // A client leaves the level as it is
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return found;
    // Is there an object of the level that is the area? Then mark it as in use
    const uint32_t object = Call(ctx, base, flag_places_find_active, areas);
    if (object == 0)
        return 0;
    return Call(ctx, base, game_area_switch, object, 0u);
})

// Says whether a player stands in one of the areas of a list.
//   In:  r3 areas: the list: +300 how many areas
//        r4 the player
//        r5 areaAt: gets the address of the area, or 0 if that is not wanted
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822E7150, match_areas_contain_player, {
    const uint32_t areas = ctx.r3.u32, player = ctx.r4.u32, areaAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // Between two rounds nobody counts
    if (!True(Call(ctx, base, engine_round_counts)))
        return 0;
    // An object of the level can be the area
    if (const uint32_t object = Call(ctx, base, flag_places_find_active, areas); object != 0)
        return Call(ctx, base, player_is_in_area, player, object);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(areas + 300)); ++i)
    {
        const uint32_t area = areas + i * 100;
        if (!True(Call(ctx, base, player_is_in_area, player, area)))
            continue;
        if (areaAt != 0)
            Store32(areaAt, area);
        return 1;
    }
    return 0;
})

// Prepares a match of slayer: asks for the settings.
//   Out: r3 = always 1
H3_REPLACE_INT(822E7450, slayer_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t match = RulesOfMatch(ctx);
    CallMethod(ctx, base, match + 4, 32, 2u, kSlayerRules);
    return 1;
})

// Forgets the settings of slayer, at the end of a match.
H3_REPLACE_INT(822E74B8, slayer_dispose, {
    Store32(kSlayerRules, 0);
    return ctx.r3.u32;
})

// Sends the news that a match of slayer begins.
//   In:  r4 player: the player whom it is about
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E74C8, slayer_event_send, {
    const uint32_t player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // "Slayer begins"
    return match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kSlayer, .which = match_news::slayer::kBegins, .listener = player });
})

// The player who leads in slayer can get special abilities, which make it harder or easier. With teams, everybody in the best team gets them,
// too.
//   In:  r4 the player
//        r5 traits: where the abilities go
//   Out: r3 = a leftover
H3_REPLACE_INT(822E7520, slayer_get_leader_traits, {
    constexpr uint32_t kMultiplayer = 2, kLeaderTraits = 448, kTeam = 312;
    const uint32_t player = ctx.r4.u32, traits = ctx.r5.u32, engine = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer)
        return engine;
    // 0 is the first place. With teams, the whole team at the first place counts as well
    bool isLeader = Call(ctx, base, player_get_place, player) == 0;
    uint32_t answer = Call(ctx, base, engine_has_teams);
    if (True(answer))
    {
        Call(ctx, base, teams_are_all_first);
        answer = Call(ctx, base, team_get_place, Load32(TlsElement(ctx, kPlayers, player, 880) + kTeam));
        isLeader = isLeader || answer == 0;
    }
    // Give the leader the abilities that the rules have for that
    return isLeader ? Call(ctx, base, player_traits_copy, traits, Load32(kSlayerRules) + kLeaderTraits, 0u) : answer;
})

// Counts the points for a kill in a match of slayer. The settings have their own number of points for many kinds of kills.
//   In:  r3 engine: the rules
//        r4 killer: who did it
//        r6 victim: who was killed
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill
//        r9 series: how many enemies the killer has killed without dying
//   Out: r3 = a leftover
H3_REPLACE_INT(822E75E8, slayer_player_killed, {
    // The points in the rules of slayer: one byte with a sign each; only that for a kill has two bytes
    constexpr uint32_t kKill = 434, kDeath = 437, kSuicide = 438, kBetrayal = 439, kLeader = 440, kLastOfTeam = 441, kFromBehind = 442;
    constexpr uint32_t kHeadshot = 443, kBlow = 444, kStuckGrenade = 445, kRunOver = 446, kSeries = 447;
    // What was special about the kill
    enum How : uint32_t
    {
        kWasBlow = 1, kWasFromBehind = 2, kWasRunOver = 4, kWasStuckGrenade = 8, kWasHeadshot = 0x10, kWasLeader = 0x20, kWasLastOfTeam = 0xC0
    };
    constexpr uint32_t kHasLeft = 2;  // a mark of a player
    const uint32_t engine = ctx.r3.u32, killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32;
    const uint32_t how = ctx.r8.u32, series = ctx.r9.u32;
    GuestFrame frame(ctx, base, 112);
    // First what is done in every kind of match. Only the host gives points
    const uint32_t usual = Call(ctx, base, match_player_killed, engine, killer, 0u, victim, isBetrayal, how, series);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return usual;
    const uint32_t rules = Load32(kSlayerRules);
    const auto PointsFor = [&](uint32_t what) { return Signed8(Load8(rules + what)); };
    const bool isSuicide = victim != kNone && killer == victim;

    // Nothing if nobody did it, or if the victim isn't in the match any more
    uint32_t points = 0, victimPoints = 0;
    if (killer != kNone && (Load32(TlsElement(ctx, kPlayers, victim, 880) + 4) & kHasLeft) == 0)
    {
        points = isSuicide ? PointsFor(kSuicide) : True(isBetrayal) ? PointsFor(kBetrayal) : SignedShort(rules + kKill);
        victimPoints = isSuicide ? 0 : PointsFor(kDeath);
    }
    // More points for special kinds of kills
    if (!True(isBetrayal) && !isSuicide)
    {
        const auto AddIf = [&](bool was, uint32_t what) { points += was ? PointsFor(what) : 0; };
        AddIf((how & (kWasBlow | kWasFromBehind)) == kWasBlow, kBlow);
        AddIf((how & kWasFromBehind) != 0, kFromBehind);
        AddIf((how & kWasRunOver) != 0, kRunOver);
        AddIf((how & kWasStuckGrenade) != 0, kStuckGrenade);
        AddIf((how & kWasHeadshot) != 0, kHeadshot);
        AddIf((how & kWasLeader) != 0, kLeader);
        AddIf((how & kWasLastOfTeam) != 0, kLastOfTeam);
        // For every fifth enemy without dying
        AddIf(int32_t(series) >= 5 && int32_t(series) % 5 == 0, kSeries);
    }
    // Give both their points
    uint32_t answer = PointsFor(kHeadshot);
    if (points != 0)
        answer = Call(ctx, base, player_add_points, killer, points);
    if (victimPoints != 0)
        answer = Call(ctx, base, player_add_points, victim, victimPoints);
    return answer;
})

// Gives points to a player who has helped to kill somebody.
//   In:  r4 the player
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E7818, slayer_player_helped, {
    const uint32_t player = ctx.r4.u32;
    // Only the host gives points
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return player;
    if (player == kNone)
        return player;
    // The rules say how many points helping is worth
    const uint32_t points = Load8(Load32(kSlayerRules) + 436);
    if (Signed8(points) == 0)
        return player;
    return Call(ctx, base, player_add_points, player, Signed8(points));
})

// Does nothing.
H3_REPLACE_INT(822E786C, unused_function_822e786c, {
    return ctx.r3.u32;
})

// Fills in the state of a match of slayer as it is before anything was sent over the network.
//   In:  r3 engine: the rules
//        r5 state: the state (44 bytes)
//   Out: r3 = what the usual part leaves
H3_REPLACE_INT(822E7870, slayer_state_clear, {
    const uint32_t engine = ctx.r3.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, state, 0u, 44u);
    return CallMethod(ctx, base, engine, 248, state);
})

// Compares a match of slayer with the state that was last sent to the other consoles. There is nothing more in it than in every match.
//   In:  r3 engine: the rules
//        r4 changesAt: one bit for each part: which ones to look at; gets those that have changed
//   Out: r3 = a leftover
H3_REPLACE_INT(822E78D0, slayer_state_collect, {
    const uint32_t engine = ctx.r3.u32, changesAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t wanted = Load32(changesAt);
    Store32(frame.Address(0), 0);
    uint32_t left = engine;
    uint32_t changes = 0;
    if ((wanted & 0x3F) != 0)
    {
        // The first six parts are the same in every kind of match; the engine's own table has the function for them
        left = CallMethod(ctx, base, engine, 252, wanted & 0x3F, frame.Address(0));
        changes = Load32(frame.Address(0));
    }
    // Tell which ones have changed
    Store32(changesAt, changes);
    return left;
})

// Takes over the state of a match of slayer that another console has sent.
//   In:  r3 engine: the rules
//        r4 changes: one bit for each part that was sent
//        r6 the state
//   Out: r3 = 1 if all went well
H3_REPLACE_INT(822E7930, slayer_state_apply, {
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if ((changes & 0x3F) != 0)
    {
        // The first six parts are the same in every kind of match
        const uint32_t usual = CallMethod(ctx, base, engine, 256, changes & 0x3F, state);
        return (uint32_t(uint8_t(usual)) != 0 ? 1u : 0u);
    }
    return 1;
})

// Prepares a match of oddball: asks for the settings, and puts the skulls at their places.
//   Out: r3 = always 1
H3_REPLACE_INT(822E7998, oddball_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t match = RulesOfMatch(ctx);
    CallMethod(ctx, base, match + 4, 32, 3u, kOddballRules);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C, 0u, 144u);
    Call(ctx, base, oddball_clear_skulls);
    return 1;
})

// Forgets the settings of oddball, at the end of a match.
H3_REPLACE_INT(822E7A28, oddball_dispose, {
    Store32(kOddballRules, 0);
    return ctx.r3.u32;
})

// Clears everything about the skulls when a round begins.
//   In:  r4 moment: which moment of the match; only number 1 matters
//   Out: r3 = a leftover
H3_REPLACE_INT(822E7A38, oddball_begin_round, {
    const uint32_t argument1 = ctx.r3.u32, moment = ctx.r4.u32;
    if (moment != 1)
        return argument1;
    return Call(ctx, base, oddball_clear_skulls);
})

// Does nothing.
H3_REPLACE_INT(822E7A44, unused_function_822e7a44, {
    return ctx.r3.u32;
})

// Sends the news that a match of oddball begins.
//   In:  r4 player: the player whom it is about
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E7A48, oddball_event_send, {
    const uint32_t argument1 = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The news comes from the host, so a client makes none
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return argument1;
    // "Oddball begins"
    return match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kOddball, .which = match_news::oddball::kBegins, .listener = player });
})

// Says whether a player may pick up a weapon. The skull may always be picked up.
//   In:  r4 the player
//        r5 the weapon
//   Out: r3 = 1 if it is allowed
H3_REPLACE_INT(822E7B40, oddball_player_may_pick_up, {
    const uint32_t player = ctx.r4.u32, weapon = ctx.r5.u32;
    if (Load16(Data(ctx, weapon) + 390) == 0xFFFF)
        return Call(ctx, base, match_player_may_pick_up, 0u, player);
    return 1;
})

// Gives a number about a skull for its looks: how much of its time on the ground has passed, or 1 while somebody carries it.
//   In:  r4 object: the skull
//        r5 name: which number is wanted; only the name 954 is known here
//   Out: f1 = the number, 0 to 1
// (name unconfirmed)
H3_REPLACE_DOUBLE(822E7B78, oddball_get_object_number, {
    const uint32_t object = ctx.r4.u32, name = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double zero = Real(kZero);
    // Only if the rules say that a skull gets away after a time
    if (((Load32(Load32(kOddballRules) + 432) >> 1) & 1) == 0)
        return zero;
    if (name != 954)
        return zero;
    // (kind 2 is a weapon, which a skull is for the game)
    if (Load8(ObjectEntry(ctx, object) + 3) != 2)
        return zero;
    // Which of the skulls is it, and since when does it lie on the ground?
    const uint32_t skull = SignedShort(Data(ctx, object) + 390);
    if (skull == kNone)
        return zero;
    const uint32_t droppedAt = Load32(((skull + 0x3882) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals));
    // Somebody carries it: 1
    const uint32_t record = Call(ctx, base, engine_record_find, skull);
    if (Load32(record + 12) != kNone)
        return Real(kOne);
    // It lies on the ground since a certain time
    if (droppedAt == kNone)
        return zero;
    const double half = Real(kHalf);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const double perStep = Real(TlsSlot(ctx, kGameTime) + 8);
    const double one = Real(kOne);
    const uint32_t steps = now - droppedAt;
    const double stepsSingle = ToReal(steps);
    const double seconds = Single(stepsSingle * perStep);
    const double halfSeconds = seconds * half;
    // 1 for two seconds, then down to 0 within two more
    const double overTime = Single(halfSeconds - one);
    const double left = -overTime;
    if (left > zero && !(left < one))
        return one;
    if (left > zero)
        return left;
    return zero;
})

// A player has taken a skull: notes the time, and sends the news to all players.
//   In:  r4 the skull
//        r5 unit: the player's body, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(822E7CB8, oddball_taken, {
    const uint32_t argument1 = ctx.r3.u32, skull = ctx.r4.u32, unit = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Which of the five skulls?
    const uint32_t number = SignedShort(Data(ctx, skull) + 390);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return argument1;
    if (number > 4)
        return argument1;
    // It counts for one second from now on
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + number + 57852, Load16(TlsSlot(ctx, kGameTime) + 4));
    if (unit == kNone)
        return argument1;
    // Who has it? (+380 of a body is the player)
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + 380) == kNone)
        return argument1;
    // Tell everybody who took it
    const uint32_t player = Load32(data + 380), team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kOddball, .which = match_news::oddball::kTaken, .player = player, .team = team });
})

// A player has lost a skull: sends the news to all players.
//   In:  r4 the skull
//        r5 unit: the player's body, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(822E7DE0, oddball_dropped, {
    const uint32_t argument1 = ctx.r3.u32, skull = ctx.r4.u32, unit = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    // Which of the five skulls?
    const uint32_t number = SignedShort(Data(ctx, skull) + 390);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return argument1;
    if (number > 4)
        return argument1;
    uint32_t left = argument1;
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        if (Load32(data + 380) != kNone)
        {
            // Tell everybody who lost it
            const uint32_t player = Load32(data + 380), team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
            left = match_news::Send(ctx, base, frame.Address(0),
                { .kind = match_news::kOddball, .which = match_news::oddball::kDropped, .player = player, .team = team });
        }
    }
    // Nobody gets points from it now
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + number + 57852, kNone);
    return left;
})

// Makes the mark over a player's head. A player with a skull gets a special one that everybody sees.
//   In:  r3 engine: the rules
//        r4 screen: the controller
//        r5 the player
//        r6 lookedAt: the player whom they aim at, or kNone
//        r7 isPlain: (byte) 1 for a mark without a picture
//        r8 the mark: +4 the picture, +8 the kind, +16 bits
//   Out: r3 = 1 if there is a mark
H3_REPLACE_INT(822E8008, oddball_get_player_mark, {
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, player = ctx.r5.u32, lookedAt = ctx.r6.u32, isPlain = ctx.r7.u32, mark = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isShown = Call(ctx, base, engine_make_player_mark, engine, screen, player, lookedAt, isPlain, mark);
    if (!True(isShown))
        return isShown;
    // Does the player carry a skull? (2 is the kind "ball")
    const uint32_t weaponOfType = Call(ctx, base, player_find_weapon_of_type, player, 2u);
    if (weaponOfType == kNone)
        return isShown;
    const uint32_t picture = Load32(mark + 4);
    Store32(mark + 8, 7);
    if (picture == kNone)
        Store32(mark + 4, 1);
    // (bit 1: everybody sees it)
    Store32(mark + 16, Load32(mark + 16) | 1);
    return isShown;
})

// Does what is needed in a match of oddball when a player was killed: points, statistics and a medal for killing the one with the skull,
// or for killing with the skull.
//   In:  r3 only handed on
//        r4 killer: who did it
//        r6 victim: who was killed
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill; the first two: hit from near, or from behind
//        r9 seventh: handed on
//   Out: r3 = a leftover
H3_REPLACE_INT(822E8260, oddball_player_killed, {
    const uint32_t killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32, how = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kSkull = 2, kPlayerSize = 880, kKillsWithSkull = 25, kKillsOfCarrier = 26, kMedal = 50, kHitFromNear = 1 | 2;
    // The rules of oddball: how many points for what
    const uint32_t rules = Load32(kOddballRules);
    const uint32_t forKill = Signed8(Load8(rules + 440)), withSkull = Signed8(Load8(rules + 441)), forCarrier = Signed8(Load8(rules + 442));
    // First what is done in every kind of match
    Call(ctx, base, match_player_killed, 0u, killer, 0u, victim, isBetrayal, how, seventh);
    const bool counts = !True(isBetrayal) && killer != kNone && killer != victim;
    const auto Give = [&](uint32_t points) {
        if (points != 0)
            Call(ctx, base, player_add_points, killer, points);
    };
    const auto CountUp = [&](uint32_t statistic) {
        const uint32_t team = True(Call(ctx, base, engine_has_teams)) ? Load32(TlsElement(ctx, kPlayers, killer, kPlayerSize) + 312) : kNone;
        Call(ctx, base, statistics_add, killer & 0xFFFF, team, statistic, 1u);
    };
    if (counts)
        Give(forKill);
    // Did the victim have the skull?
    const uint32_t victimsSkull = Call(ctx, base, player_find_weapon_of_type, victim, kSkull);
    if (!counts)
        return victimsSkull;
    if (victimsSkull != kNone)
    {
        CountUp(kKillsOfCarrier);
        Give(forCarrier);
    }
    // Did the killer hit with the skull?
    if (Call(ctx, base, player_find_weapon_of_type, killer, kSkull) != kNone && (how & kHitFromNear) != 0)
    {
        const uint32_t extra = frame.Address(0);
        CountUp(kKillsWithSkull);
        Store32(extra, 0);
        Call(ctx, base, give_medal, kMedal, killer & 0xFFFF, killer, victim, extra);
        Give(withSkull);
    }
    return ctx.r3.u32;
})

// Makes a list of the skulls, at most 16.
//   In:  r5 the list: {11, the skull} for each
//        r6 countAt: how many there are
//   Out: r3 = a leftover
H3_REPLACE_INT(822E8478, oddball_collect_goals, {
    const uint32_t list = ctx.r5.u32, countAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(countAt, 0);
    uint32_t countPlace = countAt;
    uint32_t entries = list;
    for (uint32_t number = 0; number < 5; ++number)
    {
        // There are five skulls at most
        const uint32_t skull = Call(ctx, base, engine_record_find, Signed16(number));
        if (skull != 0 && Load32(skull) != kNone)
        {
            // 11 is the kind "skull" in this list
            Store32((Load32(countPlace) << 3) + entries, 11);
            Store32((Load32(countPlace) << 3) + entries + 4, Load32(skull));
            Store32(countPlace, Load32(countPlace) + 1);
        }
        if (Load32(countPlace) == 16)
            return skull;
    }
    return ctx.r3.u32;
})

// Fills in the state of a match of oddball as it is before anything was sent over the network. Nobody has any of the five skulls.
//   In:  r3 engine: the rules
//        r5 state: the state (152 bytes)
//   Out: r3 = what the usual part leaves
H3_REPLACE_INT(822E8518, oddball_state_clear, {
    const uint32_t engine = ctx.r3.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 152u);
    const uint32_t usual = CallMethod(ctx, base, engine, 248, state);
    Store16(state + 134, kNone);
    Store16(state + 136, kNone);
    Store16(state + 138, kNone);
    Store16(state + 140, kNone);
    Store16(state + 142, kNone);
    return usual;
})

// Compares a match of oddball with the state that was last sent to the other consoles, and copies what has changed.
//   In:  r3 engine: the rules
//        r4 changesAt: one bit for each part: which ones to look at; gets those that have changed
//        r6 state: the state that was sent
//   Out: r3 = a leftover
H3_REPLACE_INT(822E8590, oddball_state_collect, {
    const uint32_t engine = ctx.r3.u32, changesAt = ctx.r4.u32, state = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSkulls = 5, kPartsOfEveryMatch = 0x3F;
    enum : uint32_t { kObjects = 0x40, kPlaces = 0x80, kTimes = 0x100, kWhoHadThem = 0x200 };  // bits: which part has changed
    // Where the lists of the five skulls are: in the match's data, and in the state that is sent
    constexpr uint32_t kObject = 57740, kPlace = 57760, kTime = 57820, kPlayer = 57832, kIsCarried = 57857;
    constexpr uint32_t kSentObject = 44, kSentPlace = 64, kSentTime = 124, kSentPlayer = 134, kSentIsCarried = 144;
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals), changed = frame.Address(0);
    const uint32_t wanted = Load32(changesAt);
    Store32(changed, 0);
    uint32_t answer = engine;
    // The first six parts are the same in every kind of match
    if ((wanted & kPartsOfEveryMatch) != 0)
        answer = CallMethod(ctx, base, engine, 252, wanted & kPartsOfEveryMatch, changed, state);
    uint32_t bits = Load32(changed);
    const auto Wants = [&](uint32_t part) { return (Load32(changesAt) & part) != 0; };
    const auto NoteChange = [&](uint32_t part) {
        bits |= part;
        Store32(changed, bits);
    };
    // The objects of the five skulls
    for (uint32_t i = 0; i < kSkulls && Wants(kObjects); ++i)
    {
        const uint32_t now = Load32(match + kObject + i * 4), sentAt = state + kSentObject + i * 4;
        if (Load32(sentAt) != now)
        {
            Store32(sentAt, now);
            NoteChange(kObjects);
        }
    }
    // Where they belong. A tiny difference doesn't count
    const double almostNothing = Real(kAlmostNothing2);
    for (uint32_t i = 0; i < kSkulls && Wants(kPlaces); ++i)
    {
        const uint32_t now = match + kPlace + i * 12, sentAt = state + kSentPlace + i * 12;
        const auto IsSame = [&](uint32_t number) { return std::fabs(Single(Real(sentAt + number) - Real(now + number))) < almostNothing; };
        if (!IsSame(0) || !IsSame(4) || !IsSame(8))
        {
            Copy(sentAt, now, 12);
            NoteChange(kPlaces);
        }
    }
    // How long each one has been away
    for (uint32_t i = 0; i < kSkulls && Wants(kTimes); ++i)
    {
        const uint32_t now = Load16(match + kTime + i * 2), sentAt = state + kSentTime + i * 2;
        if (Load16(sentAt) != now)
        {
            Store16(sentAt, now);
            NoteChange(kTimes);
        }
    }
    // Who had each one last, and whether somebody carries it. Of a player's handle only the lower half is sent, the place in the table
    for (uint32_t i = 0; i < kSkulls && Wants(kWhoHadThem); ++i)
    {
        const uint32_t handle = Load32(match + kPlayer + i * 4), player = handle != kNone ? handle & 0xFFFF : kNone;
        if (const uint32_t sentAt = state + kSentPlayer + i * 2; SignedShort(sentAt) != player)
        {
            Store16(sentAt, player);
            NoteChange(kWhoHadThem);
        }
        const uint32_t isCarried = Load8(match + kIsCarried + i);
        if (const uint32_t sentAt = state + kSentIsCarried + i; Load8(sentAt) != isCarried)
        {
            Store8(sentAt, isCarried);
            NoteChange(kWhoHadThem);
        }
    }
    // Tell which ones have changed
    Store32(changesAt, bits);
    return answer;
})

// Takes over the state of a match of oddball that another console has sent.
//   In:  r3 engine: the rules
//        r4 changes: one bit for each part that was sent: 1 to 0x20 those that every kind of match has, 0x40 the skulls, 0x80 their places, 0x100 how
//          long each is away, 0x200 who had them last
//        r6 state: what was sent {.., +44 the skulls, 5 objects, +64 their places, +124 how long, +134 players, +144 (bytes) when it was taken}
//   Out: r3 = 1 if all went well
H3_REPLACE_INT(822E8818, oddball_state_apply, {
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    constexpr uint32_t kSkulls = 5;
    // The same in this console's own state
    constexpr uint32_t kSkullObjects = 0xE18C, kSkullPlaces = 0xE1A0, kSkullsAway = 0xE1DC, kLastPlayers = 0xE1E8, kWhenTaken = 0xE201;
    GuestFrame frame(ctx, base, 48);
    uint32_t isFine = 1;
    if (const uint32_t common = changes & 0x3F; common != 0)
        isFine = True(CallMethod(ctx, base, engine, 256, common, state, state)) ? 1 : 0;
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    if ((changes & 0x40) != 0)
        Copy(match + kSkullObjects, state + 44, kSkulls * 4);
    if ((changes & 0x80) != 0)
        Copy(match + kSkullPlaces, state + 64, kSkulls * 12);
    if ((changes & 0x100) != 0)
        CopyBytes(match + kSkullsAway, state + 124, kSkulls * 2);
    if ((changes & 0x200) == 0)
        return isFine;
    // Only the players' numbers were sent. Make whole handles again: the upper half stands at the beginning of a player's entry, 0 if there is no
    // such
    // player {+36 size of an entry, +56 how many, +68 where they are}
    const uint32_t players = TlsSlot(ctx, kPlayers);
    for (uint32_t i = 0; i < kSkulls; ++i)
    {
        const int32_t player = Short(state + 134 + i * 2);
        uint32_t handle = kNone;
        if (player >= 0 && player < int32_t(Load32(players + 56)))
        {
            if (const uint32_t stamp = Load16(Load32(players + 68) + Load32(players + 36) * uint32_t(player)); stamp != 0)
                handle = stamp << 16 | uint32_t(player);
        }
        Store32(match + kLastPlayers + i * 4, handle);
        Store8(match + kWhenTaken + i, Load8(state + 144 + i));
    }
    return isFine;
})

// Forgets everything about the five skulls: their objects, places, times and players.
//   Out: r3 = a leftover
H3_REPLACE_INT(822E8EF0, oddball_clear_skulls, {
    constexpr uint32_t kSkulls = 5;
    // In the state of the match, for each skull:
    constexpr uint32_t kObject = 57740, kPlace = 57760, kTime = 57820, kPlayer = 57832, kIsAway = 57852, kIsCarried = 57857, kMark = 57864;
    GuestFrame frame(ctx, base, 80);
    const auto Match = [&](uint32_t offset) { return TlsSlot(ctx, tls::kGameEngineGlobals) + offset; };
    // On a client all this comes from the host
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        Call(ctx, base, game_engine_delete_goals);  // throw away the skulls themselves
        for (uint32_t i = 0; i < kSkulls; ++i)
        {
            Store32(Match(kObject) + i * 4, 0);
            Store32(Match(kPlace) + i * 12, Load32(kZeroVector));
            Store32(Match(kPlace) + i * 12 + 4, Load32(kZeroY));
            Store32(Match(kPlace) + i * 12 + 8, Load32(kZeroZ));
            Store16(Match(kTime) + i * 2, 0);
            Store32(Match(kPlayer) + i * 4, kNone);
            Store8(Match(kIsAway) + i, 0);
            Store8(Match(kIsCarried) + i, 0);
        }
    }
    for (uint32_t i = 0; i < kSkulls; ++i)
        Store32(Match(kMark) + i * 4, kNone);
    return 0;
})

// Gives a number about the hill for its looks: 1 if somebody stands on it.
//   In:  r5 name: which number is wanted; only the name 955 is known here
//   Out: f1 = 1 or 0
// (name unconfirmed)
H3_REPLACE_DOUBLE(822E9678, king_get_object_number, {
    const uint32_t name = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    if (name != 955)
        return zero;
    // (+58824 of the match: one bit for each team on the hill)
    if (Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 58824) == 0)
        return zero;
    return Real(kOne);
})

// Prepares a match of king of the hill: asks for the settings, and forgets all earlier hills.
//   Out: r3 = always 1
H3_REPLACE_INT(822E96B8, king_initialize, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t match = RulesOfMatch(ctx);
    CallMethod(ctx, base, match + 4, 32, 4u, kKingRules);
    const uint32_t hills = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    if (hills != 0)
    {
        Call(ctx, base, hills_clear, hills);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58740, 0);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58748, 0);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58752, 0);
    }
    // Begin with everything 0
    Call(ctx, base, memory_fill, hills, 0u, 1152u);
    return 1;
})

// Forgets the settings of king of the hill, at the end of a match.
H3_REPLACE_INT(822E9770, king_dispose, {
    Store32(kKingRules, 0);
    return ctx.r3.u32;
})

// Sends the news that a match of king of the hill begins.
//   In:  r4 player: the player whom it is about
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E9808, king_event_send, {
    const uint32_t argument1 = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The news comes from the host, so a client makes none
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return argument1;
    // "King of the Hill begins"
    return match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kKing, .which = match_news::king::kBegins, .listener = player });
})

// Looks after a player in a match of king of the hill: counts for how long the player has been on the hill (+784), or away from it
// (+786).
//   In:  r3 engine: the rules
//        r4 playerHandle: the player
//   Out: r3 = a leftover
H3_REPLACE_INT(822E9890, king_player_update, {
    constexpr uint32_t kOnHill = 784, kAwayFromHill = 786, kPlayerSize = 880, kHills = 0xE18C, kAreaCount = 58740, kAreaSize = 100;
    constexpr int32_t kMostTicks = 32767;
    const uint32_t engine = ctx.r3.u32, playerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t usual = Call(ctx, base, match_update_player, engine, playerHandle);
    const uint32_t player = TlsElement(ctx, kPlayers, playerHandle, kPlayerSize);
    // A dead player counts nothing
    if (Load32(player + 40) == kNone || Load8(TlsSlot(ctx, kGame) + 63528) != 0 || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
    {
        Store16(player + kOnHill, 0);
        Store16(player + 788, 0);
        Store16(player + kAwayFromHill, 0);
        return usual;
    }

    uint32_t left = Call(ctx, base, engine_round_counts);  // is a round running?
    bool isInside = false;
    if (True(left))
    {
        const auto IsIn = [&](uint32_t area) {
            left = Call(ctx, base, player_is_in_area, playerHandle, area);
            return True(left);
        };
        // An object of the level is the hill, or else it has several areas
        const uint32_t hill = TlsSlot(ctx, tls::kGameEngineGlobals) + kHills;
        if (const uint32_t object = Call(ctx, base, hills_find_active, hill); object != 0)
            isInside = IsIn(object);
        else
        {
            left = object;
            for (uint32_t i = 0; !isInside && int32_t(i) < int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kAreaCount)); ++i)
                isInside = IsIn(hill + i * kAreaSize);
        }
    }
    // One counter goes on, the other begins again
    const uint32_t counter = isInside ? kOnHill : kAwayFromHill, other = isInside ? kAwayFromHill : kOnHill;
    const int32_t ticks = Short(player + counter);
    Store16(player + other, 0);
    if (ticks < kMostTicks)
        Store16(player + counter, uint32_t(ticks + 1));
    return left;
})

// Fills in what a player sees on the screen about the hill: whether the own team is on it, and whether another one is.
//   In:  r4 the player
//        r5 display: what is shown: +112 the own team, +125 another team
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822EA000, king_fill_player_display, {
    const uint32_t player = ctx.r4.u32, display = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // +58824 of the match has one bit for each player or team on the hill
    const uint32_t teams = Call(ctx, base, players_get_teams, uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 58824)));
    const uint32_t ownTeam = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
    const uint32_t ownBit = ShiftBit(ownTeam);
    // Is the own one among them, and are there others?
    Store8(display + 112, ((ownBit & uint32_t(uint16_t(teams))) != 0 ? 1u : 0u));
    Store8(display + 125, ((uint32_t(uint16_t(teams)) & ~ownBit) != 0 ? 1u : 0u));
    return teams;
})

// Gives one of the texts for king of the hill.
//   In:  r4 text: which text
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822EA090, king_get_text, {
    const uint32_t text = ctx.r4.u32;
    return Call(ctx, base, multiplayer_text_get, names::kMpTime, text);
})

// Changes the points of a team in king of the hill.
//   In:  r4 team: which team
//        r5 amount: how many points
//        r6 how: 0 add the points, 1 down to the weakest player, 2 up to the best player; 3 counts as 0
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822EA098, king_team_change_points, {
    enum How : uint32_t { kAdd = 0, kOneMoreWayToAdd = 3 };
    const uint32_t engine = ctx.r3.u32, team = ctx.r4.u32, amount = ctx.r5.u32, how = ctx.r6.u32;
    return Call(ctx, base, match_team_change_points, engine, team, amount, how == kOneMoreWayToAdd ? uint32_t(kAdd) : how);
})

// Does what is needed in a match of king of the hill when a player was killed: statistics and points for killing from the hill or on the
// hill, and a medal for five such kills in a row.
//   In:  r3 only handed on
//        r4 killer: who did it
//        r6 victim: who was killed
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill
//        r9 seventh: handed on
//   Out: r3 = a leftover
H3_REPLACE_INT(822EA0A8, king_player_killed, {
    const uint32_t killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32, how = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kPlayerSize = 880, kKillsFromHill = 27, kKillsOnHill = 28, kPointsForKill = 4, kMedal = 32, kInARow = 5;
    constexpr uint32_t kKillsInRow = 0xE5CC;  // in the values of the match: a number for each player
    // First what is done in every kind of match
    const uint32_t points = Signed8(Load8(Load32(kKingRules) + 443));
    const uint32_t usual = Call(ctx, base, match_player_killed, 0u, killer, 0u, victim, isBetrayal, how, seventh);
    if (killer == kNone)
        return usual;
    // (+784: more than 0 while they stand on the hill)
    const auto IsOnHill = [&](uint32_t player) { return Short(TlsElement(ctx, kPlayers, player, kPlayerSize) + 784) > 0; };
    const auto CountUp = [&](uint32_t statistic) {
        const uint32_t team = True(Call(ctx, base, engine_has_teams)) ? Load32(TlsElement(ctx, kPlayers, killer, kPlayerSize) + 312) : kNone;
        Call(ctx, base, statistics_add, killer & 0xFFFF, team, statistic, 1u);
    };
    const bool isOther = killer != victim, counts = isOther && !True(isBetrayal);
    if (IsOnHill(victim) && counts)
        CountUp(kKillsOnHill);
    if (counts && IsOnHill(killer))
        CountUp(kKillsFromHill);
    // Note where it happened, and give the points
    if (isOther && points != 0)
    {
        Call(ctx, base, statistics_note_player_place, killer, kPointsForKill, kNone);
        Call(ctx, base, player_add_points, killer, points);
    }
    // Count the kills from the hill, one after the other
    const uint32_t inRow = (killer & 0xFFFF) * 4 + kKillsInRow;
    if (!counts || !IsOnHill(killer))
    {
        // The row is broken
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + inRow, 0);
        return ctx.r3.u32;
    }
    CountUp(kKillsFromHill);  // (the original counts them twice)
    const uint32_t countAt = TlsSlot(ctx, tls::kGameEngineGlobals) + inRow;
    Store32(countAt, Load32(countAt) + 1);
    if (Load32(countAt) == kInARow)
    {
        const uint32_t extra = frame.Address(0);
        Store32(extra, 0);
        Call(ctx, base, give_medal, kMedal, killer & 0xFFFF, killer, victim, extra);
    }
    return ctx.r3.u32;
})

// A player on the hill gets the special abilities from the settings.
//   In:  r4 the player
//        r5 traits: where the abilities go
//   Out: r3 = a leftover
H3_REPLACE_INT(822EA2B8, king_get_traits_on_hill, {
    const uint32_t player = ctx.r4.u32, traits = ctx.r5.u32;
    if (Load16(TlsElement(ctx, kPlayers, player, 880) + 784) == 0)
        return traits;
    return Call(ctx, base, player_traits_copy, traits, Load32(kKingRules) + 444, 0u);
})

// Does nothing.
H3_REPLACE_INT(822EA2F8, unused_function_822ea2f8, {
    return ctx.r3.u32;
})

// Sets the number of a player's kills from the hill back to 0, for example after a death.
//   In:  r4 the player
// (name unconfirmed)
H3_REPLACE_INT(822EA300, king_forget_kills, {
    const uint32_t player = ctx.r4.u32;
    Store32(((uint32_t(uint16_t(player)) + 0x3973) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
    return ctx.r3.u32;
})

// Chooses the first hill, unless an object of the level is the hill.
//   Out: r3 = a leftover
H3_REPLACE_INT(822EA328, king_choose_first_hill, {
    GuestFrame frame(ctx, base, 48);
    const uint32_t hills = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    // Is there an object of the level that is the hill?
    const uint32_t object = Call(ctx, base, hills_find_active, hills);
    if (object != 0)
        return object;
    // No list of hills yet: look for them in the level
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58740)) <= 0)
        Call(ctx, base, hills_prepare, hills);
    // The rules say how the next one is chosen (in a row, by chance, ...)
    return Call(ctx, base, hills_choose_next, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C, Signed8(Load8(Load32(kKingRules) + 439)));
})

// Fills in the state of a match of king of the hill as it is before anything was sent over the network.
//   In:  r3 engine: the rules
//        r5 state: the state (48 bytes)
//   Out: r3 = what the usual part leaves
H3_REPLACE_INT(822EA3C0, king_state_clear, {
    const uint32_t engine = ctx.r3.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 48u);
    const uint32_t seconds = Call(ctx, base, king_hill_time);
    Store16(state + 44, Signed16(seconds) * SignedShort(TlsSlot(ctx, kGameTime) + 4));
    return CallMethod(ctx, base, engine, 248, state);
})

// Compares a match of king of the hill with the state that was last sent to the other consoles, and copies what has changed.
//   In:  r3 engine: the rules
//        r4 changesAt: one bit for each part: which ones to look at; gets those that have changed
//        r6 state: the state that was sent {.., +44 (2 bytes) until the hill moves, +46 (2 bytes) one bit for each player on the hill}
//   Out: r3 = a leftover
H3_REPLACE_INT(822EA448, king_state_collect, {
    const uint32_t engine = ctx.r3.u32, changesAt = ctx.r4.u32, state = ctx.r6.u32;
    constexpr uint32_t kInEveryGame = 0x3F, kPlayers = 1 << 6, kTimeLeft = 1 << 7, kCollectCommonParts = 252;
    GuestFrame frame(ctx, base, 32);
    const uint32_t foundAt = frame.Address(0);
    Store32(foundAt, 0);
    uint32_t last = engine;
    // The first six parts are the same in every kind of match
    if (const uint32_t wanted = Load32(changesAt) & kInEveryGame; wanted != 0)
        last = CallMethod(ctx, base, engine, kCollectCommonParts, wanted, foundAt);
    uint32_t changes = Load32(foundAt);
    // Who stands on the hill
    if ((Load32(changesAt) & kPlayers) != 0)
        if (const uint32_t players = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 58824); Load16(state + 46) != players)
        {
            Store16(state + 46, players);
            changes |= kPlayers;
            Store32(foundAt, changes);
        }
    // How long until the hill moves
    if ((Load32(changesAt) & kTimeLeft) != 0)
        if (const uint32_t timeLeft = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58820); SignedShort(state + 44) != timeLeft)
        {
            Store16(state + 44, timeLeft);
            changes |= kTimeLeft;
        }
    Store32(changesAt, changes);
    return last;
})
