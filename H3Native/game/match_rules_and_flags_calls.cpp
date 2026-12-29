// Functions for the rules of multiplayer matches: what is sent to the other consoles, and capture the flag.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/match_statistics_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A06D0, player_control_set_direction);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7860, game_is_network_client);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8458, player_let_come_back_now);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820D8058, unit_set_aiming_and_looking);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(821B9100, game_note_finished);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(82206F00, player_get_kills);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208668, game_engine_get_round_index);
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(82209DC8, game_engine_set_state);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(8220C140, multiplayer_text_get);
H3_GAME_FUNCTION(8220C6A8, object_is_below_level);
H3_GAME_FUNCTION(82244B10, match_statistics_note_teams);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(822450E0, statistics_add_event);
H3_GAME_FUNCTION(82245250, statistics_note_player_place);
H3_GAME_FUNCTION(82247260, statistics_sum_for_weapons);
H3_GAME_FUNCTION(822473E8, player_get_place_for_event);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82265A98, vitality_traits_copy);
H3_GAME_FUNCTION(82265ED8, weapon_traits_copy);
H3_GAME_FUNCTION(82266558, movement_traits_copy);
H3_GAME_FUNCTION(82266698, appearance_traits_copy);
H3_GAME_FUNCTION(82266828, sensor_traits_copy);
H3_GAME_FUNCTION(822669C0, player_traits_set_defaults);
H3_GAME_FUNCTION(822731D8, player_find_hidden_body);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(82278410, players_set_looks_again);
H3_GAME_FUNCTION(8229B748, points_add_to_team);
H3_GAME_FUNCTION(822A1A28, bomb_match_construct_places);
H3_GAME_FUNCTION(822A64C8, player_unlock_achievement);
H3_GAME_FUNCTION(822E1798, match_update_player);
H3_GAME_FUNCTION(822E1C60, match_player_killed);
H3_GAME_FUNCTION(822E2E28, match_respawn_team_on_kill);
H3_GAME_FUNCTION(822E2F50, players_change_respawn_growth);
H3_GAME_FUNCTION(822E3038, match_note_special_kill);
H3_GAME_FUNCTION(822E3E78, flag_find_carrier_candidate);
H3_GAME_FUNCTION(822E5F20, flags_make_all);
H3_GAME_FUNCTION(822E61A8, flag_bring_home);
H3_GAME_FUNCTION(822E62A8, flag_scored);
H3_GAME_FUNCTION(822E6390, flag_side_event_send);
H3_GAME_FUNCTION(822E6AD8, flag_get_by_place_in_list);
H3_GAME_FUNCTION(822E6D50, flag_player_is_near);
H3_GAME_FUNCTION(822E70D0, match_areas_prepare);
H3_GAME_FUNCTION(822E7150, match_areas_contain_player);
H3_GAME_FUNCTION(822E7208, areas_find_goals_of_flags);
H3_GAME_FUNCTION(8231C6F8, object_set_change_color);
H3_GAME_FUNCTION(82367120, object_is_vehicle_with_ai_type);
H3_GAME_FUNCTION(8239D880, multiplayer_color_get);
H3_GAME_FUNCTION(823A07C8, player_get_connection_quality);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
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
    constexpr uint32_t kNumberText = 0x82000C80;  // "%d"
    constexpr uint32_t kTiny = 0x8202490C;  // 0.0001
    constexpr uint32_t kNowhereHeight = 0x82033574;  // 500
    constexpr uint32_t kForward = 0x8203AACC;  // the direction forward, 1, 0, 0: its first part
    constexpr uint32_t kForwardY = 0x8203AAD0;  // its second part
    constexpr uint32_t kForwardZ = 0x8203AAD4;  // its third part
    // the settings of capture the flag: +432 the flag must be at home, +434 one flag or several, +435 who comes back after a point, +436
    // and +438 times, +442 seconds until the flag goes home
    constexpr uint32_t kStuckKills = 0x82A357A6;  // in the players' statistics (1048 bytes each): medals for a kill with a sticking grenade
    constexpr uint32_t kKillsFromBehind = 0x82A357AA;  // the same for a blow from behind
    constexpr uint32_t kKillsByBlow = 0x82A357AC;  // the same for a blow from the front
    constexpr uint32_t kTeamScores = 0x82A39C90;  // the teams' points (102 bytes for each)

    // The state of a player as it is sent to the other consoles, 92 bytes: {+0 a small number, +4 how long they wait to come back, +8 where
    // their head was, +20 what they can do .., +48 may they not come back?, +50 lives, +52 who killed them, +56 .., +58 to +60 switches, +62 the
    // friend at whose side they want to come back, +64 where they look, +76 how good their connection to the others is}. One bit for each part:
    enum PlayerPart : uint32_t { kWaiting = 1, kSmallNumber = 0x40, kIsBlocked = 0x80, kConnections = 0x100, kLives = 0x200, kKiller = 0x400,
                                 kTimesLeft = 0x800, kSwitch10 = 0x1000, kSwitch0 = 0x2000, kSwitch12 = 0x4000, kFriend = 0x8000,
                                 kLooks = 0x10000 };
    // What a player can do is in five groups. {its bit, where it is in the state, and at the player, bytes, the function that copies it}
    struct Traits { uint32_t bit, inState, atPlayer, size; PPCFunc* copy; };
    constexpr Traits kTraits[] = {
        { 2, 20, 720, 5, vitality_traits_copy },      // weapons and damage
        { 4, 28, 728, 8, weapon_traits_copy },      // what they start with
        { 8, 36, 736, 3, movement_traits_copy },      // shields and health
        { 0x10, 40, 740, 4, appearance_traits_copy },   // moving
        { 0x20, 44, 744, 4, sensor_traits_copy },   // the motion sensor
    };
    // Where the state of the match has what belongs to one player: 24 bytes for each {+66228 is the place known?, +66232 where their head was,
    // +66244 and +66246 how long they wait, +66248 a small number}, and 16 bytes for each about their connections
    constexpr uint32_t kPlaceKnown = 66228, kHead = 66232, kWait = 66244, kWaitAtFirst = 66246, kNumber = 66248, kConnectionsAt = 66616;

    // A player by its number. 0: there is no such player
    uint32_t PlayerByNumber(PPCContext& ctx, uint32_t number)
    {
        const uint32_t players = TlsSlot(ctx, kPlayers);  // {.., +36 the size of one, .., +56 how many, .., +68 the first}
        if (int32_t(number) < 0 || int32_t(number) >= int32_t(Load32(players + 56)))
            return 0;
        const uint32_t player = Load32(players + 68) + Load32(players + 36) * number;
        return Load16(player) != 0 ? player : 0;
    }
}

// Does nothing.
H3_REPLACE_INT(822E0F74, unused_function_822e0f74, {
    return ctx.r3.u32;
})

// Changes the points of a team when a rule or a script asks for it. If the match is not running, nothing happens.
//   In:  r3 engine: the rules
//        r4 team: which team
//        r5 amount: how many points
//        r6 how: 0 add the points, 1 bring the team down to its weakest player, 2 up to its best player, 3 nothing
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E0F78, match_team_change_points, {
    const uint32_t engine = ctx.r3.u32, team = ctx.r4.u32, amount = ctx.r5.u32, how = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    enum How : uint32_t { kAdd = 0, kToWeakest = 1, kToBest = 2, kNothing = 3 };
    const bool hasRules = EngineOfMatch(ctx) != 0;
    const uint32_t scores = hasRules ? TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8 : 0;
    // 52 bytes for each player, then from +832 on 24 bytes for each team; the first number is what counts
    const uint32_t before = SignedShort(scores + 832 + team * 24);
    // Notes the new points, and tells the rules
    const auto SetPoints = [&](uint32_t points)
    {
        Call(ctx, base, points_add_to_team, scores, team, 0u, Signed16(points - before), uint32_t(statistics::number::kInRoundScore));
        const uint32_t match = RulesOfMatch(ctx);
        return CallMethod(ctx, base, match + 4, 36, team, before, points);
    };
    if (how == kNothing)
        return engine;
    if (how == kAdd)
        return amount != 0 ? SetPoints(before + amount) : engine;
    // Go through the players of this team {+0 the player, +4 the table, +8 the number, +12 the place in the table}
    const uint32_t player = frame.Address(0);
    Store32(player + 12, kNone);
    Store32(player + 8, kNone);
    Store32(player + 4, TlsSlot(ctx, kPlayers));
    int32_t best = how == kToWeakest ? INT32_MAX : INT32_MIN;
    uint32_t hasPlayer = Call(ctx, base, players_iterator_next_active, player);
    for (; True(hasPlayer); hasPlayer = Call(ctx, base, players_iterator_next_active, player))
    {
        if (Load32(Load32(player) + 312) != team)
            continue;
        const int32_t points = Short(scores + (Load32(player + 8) & 0xFFFF) * 52);
        best = how == kToWeakest ? std::min(best, points) : std::max(best, points);
    }
    // Only if the player's change was the reason
    const uint32_t points = uint32_t(best);
    return points - amount == before && points != before ? SetPoints(points) : hasPlayer;
})

// Writes points as a text, just as a number.
//   In:  r4 the points
//        r5 text: where the text goes (letters of 16 bits)
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E1120, match_points_to_text, {
    const uint32_t points = ctx.r4.u32, text = ctx.r5.u32;
    // "%d" needs only the points. The others are what the original has left in the registers at this moment
    return Call(ctx, base, wide_text_print_256, text, kNumberText, points);
})

// Says whether this kind of match can have so many teams on the present map.
//   In:  r3 engine: the rules
//        r4 teams: how many teams
//   Out: r3 = 1 if it can, or if nothing is known about the map
// (name unconfirmed)
H3_REPLACE_INT(822E1138, match_supports_team_count, {
    const uint32_t engine = ctx.r3.u32, teams = ctx.r4.u32;
    GuestFrame frame(ctx, base, 896);
    const uint32_t isKnown = Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(Load32(kScenario) + 8), frame.Address(0));
    if (True(isKnown))
    {
        // What is known about the map has one number for each kind of match: the most teams that it has places for
        const uint32_t kind = CallMethod(ctx, base, engine, 0);
        if (int32_t(teams) >= int8_t(uint32_t(Load8(kind + frame.Address(850)))))
            return 0;
    }
    return 1;
})

// Asks the rules by their function number 78.
//   In:  r3 engine: the rules
//   Out: r3 = what they answer
// (name unconfirmed)
H3_REPLACE_INT(822E11D0, match_ask_function_78, {
    const uint32_t engine = ctx.r3.u32;
    return CallMethod(ctx, base, engine, 312);
})

// Chooses by chance one of the teams that have players. It avoids the team that was chosen the last time.
//   Out: r3 = the team, or kNone if there are fewer than two
// (name unconfirmed)
H3_REPLACE_INT(822E1A98, match_choose_special_team, {
    constexpr uint32_t kMostTeams = 16;
    GuestFrame frame(ctx, base, 128);
    // Goes through all players who take part {the player's entry, +4 the table, +8 and +12 where it is}
    const uint32_t search = frame.Address(0), teams = frame.Address(16);
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    // Collect their teams, each once
    uint32_t count = 0;
    while (True(Call(ctx, base, players_iterator_next_active, search)))
    {
        const uint32_t team = Load32(Load32(search) + 312);
        if (team >= kMostTeams)
            continue;
        uint32_t place = 0;
        while (place < count && Load32(teams + place * 4) != team)
            ++place;
        if (place == count)
        {
            Store32(teams + count * 4, team);
            ++count;
        }
    }
    if (count <= 1)
        return kNone;
    // The game's own row of random numbers, which is the same each time a film is played. The upper 16 bits, times how many there are,
    // divided by 65536
    const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
    const uint32_t team = Load32(teams + (random * count >> 16) * 4);
    if (team != SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 16))
        return team;
    // It was this team the last time. (A small fault of the game: it adds 1 to the team and not to its place in the list, so the result can
    // be a team without players)
    return int32_t(team + 1) < int32_t(count) ? team + 1 : 0;
})

// Says whether two players or teams fight each other: they do unless they are the same.
//   In:  r4 one: the first
//        r5 two: the second
//   Out: r3 = 1 if they are enemies
// (name unconfirmed)
H3_REPLACE_INT(822E1BD8, match_players_are_enemies, {
    const uint32_t one = ctx.r4.u32, two = ctx.r5.u32;
    return one == kNone || two == kNone || one != two ? 1 : 0;
})

// Says whether a player may pick up something in a match: only while the round runs, and if the player's abilities allow it.
//   In:  r4 the player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822E1C00, match_player_may_pick_up, {
    const uint32_t player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning))
        return isRunning;
    // +735 is the ability "weapon pickup": 2 is "disallowed"
    return ((uint32_t(Load8(TlsElement(ctx, kPlayers, player, 880) + 735)) - 2) != 0 ? 1u : 0u);
})

// Does what every kind of match does when a player was killed by another one: some players may come back at once, and the points are
// noted.
//   In:  r4 killer: who did it
//        r6 victim: who was killed
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822E1C60, match_player_killed, {
    const uint32_t killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32, how = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    if (killer == kNone)
        return ctx.r3.u32;
    if (victim == kNone)
        return ctx.r3.u32;
    if (killer == victim)
        return ctx.r3.u32;
    // On a client all of this comes from the host
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    // Three rules look at the kill: dead friends may come back at once, both players wait shorter or longer the next time,
    // and there may be an achievement for it
    Call(ctx, base, match_respawn_team_on_kill, killer, 0u, isBetrayal);
    Call(ctx, base, players_change_respawn_growth, killer, victim);
    return Call(ctx, base, match_note_special_kill, killer, 0u, victim, isBetrayal, how);
})

// Gives one of the texts for multiplayer matches.
//   In:  r4 text: which text
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E1D18, match_get_text, {
    const uint32_t text = ctx.r4.u32;
    return Call(ctx, base, multiplayer_text_get, names::kMpScore, text);
})

// Fills in the state of a player as it is before anything was sent over the network.
//   In:  r6 state: the state (92 bytes) {+4 how long the player waits, +20 what they can do, .., +50 lives, +52 who killed them, .., +62 a friend,
//        +64 where they look, +76 how good the connections are}
//   Out: r3 = where the abilities are
H3_REPLACE_INT(822E1E50, match_player_state_clear, {
    const uint32_t state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Store8(state, 0);
    // The player waits for nothing, and there is no place where they died
    Store32(state + 4, 0);
    Store32(state + 8, 0);
    Store32(state + 12, 0);
    Store32(state + 16, 0);
    const uint32_t traits = state + 20;
    // Traits are what a player can do: how fast, how strong ..
    Call(ctx, base, player_traits_set_defaults, traits);
    Store8(state + 48, 0);
    Store16(state + 50, 0);
    Store16(state + 56, 0);
    Store8(state + 58, 0);
    Store8(state + 59, 0);
    Store32(state + 52, kNone);
    Store8(state + 60, 0);
    Store16(state + 62, kNone);
    // No killer, no friend, and they look forward
    Store32(state + 64, Load32(kForward));
    Store32(state + 68, Load32(kForwardY));
    Store32(state + 72, Load32(kForwardZ));
    Store32(state + 76, 0);
    Store32(state + 80, 0);
    Store32(state + 84, 0);
    Store32(state + 88, 0);
    return traits;
})

// Compares a player with the state that was last sent to the other consoles, and copies what has changed.
//   In:  r4 player: the number of the player
//        r5 changesAt: one bit for each part: which ones to look at; gets those that have changed
//        r7 state: the state that was sent
H3_REPLACE_INT(822E1EF8, match_player_state_collect, {
    const uint32_t which = uint32_t(Signed16(ctx.r4.u32)), changesAt = ctx.r5.u32, state = ctx.r7.u32;
    const uint32_t player = PlayerByNumber(ctx, which);
    if (player == 0)
    {
        Store32(changesAt, 0);
        return ctx.r3.u32;
    }
    GuestFrame frame(ctx, base, 112);
    const uint32_t inMatch = TlsSlot(ctx, tls::kGameEngineGlobals) + which * 24, smallNumber = Load8(inMatch + kNumber);
    const uint32_t isBlocked = int32_t(Load32(player + 640)) > 0 ? 1 : 0, lives = Load16(player + 710), killer = Load32(player + 712);
    const uint32_t wanted = Load32(changesAt);
    uint32_t changed = 0;

    if ((wanted & kWaiting) != 0)
    {
        // These are sent whenever somebody asks
        Store32(state + 4, Load16(inMatch + kWait));
        Copy(state + 8, inMatch + kHead, 12);
        changed |= kWaiting;
    }
    for (const Traits& traits : kTraits)
    {
        if ((wanted & traits.bit) == 0)
            continue;
        bool isSame = true;
        for (uint32_t i = 0; i < traits.size; ++i)
            isSame = isSame && Load8(state + traits.inState + i) == Load8(player + traits.atPlayer + i);
        if (isSame)
            continue;
        Call(ctx, base, traits.copy, state + traits.inState, player + traits.atPlayer, 0u);
        changed |= traits.bit;
    }

    // The rest are single numbers: note those that are different now
    const auto Note8 = [&](uint32_t part, uint32_t at, uint32_t now) {
        if ((wanted & part) == 0 || Load8(state + at) == now)
            return;
        Store8(state + at, now);
        changed |= part;
    };
    Note8(kSmallNumber, 0, smallNumber);
    Note8(kIsBlocked, 48, isBlocked);
    if ((wanted & kConnections) != 0
        && True(Call(ctx, base, player_get_connection_quality, uint32_t(Load16(player)) << 16 | which, state + 76)))
    {
        for (uint32_t i = 0; i < 16; i += 2)
            Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + kConnectionsAt + which * 16 + i, Load16(state + 76 + i));
        changed |= kConnections;
    }
    if ((wanted & kLives) != 0 && Load16(state + 50) != lives)
    {
        Store16(state + 50, lives);
        changed |= kLives;
    }
    // Of other players only the number is sent
    const uint32_t killersNumber = killer != kNone ? killer & 0xFFFF : kNone;
    if ((wanted & kKiller) != 0 && Load32(state + 52) != killersNumber)
    {
        Store32(state + 52, killersNumber);
        changed |= kKiller;
    }
    if (const uint32_t times = Load32(player + 644); (wanted & kTimesLeft) != 0 && Load16(state + 56) != times)
    {
        Store16(state + 56, times);
        changed |= kTimesLeft;
    }
    const uint32_t bits = Load32(player + 4);
    Note8(kSwitch10, 58, bits >> 10 & 1);
    Note8(kSwitch0, 59, bits & 1);
    Note8(kSwitch12, 60, bits >> 12 & 1);
    // "No friend" is 0xFFFF on one side and -1 on the other, so without a friend this always counts as changed
    if (const uint32_t friendsNumber = Load32(player + 760) & 0xFFFF; (wanted & kFriend) != 0 && SignedShort(state + 62) != friendsNumber)
    {
        Store16(state + 62, friendsNumber);
        changed |= kFriend;
    }
    // Where they look, if they have a body
    if (const uint32_t body = Load32(player + 40); (wanted & kLooks) != 0 && body != kNone)
    {
        Copy(state + 64, Data(ctx, body) + 412, 12);
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, state + 64);
        changed |= kLooks;
    }
    Store32(changesAt, changed);
    return ctx.r3.u32;
})

// Takes over the state of a player that another console has sent.
//   In:  r4 player: the number of the player
//        r5 changes: one bit for each part that was sent
//        r7 the state
//   Out: r3 = 1 if the player exists
H3_REPLACE_INT(822E24F0, match_player_state_apply, {
    const uint32_t which = uint32_t(Signed16(ctx.r4.u32)), changes = ctx.r5.u32, state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t player = PlayerByNumber(ctx, which);
    if (player == 0)
        return 0;
    GuestFrame frame(ctx, base, 48);
    const auto InMatch = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + which * 24; };
    // Of other players only the number was sent: make a handle of it
    const auto HandleOf = [&](uint32_t number) {
        const uint32_t players = TlsSlot(ctx, kPlayers);
        return uint32_t(Load16(Load32(players + 68) + Load32(players + 36) * number)) << 16 | number;
    };

    if ((changes & kWaiting) != 0)
    {
        const uint32_t wait = Load32(state + 4), inMatch = InMatch();
        Store32(player + 632, wait);
        Store16(inMatch + kWait, wait);
        Store16(inMatch + kWaitAtFirst, wait);
        Copy(inMatch + kHead, state + 8, 12);
        // Without a place there is (0, 0, 500)
        const auto IsNear = [&](double distance) { return std::fabs(distance) < Real(kTiny); };
        const bool isNowhere = IsNear(Real(inMatch + kHead)) && IsNear(Real(inMatch + kHead + 4))
            && IsNear(Single(Real(inMatch + kHead + 8) - Real(kNowhereHeight)));
        Store8(inMatch + kPlaceKnown, isNowhere ? 0 : 1);
    }
    for (const Traits& traits : kTraits)
    {
        if ((changes & traits.bit) != 0)
            Call(ctx, base, traits.copy, player + traits.atPlayer, state + traits.inState, 0u);
    }
    if ((changes & kSmallNumber) != 0)
        Store8(InMatch() + kNumber, Load8(state));

    // One bit in the player's switches
    const auto TakeSwitch = [&](uint32_t part, uint32_t at, uint32_t bit) {
        if ((changes & part) == 0)
            return;
        const uint32_t others = Load32(player + 4) & ~bit;
        Store32(player + 4, Load8(state + at) != 0 ? others | bit : others);
    };
    TakeSwitch(kIsBlocked, 48, 4);
    if ((changes & kConnections) != 0)
    {
        // How good the player's connections are: 16 bytes
        for (uint32_t i = 0; i < 16; i += 2)
            Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + kConnectionsAt + which * 16 + i, Load16(state + 76 + i));
    }
    if ((changes & kLives) != 0)
        Store16(player + 710, Load16(state + 50));
    if ((changes & kKiller) != 0)
    {
        const uint32_t killer = Load32(state + 52);
        Store32(player + 712, PlayerByNumber(ctx, killer) != 0 ? HandleOf(killer) : kNone);
    }
    if ((changes & kTimesLeft) != 0)
        Store32(player + 644, Load16(state + 56));
    TakeSwitch(kSwitch10, 58, 1 << 10);
    TakeSwitch(kSwitch0, 59, 1);
    TakeSwitch(kSwitch12, 60, 1 << 12);
    if ((changes & kFriend) != 0)
    {
        const uint32_t friendsNumber = uint32_t(SignedShort(state + 62));
        Store32(player + 760, friendsNumber != kNone ? HandleOf(friendsNumber) : kNone);
    }
    if ((changes & kLooks) == 0)
        return 1;
    const uint32_t handle = HandleOf(which), looks = state + 64;
    uint32_t body = Load32(player + 40);
    const uint32_t user = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((handle & 0xFFFF) + 29) * 4);
    if (body != kNone)
    {
        // Who builds a level flies as a small machine, but has a hidden body, which is the one to turn
        if (True(Call(ctx, base, player_is_forge_monitor, handle, 0u, 0u)))
        {
            const uint32_t hiddenBody = Call(ctx, base, player_find_hidden_body, handle);
            body = hiddenBody != kNone ? hiddenBody : Load32(player + 40);
        }
        Call(ctx, base, unit_set_aiming_and_looking, body, looks, looks);
    }
    // They play at this console: turn their camera, too
    if (user != kNone)
        Call(ctx, base, player_control_set_direction, user, looks);
    return 1;
})

// Fills in the state of the match as it is before anything was sent over the network: all 0, and the nine numbers at +10 are "none".
//   In:  r4 state: the state (44 bytes)
//   Out: r3 = the same place
H3_REPLACE_INT(822E29A8, match_state_clear, {
    const uint32_t state = ctx.r4.u32;
    constexpr uint32_t kSize = 44, kNumbers = 10, kNumberCount = 9;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, state, 0u, kSize);
    for (uint32_t i = 0; i < kNumberCount; ++i)
        Store16(state + kNumbers + i * 2, kNone);
    return state;
})

// Compares the match with the state that was last sent to the other consoles, and copies what has changed.
//   In:  r4 which: one bit for each part to look at
//        r5 changesAt: gets one bit for each part that has changed
//        r6 state: the state that was sent
H3_REPLACE_INT(822E2A00, match_state_collect, {
    // The parts (one bit each)
    constexpr uint32_t kTeams = 1 << 0, kMoreOfTeams = 1 << 1, kRound = 1 << 2, kSwitch = 1 << 3, kTime1 = 1 << 4, kTime2 = 1 << 5;
    const uint32_t which = ctx.r4.u32, changesAt = ctx.r5.u32, state = ctx.r6.u32;
    const auto Match = [&](uint32_t offset) { return TlsSlot(ctx, tls::kGameEngineGlobals) + offset; };
    const auto NoteChange = [&](uint32_t part) { Store32(changesAt, Load32(changesAt) | part); };
    // The numbers about the teams: 28 bytes, and 8 more. If one is different, all are copied
    const auto CollectBytes = [&](uint32_t part, uint32_t to, uint32_t from, uint32_t size) {
        if ((which & part) == 0 || CompareBytes(to, from, size) == 0)
            return;
        for (uint32_t i = 0; i < size; ++i)
            Store8(to + i, Load8(from + i));
        NoteChange(part);
    };
    CollectBytes(kTeams, state, Match(6), 28);
    CollectBytes(kMoreOfTeams, state + 28, Match(34), 8);
    // Single numbers: the round, a switch and two times
    if ((which & kRound) != 0 && Load8(state + 36) != SignedShort(Match(57608)))
    {
        Store8(state + 36, Load16(Match(57608)));
        NoteChange(kRound);
    }
    if ((which & kSwitch) != 0)
        if (const uint32_t isOn = Load8(Match(81216)); (Load8(state + 37) != 0) != isOn)
        {
            Store8(state + 37, isOn != 0);
            NoteChange(kSwitch);
        }
    const auto CollectShort = [&](uint32_t part, uint32_t to, uint32_t from) {
        if ((which & part) == 0 || Load16(to) == Load16(from))
            return;
        Store16(to, Load16(from));
        NoteChange(part);
    };
    CollectShort(kTime1, state + 38, Match(57610));
    CollectShort(kTime2, state + 40, Match(63884));
    return ctx.r3.u32;
})

// Takes over the state of the match that another console has sent.
//   In:  r4 changes: one bit for each part that was sent
//        r5 the state
//   Out: r3 = always 1
H3_REPLACE_INT(822E2CB8, match_state_apply, {
    const uint32_t changes = ctx.r4.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The numbers about the teams
    if ((changes & 1) != 0)
    {
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 6, Load16(state));
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 8, Load16(state + 2));
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 10, Load16(state + 4));
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12, Load16(state + 6));
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 14, Load16(state + 8));
        // Copy 9 pairs of bytes
        CopyBytes(TlsSlot(ctx, tls::kGameEngineGlobals) + 16, state + 10, 18);
        Call(ctx, base, players_set_looks_again);
        Call(ctx, base, match_statistics_note_teams);
    }
    if ((changes & 2) != 0)
    {
        CopyBytes(TlsSlot(ctx, tls::kGameEngineGlobals) + 34, state + 28, 8);
    }
    // The part of the round; the change has to be announced
    if ((changes & 4) != 0)
    {
        const uint32_t phase = Load8(state + 36);
        if (SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 57608) != phase)
        {
            Call(ctx, base, game_engine_set_state, phase);
            Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57608, Load8(state + 36));
        }
    }
    // The time ran out
    if ((changes & 8) != 0)
        Call(ctx, base, game_note_finished);
    if ((changes & 0x10) != 0)
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57610, Load16(state + 38));
    if ((changes & 0x20) == 0)
        return 1;
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63884, Load16(state + 40));
    return 1;
})

// A rule for matches with teams: when a player kills an enemy, the dead players of the own team come back at once.
//   In:  r3 killer: who did it
//        r5 isBetrayal: 1 if the victim was in the same team
//   Out: r3 = a leftover
H3_REPLACE_INT(822E2E28, match_respawn_team_on_kill, {
    const uint32_t killer = ctx.r3.u32, isBetrayal = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (!True(hasTeams))
        return hasTeams;
    const uint32_t match = RulesOfMatch(ctx);
    // Is the rule switched on?
    if ((uint32_t(Load8(match + 264)) & 8) == 0)
        return hasTeams;
    if (True(isBetrayal))
        return hasTeams;
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    const uint32_t hasPlayer = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    if (!True(hasPlayer))
        return hasPlayer;
    while (true)
    {
        const uint32_t player = Load32(frame.Address(0));
        // Dead, and in the killer's team: no more waiting
        if (Load32(player + 40) == kNone && Load32(player + 312) == Load32(TlsElement(ctx, kPlayers, killer, 880) + 312))
        {
            const uint32_t handle = Load32(frame.Address(8));
            Store32(TlsElement(ctx, kPlayers, handle, 880) + 632, 0);
            Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + uint32_t(uint16_t(handle)) * 24 + 66228, 0);
            Call(ctx, base, player_rules_changed, Signed16(uint32_t(uint16_t(handle))), 1u);
        }
        const uint32_t hasNext = Call(ctx, base, players_iterator_next_active, frame.Address(0));
        if (!True(hasNext))
            break;
    }
    return ctx.r3.u32;
})

// Gives achievements to a player for a kill.
//   In:  r3 killer: who did it
//        r5 victim: who was killed
//        r6 isBetrayal: 1 if both are in the same team
//        r7 how: the medals for this kill, one bit for each
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E3038, match_note_special_kill, {
    enum Medal : uint32_t
    {
        kBlow = 1 << 0,
        kBlowFromBehind = 1 << 1,
        kRunOver = 1 << 2,
        kStuckGrenade = 1 << 3,
        kHeadshot = 1 << 4,
        kTwoOrMoreAtOnce = 0x1FF00,  // one bit for each number up to ten
        kThreeAtOnce = 1 << 9,
        kFourAtOnce = 1 << 10,
        kFiveWithoutDying = 1 << 17,
        kTenWithoutDying = 1 << 18
    };
    // The achievements, by the names that players see
    enum Achievement : uint32_t
    {
        kTwoForOne = 34,
        kTripleKill = 36,
        kOverkill = 37,
        kKillingFrenzy = 38,
        kSteppinRazor = 39,
        kMongooseMowdown = 40,
        kUpCloseAndPersonal = 41,
        kLeeRWilsonMemorial = 42,
        kHeadshotHoncho = 46
    };
    // With what somebody was killed
    enum Cause : uint32_t { kFist = 3, kSpartanLaser = 21, kEnergySword = 25, kThing1 = 31, kThing2 = 32, kThing3 = 34 };  // (31 to 34:
                                                                                      // blows with the things that some rules give to players)
    constexpr uint32_t kMongoose = 868;   // the number of its name
    constexpr uint32_t kHasLeft = 2;      // a mark of a player
    constexpr uint32_t kCharacter = 40, kLastCauses = 794;  // of a player; five bytes, the newest first, each one times 4
    constexpr uint32_t kPlayers16 = 16, kInPlayers = 304, kInStatistics = 1048;  // how many players, and the sizes of their entries
    const uint32_t killer = ctx.r3.u32, victim = ctx.r5.u32, isBetrayal = ctx.r6.u32, how = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    if (killer == victim || True(isBetrayal) || killer == kNone)
        return killer;
    // Nothing for somebody who has left the game
    if ((Load32(TlsElement(ctx, kPlayers, victim, 880) + 4) & kHasLeft) != 0)
        return TlsSlot(ctx, kPlayers);
    const uint32_t data = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), killer);
    const bool isThere = data != 0;
    const uint32_t index = isThere ? killer & 0xFFFF : kNone;

    const auto Give = [&](Achievement which) { Call(ctx, base, player_unlock_achievement, killer, uint32_t(which)); };
    const auto Has = [&](uint32_t medals) { return (how & medals) != 0; };
    const auto CauseOf = [&](uint32_t kill) { return uint32_t(Load8(data + kLastCauses + kill) >> 2); };  // 0 = the last kill
    // One of the numbers in the statistics of this match (bit 0 of each is a mark). kNone if nothing is counted
    const auto Count = [&](uint32_t which) {
        const bool isCounted = Load8(kMatchStatistics) != 0 && Load8(kStatisticsPlayers + index * kInPlayers) != 0;
        return int32_t(isCounted ? uint32_t(Load16(which + index * kInStatistics) >> 1) : kNone);
    };

    if (Has(kRunOver) && isThere)
    {
        // The vehicle is the outermost of the things in which the killer sits
        uint32_t vehicle = kNone;
        for (uint32_t object = Load32(data + kCharacter); object != kNone; object = Load32(Data(ctx, object) + 16))
            vehicle = object;
        if (True(Call(ctx, base, object_is_vehicle_with_ai_type, vehicle, kMongoose)))
            Give(kMongooseMowdown);
    }
    if (Has(kTwoOrMoreAtOnce) && isThere && CauseOf(0) == kSpartanLaser && CauseOf(1) == kSpartanLaser)
        Give(kTwoForOne);
    if (Has(kThreeAtOnce))
    {
        Give(kTripleKill);
        if (isThere && CauseOf(0) == kEnergySword && CauseOf(1) == kEnergySword && CauseOf(2) == kEnergySword)
            Give(kSteppinRazor);
    }
    if (Has(kFourAtOnce))
        Give(kOverkill);
    // Five kills in this match with a grenade that sticks
    if (Has(kStuckGrenade) && index < kPlayers16 && Count(kStuckKills) >= 5)
        Give(kLeeRWilsonMemorial);
    if (Has(kFiveWithoutDying) && isThere)
    {
        // All five with blows of some kind
        bool areBlows = true;
        for (uint32_t kill = 0; kill < 5; ++kill)
        {
            const uint32_t cause = CauseOf(kill);
            if (cause != kFist && cause != kThing1 && cause != kThing2 && cause != kThing3)
                areBlows = false;
        }
        if (areBlows)
            Give(kUpCloseAndPersonal);
    }
    if (Has(kTenWithoutDying))
        Give(kKillingFrenzy);
    // Five blows in this match, from the front or from behind, are enough as well
    for (const uint32_t blow : { uint32_t(kBlow), uint32_t(kBlowFromBehind) })
        if (Has(blow) && index < kPlayers16 && Count(kKillsByBlow) + Count(kKillsFromBehind) >= 5)
            Give(kUpCloseAndPersonal);
    // Ten headshots in this match, with all weapons together
    if (Has(kHeadshot) && isThere && int32_t(Call(ctx, base, statistics_sum_for_weapons, index, 4u, 1u)) >= 10)
        Give(kHeadshotHoncho);
    return ctx.r3.u32;
})

// Gives how many seconds a round of Capture the Flag may go on after its time is over, if a team is about to win ("sudden death").
//   Out: r3 = the seconds; 0: not at all, -1: as long as it takes
// (name unconfirmed)
H3_REPLACE_INT(822E3498, flag_get_sudden_death_time, {
    return uint32_t(Load16(Load32(kFlagRules) + 438));
})

// Clears what is noted about the flag of a team, and lets the other consoles know.
//   In:  r4 team: which team
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E34A8, flag_reset_counters, {
    const uint32_t team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // For how many seconds the flag was alone, and the ticks of the present second
    Store16(((team + 0x7BFE) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
    Store16(((team + 0x7C28) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
    Call(ctx, base, engine_state_note_change, 512u);
    // For how long a player has stood next to it
    Store32(((team + 0x3DF6) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
    Call(ctx, base, engine_state_note_change, 256u);
    // It is at its place
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63540, 0);
    return Call(ctx, base, engine_state_note_change, 1024u);
})

// Prepares a round of a match with flags: switches the places of the flags on, and forgets who has done what.
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(822E3528, flag_match_begin_round, {
    GuestFrame frame(ctx, base, 64);
    uint32_t index = 0;
    uint32_t offset = 0;
    // For each of the 9 teams (the last one is nobody): the places from which flags are taken, and those to which they are brought
    do
    {
        Call(ctx, base, match_areas_prepare, TlsSlot(ctx, tls::kGameEngineGlobals) + offset + 0xE18C, 0u, 1024u, index);
        Call(ctx, base, match_areas_prepare, TlsSlot(ctx, tls::kGameEngineGlobals) + offset + 0xECA8, 0u, 256u, index);
        index = index + 1;
        offset = offset + 316;
    } while (int32_t(offset) < 2844);
    // Extra time doesn't run any more (bit 2), nor does its other mark (bit 4)
    const uint32_t bits = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444, bits & 0xFFFD);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444, bits & 0xFFF9);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 63436, 0);
    Call(ctx, base, engine_state_note_change, 2048u);
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 63429, 0);
    return 1;
})

// Prepares a match with flags: asks for the settings, forgets everything about earlier flags, and notes how many flags there are.
//   Out: r3 = always 1
H3_REPLACE_INT(822E35F8, flag_match_initialize, {
    constexpr uint32_t kFlags = 9;  // one for each of eight teams, and one of nobody
    // in the state of the match: an entry for each flag
    constexpr uint32_t kStoodFor = 0xF7D8, kSecondsAlone = 0xF7FC, kMatters = 0xF810, kQuietFor = 0xF83E;
    constexpr uint32_t kMatchBits = 63446, kHasOneFlag = 1 << 0, kHasTwoFlags = 1 << 1;
    GuestFrame frame(ctx, base, 32);
    // Ask the rules of the match for the settings of this kind of game
    const uint32_t match = RulesOfMatch(ctx);
    CallMethod(ctx, base, match + 4, 32, 1u, kFlagRules);
    // The places where flags stand and where they have to go
    const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals), areas = globals + 0xE18C;
    if (areas != 0)
        Call(ctx, base, bomb_match_construct_places, areas);
    Call(ctx, base, memory_fill, areas, 0u, 5848u);
    // For each flag: how many seconds it was left alone, for how long somebody has stood next to it to bring it back, for how long not to say again
    // that
    // it is away, and the player for whom it matters most. Nothing yet
    for (uint32_t flag = 0; flag < kFlags; ++flag)
    {
        Store16(globals + kSecondsAlone + flag * 2, kNone);
        Store32(globals + kStoodFor + flag * 4, kNone);
        Store16(globals + kQuietFor + flag * 2, kNone);
        Store32(globals + kMatters + flag * 4, kNone);
    }
    // How many of the teams have a flag?
    const uint32_t flags = Load8(Load32(kFlagRules) + 434);
    if (flags == 1 || flags == 2)
        Store16(globals + kMatchBits, Load16(globals + kMatchBits) | (flags == 1 ? kHasOneFlag : kHasTwoFlags));
    return 1;
})

// Forgets the settings of capture the flag, at the end of a match.
H3_REPLACE_INT(822E3748, flag_match_dispose, {
    Store32(kFlagRules, 0);
    return ctx.r3.u32;
})

// With only one flag, the teams take turns. Chooses the first team that takes part as the one that has the flag and defends it, and prepares
// the flags.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E3758, flag_match_choose_defenders, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kHasOneFlag = 1, kTeams = 8, kDefendersHaveChanged = 64;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals);
    if ((Load16(globals + 63446) & kHasOneFlag) != 0)
    {
        const uint32_t teams = Load16(globals + 12);
        uint32_t defenders = kNone;
        for (uint32_t team = 0; team < kTeams && defenders == kNone; ++team)
            if ((ShiftBit(team) & teams) != 0)
                defenders = team;
        Store32(globals + 63432, defenders);
        // Tell the other consoles which team it is
        Call(ctx, base, engine_state_note_change, kDefendersHaveChanged);
    }
    // Make each flag at its place
    const uint32_t last = Call(ctx, base, flags_make_all);
    Store32(globals + 63436, 0);
    return last;
})

// Tells one player that a match with flags begins ("ctf_game_start" in the game's texts).
//   In:  r4 player: the player who shall see it
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E3830, flag_match_begin_event_send, {
    const uint32_t player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // "Capture the Flag begins"
    return match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kFlags, .which = match_news::flags::kBegins, .listener = player });
})

// Sends the news that a flag is back at its place.
//   In:  r4 team: the flag's team; 8 = it belongs to nobody
//        r5 byPlayer: 1 if a player brought it back, 0 if it went back alone
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E3888, flag_returned_event_send, {
    const uint32_t team = ctx.r4.u32, byPlayer = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t which = True(byPlayer) ? match_news::flags::kBroughtBack : match_news::flags::kIsBack;
    // Whose flag? The one in the middle belongs to nobody
    constexpr int32_t kNobodys = 8;
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kFlags, .which = which, .otherTeam = int16_t(team) != kNobodys ? Signed16(team) : kNone });
})

// Does what is needed when a player appears in a match with flags. With one flag, the player is told whether to attack or to defend.
//   In:  r3 engine: the rules
//        r4 the player
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E3900, flag_match_player_spawned, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
    if (int32_t(team) < 0)
        return engine;
    if (int32_t(team) >= 8)
        return engine;
    // Only in the first round. The player is told that the match begins (function 78 of the rules)
    const uint32_t isEarly = Call(ctx, base, game_engine_get_round_index);
    if (isEarly != 0)
        return isEarly;
    const uint32_t told = CallMethod(ctx, base, engine, 312, player);
    // With one flag, also which team defends it
    if ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) & 1) == 0)
        return told;
    return Call(ctx, base, flag_side_event_send, player);
})

// A player with a flag has reached a place where flags are brought. If the rules are satisfied, the team gets its point: the statistics,
// the news and the flag are taken care of, and dead players may come back.
//   In:  r3 engine: the rules
//        r4 playerHandle: the player
//        r5 flagTeam: the flag's team; 8 = it belongs to nobody
//   Out: r3 = whatever the last function left
H3_REPLACE_INT(822E39B0, flag_try_to_score, {
    constexpr uint32_t kAreas = 0xE18C, kAreaSize = 316, kNobody = 8, kTellScored = 332, kNoWeapon = kNone;
    // In the state of the match: one byte for each team, bit 0: its flag is away; and for how many ticks not to say again that it is
    constexpr uint32_t kFlagStates = 63540, kIsAway = 1, kQuietFor = 0xF83E, kMayBeSaid = 0xFFFF, kQuietSeconds = 5;
    // In the rules: the own flag must be at home (bit 0), and whose dead players come back at once
    constexpr uint32_t kHomeRule = 432, kComeBackRule = 435;
    enum { kOwnTeam = 1, kEnemies = 2, kEverybody = 3 };
    const uint32_t engine = ctx.r3.u32, playerHandle = ctx.r4.u32, flagTeam = ctx.r5.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t player = TlsElement(ctx, kPlayers, playerHandle, 880), data = Data(ctx, Load32(player + 40));
    const auto Team = [&] { return Load32(player + 312); };
    // The flag is the weapon in the player's hand
    const uint32_t weapon = Signed8(Load8(data + 602)), flag = weapon != kNoWeapon ? Load32(data + 608 + weapon * 4) : kNone;

    // Does the player stand where the own team brings flags?
    const uint32_t area = Call(ctx, base, team_get_role, Team());
    if (!True(Call(ctx, base, match_areas_contain_player, TlsSlot(ctx, tls::kGameEngineGlobals) + kAreas + area * kAreaSize, playerHandle, 0u)))
        return ctx.r3.u32;
    bool mayScore = true;
    if ((Load8(Load32(kFlagRules) + kHomeRule) & 1) != 0)
    {
        const uint32_t team = Team();
        const bool hasFlag = Call(ctx, base, engine_record_find, Signed16(team)) != 0;
        mayScore = hasFlag && (Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + kFlagStates + team) & kIsAway) == 0;
    }

    // No, the own flag is away: say so, but not more often than every five seconds
    if (!mayScore)
    {
        const auto QuietFor = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + kQuietFor + Team() * 2; };
        if (Load16(QuietFor()) != kMayBeSaid)
            return ctx.r3.u32;
        match_news::Send(ctx, base, frame.Address(64),
            { .kind = match_news::kFlags, .which = match_news::flags::kMayNotScore, .player = playerHandle,
                .team = Load32(TlsElement(ctx, kPlayers, playerHandle, 880) + 312), .otherTeam = Team() });
        const uint32_t ticks = SignedShort(TlsSlot(ctx, kGameTime) + 4) * kQuietSeconds;
        Store16(QuietFor(), ticks);
        return ctx.r3.u32;
    }

    // A point. Note it in the statistics, with the time and the place
    if (Load8(kKeepsStatistics) != 0 && Load8(kStatisticsAreFixed) == 0)
    {
        // {(bytes) kind, player, another player, +4 place, +16 and +20 the numbers, +32 time}
        const uint32_t event = frame.Address(16);
        Call(ctx, base, memory_fill, event + 1, 0u, 35u);
        Store8(event + 1, playerHandle);
        Store8(event + 2, kNone);
        Store8(event, 3);
        const uint32_t now = Call(ctx, base, time_get_seconds, 0u);
        Store32(event + 16, flagTeam);
        Store32(event + 20, 1);
        Store32(event + 32, now - Load32(kStatisticsStart));
        if (True(Call(ctx, base, player_get_place_for_event, playerHandle, event + 4)))
            Call(ctx, base, statistics_add_event, event);
    }
    Call(ctx, base, flag_scored, playerHandle, int16_t(flagTeam) != int16_t(kNobody) ? Signed16(flagTeam) : kNone);
    Call(ctx, base, flag_bring_home, flag);
    CallMethod(ctx, base, engine, kTellScored, flagTeam);
    const auto ComeBackRule = [&] { return Load8(Load32(kFlagRules) + kComeBackRule); };
    if (ComeBackRule() == 0)
        return ctx.r3.u32;

    // Dead players come back at once, if the rule is about them. An iterator {player, +4 the list, +8 handle, +12 where it is}
    const uint32_t iterator = frame.Address(0);
    Store32(iterator + 12, kNone);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, iterator)))
    {
        const uint32_t other = Load32(iterator), bits = Load32(other + 4);
        if ((bits & 3) != 1 || Load32(other + 40) != kNone)  // not in the match, or alive
            continue;
        const bool isOwnTeam = Load32(other + 312) == Team();
        const uint32_t rule = ComeBackRule();
        if (rule == kEverybody || (rule == kOwnTeam && isOwnTeam) || (rule == kEnemies && !isOwnTeam))
            Call(ctx, base, player_let_come_back_now, Load32(iterator + 8));
    }
    return ctx.r3.u32;
})

// Looks after a player in a match with flags: whoever has a flag as their only weapon may have reached the place to bring it to.
//   In:  r3 engine: the rules
//        r4 the player
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E3D08, flag_match_player_update, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32;
    constexpr uint32_t kUnit = 40, kIsPaused = 63528, kWeaponInHand = 602, kWeapons = 608, kSeat = 582, kTeam = 390, kWeaponKind = 1028;
    constexpr uint32_t kFlag = 1, kTryToScore = 324;
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = Call(ctx, base, match_update_player, engine, player);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return answer;
    // Not while the match waits, and only for a player who lives and doesn't sit in a vehicle
    answer = Call(ctx, base, engine_round_counts);
    if (!True(answer) || Load8(TlsSlot(ctx, kGame) + kIsPaused) != 0)
        return answer;
    const uint32_t body = Load32(TlsElement(ctx, kPlayers, player, 880) + kUnit);
    if (body == kNone || Load16(Data(ctx, body) + kSeat) != 0xFFFF)
        return answer;
    // Is the weapon in their hand a flag, and whose?
    const uint32_t inHand = Signed8(Data(ctx, body) + kWeaponInHand), weapon = inHand != kNone ? Load32(Data(ctx, body) + kWeapons + inHand * 4)
        : kNone;
    if (int16_t(weapon) == -1)
        return answer;
    const uint32_t weaponData = Data(ctx, weapon), flagTeam = SignedShort(weaponData + kTeam);
    if (Load16(TagData(Load32(weaponData)) + kWeaponKind) != kFlag || flagTeam == kNone)
        return answer;
    return CallMethod(ctx, base, engine, kTryToScore, player, flagTeam);
})

// Finds the player for whom a flag matters most, and notes that player for the flag's team.
//   In:  r3 the flag
// (name unconfirmed)
H3_REPLACE_INT(822E3E78, flag_find_carrier_candidate, {
    const uint32_t flag = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kNoTeam = 8;
    const uint32_t walk = frame.Address(0), flagTeam = SignedShort(Data(ctx, flag) + 390);
    // Compare all players of the flag's team, or of all teams if it belongs to nobody
    uint32_t best = kNone;
    int32_t mostKills = std::numeric_limits<int32_t>::min();
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, walk)))
    {
        if (flagTeam != kNoTeam && Load32(Load32(walk) + 312) != flagTeam)
            continue;
        // The player with the most kills wins
        const uint32_t player = Load32(walk + 8);
        const int32_t kills = int32_t(Call(ctx, base, player_get_kills, player));
        if (kills > mostKills)
        {
            mostKills = kills;
            best = player;
        }
    }
    if (flagTeam <= kNoTeam)
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF810 + flagTeam * 4, best);
    return ctx.r3.u32;
})

// Tells the display of a player that the time of the round is over but the match goes on ("sudden death"), and whether that has an end.
//   In:  r4 display: what is shown for the player {.., +68 (byte) the words "sudden death" are shown, +69 (byte) with the time behind them}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E3F48, flag_show_sudden_death, {
    const uint32_t display = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Bit 1: extra time runs. Bit 2: nobody is near a flag any more, and the last seconds are counted
    const uint32_t bits = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444);
    if (((bits >> 1) & 1) == 0)
        return ctx.r3.u32;
    if ((bits & 4) != 0)
        return ctx.r3.u32;
    Store8(display + 68, 1);
    // How long may it last? The rules of each kind of match know that
    const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
    const uint32_t seconds = CallMethod(ctx, base, engine, 336, display);
    if (int16_t(seconds) < 0)
    {
        Store8(display + 69, 0);
        return seconds;
    }
    if ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444)) & 4) == 0)
        return seconds;
    Store8(display + 69, 1);
    Store8(display + 68, 0);
    return seconds;
})

// Looks after a flag that is not at its place, once in every step of the game. Says whether it has to go back now: because a player of
// its own team stands next to it for long enough, or because it was left alone for too long.
//   In:  r4 record: the flag: +0 the object, +4 its place, +12 who carries it, or kNone
//   Out: r3 = 1 if the flag has to go back
H3_REPLACE_INT(822E42A8, flag_should_return, {
    constexpr uint32_t kMostTeam = 8;
    constexpr uint32_t kTimesHaveChanged = 512, kReturningHasChanged = 256;  // what the other consoles are told
    const uint32_t record = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, Load32(record)), team = SignedShort(data + 390), ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    // From the rules: how long a player has to stand next to it, and after how long it goes back by itself (seconds; less than 0: never)
    const uint32_t standSeconds = SignedShort(Load32(kFlagRules) + 436), lonelySeconds = SignedShort(Load32(kFlagRules) + 442);
    // For each team: how long somebody has stood there (ticks), how long the flag was alone (seconds, and ticks), and how long it is marked
    const auto StoodAt = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF7D8 + team * 4; };
    const auto SecondsAt = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF7FC + team * 2; };
    const auto TicksAt = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF850 + team * 2; };
    const auto MarkedAt = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF83E + team * 2; };
    const auto Tell = [&](uint32_t what) { Call(ctx, base, engine_state_note_change, what); };

    bool isDue = false;
    if (team <= kMostTeam && Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        const uint32_t carrier = Load32(record + 12);
        const bool isAway = (Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + 63540 + team) & 1) != 0;
        // Somebody has it: note that in the statistics
        if (carrier != kNone)
            Call(ctx, base, statistics_note_player_place, carrier, 1u, SignedShort(record + 4));
        // Then, or if it is at its place, the clock doesn't run
        if ((carrier != kNone || !isAway) && Load16(SecondsAt()) != 0xFFFF)
        {
            Store16(TicksAt(), kNone);
            Store16(SecondsAt(), kNone);
            Tell(kTimesHaveChanged);
        }
        if (isAway)
        {
            if (const uint32_t wanted = standSeconds * ticksPerSecond; int32_t(wanted) >= 0)
            {
                // Is a player of the flag's team near?
                const uint32_t globals = TagData(Load32(Load32(kGameGlobalsTag) + 416));
                ctx.f1.f64 = Real(Load32(Load32(globals + 16) + 280) + 372);
                const bool isNear = True(Call(ctx, base, flag_player_is_near, Load32(record), 0u, 1u));
                const uint32_t stood = Load32(StoodAt());
                if (isNear && carrier == kNone)
                {
                    Store32(StoodAt(), stood + 1);
                    if (int32_t(stood + 1) >= int32_t(wanted))
                    {
                        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 63429, 1);
                        isDue = true;
                    }
                    Tell(kReturningHasChanged);
                }
                else if (int32_t(stood) > 0)
                {
                    Store32(StoodAt(), stood - 1);
                    Tell(kReturningHasChanged);
                }
            }
            if (carrier == kNone && int32_t(lonelySeconds) > 0)
            {
                Store16(TicksAt(), Load16(TicksAt()) + 1);
                // One more second has passed
                if (Short(TicksAt()) >= Short(TlsSlot(ctx, kGameTime) + 4))
                {
                    if (Short(SecondsAt()) < 255)
                        Store16(SecondsAt(), Load16(SecondsAt()) + 1);
                    Tell(kTimesHaveChanged);
                    Store16(TicksAt(), kNone);
                    if (Short(SecondsAt()) >= int32_t(lonelySeconds))
                        isDue = true;
                }
            }
            // Not in a moment in which the object isn't really there (I am not sure what these two mean)
            if ((Load32(data + 4) & 1 << 8) == 0 && Load8(data + 20) == 255)
                isDue = false;
        }
        // For whom does the flag matter now?
        Call(ctx, base, flag_find_carrier_candidate, Load32(record));
    }
    const int32_t marked = Short(MarkedAt());
    Store16(MarkedAt(), marked <= 0 ? kNone : uint32_t(marked - 1));
    return isDue;
})

// Looks after a match with flags, once in every step of the game: flags that have to go back to their places are made again there.
//   In:  r3 engine: the rules
//   Out: r3 = a leftover
H3_REPLACE_INT(822E45A8, flag_match_update, {
    const uint32_t engine = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kTeams = 9, kGoalBytes = 316, kRoundEndCtfSides = 20;  // the last is the game's own name of a reason
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning))
        return isRunning;
    const auto Globals = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    // The places of the flags
    for (uint32_t i = 0; i < kTeams; ++i)
    {
        Call(ctx, base, areas_find_goals_of_flags, Globals() + 0xE18C + i * kGoalBytes);
        Call(ctx, base, areas_find_goals_of_flags, Globals() + 0xECA8 + i * kGoalBytes);
    }
    // The host notes which flags are away from their places (function 88 of the rules)
    if (!IsClient())
        CallMethod(ctx, base, engine, 352);
    uint32_t last = 0;
    for (uint32_t team = 0; team < kTeams; ++team)
    {
        const uint32_t flag = last = Call(ctx, base, engine_record_find, team);
        if (flag == 0)
            continue;
        // Function 82 of the rules: has it lain there for too long, or was a player of its team next to it for long enough?
        const uint32_t isDue = CallMethod(ctx, base, engine, 328, flag);
        last = Call(ctx, base, game_is_network_client);
        if (True(last))
            continue;
        // Or did it fall out of the level?
        last = Call(ctx, base, object_is_below_level, Load32(flag));
        if (!True(last) && !True(isDue))
            continue;
        // Tell everybody (function 85), except when it goes home because it was brought to its goal
        if (Load8(Globals() + 63428) == 0)
        {
            CallMethod(ctx, base, engine, 340, team, uint32_t(Load8(Globals() + 63429)));
            Store8(Globals() + 63429, 0);
        }
        else
            Store8(Globals() + 63428, 0);
        Call(ctx, base, flag_bring_home, Load32(flag));
        // Forget what was noted about it (function 83)
        last = CallMethod(ctx, base, engine, 332, team);
    }
    // With one flag, the round ends when nobody is left who attacks
    if (IsClient() || (Load16(Globals() + 63446) & 1) == 0)
        return last;
    const uint32_t attackers = Load32(Globals() + 63432);
    if (attackers >= 8)
        return attackers;
    const uint32_t hasPlayers = Call(ctx, base, team_is_active, attackers);
    return True(hasPlayers) ? hasPlayers : Call(ctx, base, round_end, kNone, 0u, kRoundEndCtfSides);
})

// Gives the player who was noted for a flag.
//   In:  r4 object: the flag
//   Out: r3 = the player, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822E47B8, flag_get_nearest_player, {
    const uint32_t object = ctx.r4.u32;
    const uint32_t data = Data(ctx, object);
    // Object +154 is what kind of thing it is; only weapons (bit 2) can be flags
    if ((ShiftBit(Signed8(Load8(data + 154))) & 4) == 0)
        return kNone;
    const uint32_t team = SignedShort(data + 390);
    if (int32_t(team) < 0)
        return kNone;
    if (int32_t(team) >= 9)
        return kNone;
    return Load32(((team + 0x3E04) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals));
})

// Does what is needed in a match with flags when a player was killed. There are medals for killing somebody who carries a flag, and for
// killing with a flag.
//   In:  r3 engine: the rules
//        r4 killer: who did it
//        r5 killerObject: the character that did it
//        r6 victim: who was killed
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill
//   Out: r3 = a leftover
H3_REPLACE_INT(822E4828, flag_match_player_killed, {
    const uint32_t engine = ctx.r3.u32, killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32;
    const uint32_t how = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t usual = Call(ctx, base, match_player_killed, engine, killer, 0u, victim, isBetrayal, how);
    if (killer == kNone)
        return usual;
    if (victim == kNone)
        return usual;
    if (True(isBetrayal))
        return usual;
    const uint32_t weaponOfType = Call(ctx, base, player_find_weapon_of_type, victim, 1u);
    // The victim had a flag
    if (weaponOfType != kNone && killer != victim)
    {
        const uint32_t team = Load32(TlsElement(ctx, kPlayers, killer, 880) + 312);
        Call(ctx, base, statistics_add, uint32_t(uint16_t(killer)), team, 17u, 1u);
        // Function 0 of the rules tells which kind of match it is; 1 are matches with flags
        const uint32_t isWanted = CallMethod(ctx, base, engine, 0, team, 17u);
        if (isWanted == 1)
        {
            Store32(frame.Address(0), 0);
            Call(ctx, base, give_medal, 52u, uint32_t(uint16_t(killer)), killer, victim, frame.Address(0));
        }
    }
    // The killer has a flag
    const uint32_t weaponOfType2 = Call(ctx, base, player_find_weapon_of_type, killer, 1u);
    if (weaponOfType2 == kNone)
        return weaponOfType2;
    const uint32_t isWanted2 = CallMethod(ctx, base, engine, 0, 1u);
    if (isWanted2 != 1)
        return isWanted2;
    Store32(frame.Address(0), 0);
    return Call(ctx, base, give_medal, 53u, uint32_t(uint16_t(killer)), killer, victim, frame.Address(0));
})

// Says which event is shown for a kill: number 40, "ctf_kill_carrier", if the victim carried a flag.
//   In:  r4 killer: who did it
//        r5 victim: who was killed
//        r6 isBetrayal: 1 if both are in the same team
//   Out: r3 = the number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822E4940, flag_get_kill_sound, {
    const uint32_t killer = ctx.r4.u32, victim = ctx.r5.u32, isBetrayal = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (killer != kNone && victim != kNone && !True(isBetrayal))
    {
        // Kind 1 of weapons are flags
        const uint32_t weaponOfType = Call(ctx, base, player_find_weapon_of_type, victim, 1u);
        if (weaponOfType != kNone)
            return 40;
    }
    return kNone;
})

// Makes a list of the places that matter in a match with flags, at most 16.
//   In:  r5 the list: {12, the place} for each
//        r6 countAt: how many there are
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E49A0, flag_collect_goals, {
    const uint32_t list = ctx.r5.u32, countAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kFlags = 9, kMost = 16, kIsFlagPlace = 12;
    const uint32_t placeAt = frame.Address(0);
    Store32(countAt, 0);
    for (uint32_t i = 0; i < kFlags; ++i)
    {
        // Where does this flag belong? kNone if it isn't in the match
        Store32(placeAt, kNone);
        const uint32_t isFound = Call(ctx, base, flag_get_by_place_in_list, i, placeAt);
        if (!True(isFound) || Load32(placeAt) == kNone)
            continue;
        const uint32_t count = Load32(countAt), entry = list + count * 8;
        Store32(entry, kIsFlagPlace);
        Store32(entry + 4, Load32(placeAt));
        Store32(countAt, count + 1);
        // The list is full
        if (count + 1 == kMost)
            return isFound;
    }
    return ctx.r3.u32;
})

// Compares the points of two teams, to sort them: the better one comes first.
//   In:  r4 one: the first team
//        r5 two: the second one
//   Out: r3 = less than 0 if the first one is better
H3_REPLACE_INT(822E4A30, flag_compare_teams, {
    const uint32_t one = ctx.r4.u32, two = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    if (!True(Call(ctx, base, team_is_active, one)) || !True(Call(ctx, base, team_is_active, two)))
        return 0;
    // 102 bytes for each team; the lowest bit is a mark, not a part of the number
    const auto Points = [&](uint32_t team)
    {
        return Load8(kKeepsStatistics) != 0 && team < 16 ? uint32_t(Load16(kTeamScores + team * 102)) >> 1 : kNone;
    };
    return Points(two) - Points(one);
})

// Gives a flag the color of its team.
//   In:  r4 object: the flag
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822E4B00, flag_set_color, {
    const uint32_t object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t team = SignedShort(Data(ctx, object) + 390);
    if (team == kNone)
        return ctx.r3.u32;
    // Without a team it gets the usual color
    const uint32_t color = int32_t(team) < 0 || int32_t(team) >= 8 ? kNone : team;
    Call(ctx, base, multiplayer_color_get, frame.Address(16), color);
    // Red, green and blue go into the first color of the object
    Store32(frame.Address(0), Load32(frame.Address(16)));
    const uint32_t blue = Load32(frame.Address(24));
    Store32(frame.Address(4), Load32(frame.Address(20)));
    Store32(frame.Address(8), blue);
    return Call(ctx, base, object_set_change_color, object, 0u, frame.Address(0));
})

// A player has taken a flag: notes it in the statistics the first time, stops the clocks, and sends the news to all players.
//   In:  r4 the flag
//        r5 unit: the player's body
//   Out: r3 = a leftover
H3_REPLACE_INT(822E4B98, flag_taken, {
    const uint32_t flag = ctx.r4.u32, unit = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kFlag = 1, kTeams = 8, kPlayerSize = 880, kWasTaken = 1;
    constexpr uint32_t kMarksHaveChanged = 1024, kPlacesHaveChanged = 256, kTimesHaveChanged = 512;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, flag);
    if (Load16(TagData(Load32(data)) + 1028) != kFlag)
        return ctx.r3.u32;
    // Whose flag is it? (Team 8: the one flag that belongs to nobody)
    const uint32_t team = SignedShort(data + 390), unitData = Data(ctx, unit), player = Load32(unitData + 380);
    if (team == kNone)
        return ctx.r3.u32;
    const auto Globals = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const auto TeamOf = [&](uint32_t of) { return Load32(TlsElement(ctx, kPlayers, of, kPlayerSize) + 312); };
    // Is it the first time since the flag was at home?
    const uint32_t marks = Globals() + 63540 + team;
    const bool isFirst = player != kNone && (Load8(marks) & kWasTaken) == 0;
    if (isFirst)
        Call(ctx, base, statistics_add, player & 0xFFFF, TeamOf(player), uint32_t(statistics::number::kCtfFlagGrabs), 1u);
    Store8(marks, Load8(marks) | kWasTaken);
    Call(ctx, base, engine_state_note_change, kMarksHaveChanged);
    // It is not at home any more
    Store32(Globals() + 63448 + team * 4, kNone);
    const uint32_t last = Call(ctx, base, engine_state_note_change, kPlacesHaveChanged);
    if (team > kTeams)
        return last;
    // Nor is it alone: its times begin again
    Store16(Globals() + 63484 + team * 2, kNone);
    Store16(Globals() + 63568 + team * 2, 0);
    const uint32_t lastNow = Call(ctx, base, engine_state_note_change, kTimesHaveChanged);
    if (Load32(unitData + 380) == kNone)
        return lastNow;
    // Tell everybody who has taken whose flag, and whether it was at its place
    const uint32_t news = frame.Address(0), taker = Load32(unitData + 380);
    return match_news::Send(ctx, base, news,
        { .kind = match_news::kFlags, .which = isFirst ? match_news::flags::kTaken : match_news::flags::kTakenAgain, .player = taker,
            .team = TeamOf(taker), .otherTeam = team != kTeams ? team : kNone });
})
