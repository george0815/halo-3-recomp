// Functions for matches with flags or bombs: putting them at their places, marks on the screen, news, and what is sent to other
// consoles.
//
// What such a match keeps in the state of the match (tls::kGameEngineGlobals), for 8 teams and as number 8 the flag that belongs to nobody:
//   +57740 the places where flags have to be brought, 316 bytes for each; +60584 the places where they stand
//   +63432 the team with the flag if only one has one, +63444 bit 0: the game itself moves a flag now
//   +63446 bit 0: only one team has a flag, bit 1: there is one flag, which belongs to nobody
//   +63484 for how many seconds each flag has been away (2 bytes each), +63540 bit 0: it is away (one byte each)
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/screen_marks.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208668, game_engine_get_round_index);
H3_GAME_FUNCTION(82208C38, player_add_points);
H3_GAME_FUNCTION(8220A158, game_engine_put_object_at_place);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(8220A3E8, game_engine_delete_goals);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82277930, game_mode_add_thing);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(82278198, teams_assign_to_roles);
H3_GAME_FUNCTION(82278490, team_get_next_active);
H3_GAME_FUNCTION(822E11E0, match_draw_player_marks);
H3_GAME_FUNCTION(822E1300, engine_make_player_mark);
H3_GAME_FUNCTION(822E1C00, match_player_may_pick_up);
H3_GAME_FUNCTION(822E5600, player_rides_with_flag_carrier);
H3_GAME_FUNCTION(822E5720, team_has_flag_carrier);
H3_GAME_FUNCTION(822E5D00, flag_choose_stand);
H3_GAME_FUNCTION(822E5DB0, flag_make);
H3_GAME_FUNCTION(822E5F20, flags_make_all);
H3_GAME_FUNCTION(822E6390, flag_side_event_send);
H3_GAME_FUNCTION(822E6450, flag_set_defending_team);
H3_GAME_FUNCTION(822E6C68, flag_fill_mark);
H3_GAME_FUNCTION(822E6D50, flag_player_is_near);
H3_GAME_FUNCTION(822E6E48, player_is_near_point);
H3_GAME_FUNCTION(822E70D0, match_areas_prepare);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace marks = h3::native::game::marks;  // what is where in a mark on the screen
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
    constexpr uint32_t kMatch = 100;  // the state of the match ("game engine globals")
}

// A player has lost a flag: starts the clocks that bring it back, and sends the news to all players.
//   In:  r3 engine: the kind of match
//        r4 the flag
//        r5 unit: the body of the player who had it
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E4D98, flag_dropped, {
    const uint32_t engine = ctx.r3.u32, flag = ctx.r4.u32, unit = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    const uint32_t data = Data(ctx, flag);
    // Weapon kind 1 is a flag
    if (Load16(TagData(Load32(data)) + 1028) != 1)
        return engine;
    const uint32_t team = SignedShort(data + 390);
    // +390 of a weapon says whose it is: one of 8 teams, or 8 = nobody's
    if (team > 8)
        return engine;
    const uint32_t unitData = Data(ctx, unit);
    // Two numbers for each flag begin again: for how many seconds it has been away (from +63484 on), and the ticks until the
    // next second (from +63568 on)
    Store16(((team + 0x7BFE) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
    Store16(((team + 0x7C28) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
    const uint32_t notified = Call(ctx, base, engine_state_note_change, 512u);
    // No news without a player, or when the game itself has just put the flag back (bit 0 of +63444)
    if (Load32(unitData + 380) == kNone)
        return notified;
    if ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444)) & 1) != 0)
        return notified;
    // Tell everybody who has lost it, and whose flag it is
    constexpr uint32_t kNobodys = 8;
    const uint32_t news = frame.Address(0), player = Load32(unitData + 380);
    return match_news::Send(ctx, base, news,
        { .kind = match_news::kFlags, .which = match_news::flags::kDropped, .player = player,
            .team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312), .otherTeam = team != kNobodys ? team : kNone });
})

// Says whether an enemy is close to a flag.
//   In:  r4 the flag
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822E4F10, flag_enemy_is_near, {
    const uint32_t flag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isNear = Call(ctx, base, flag_player_is_near, flag, 0u, 0u);
    if (True(isNear))
        return 1;
    return 0;
})

// Gives the team that has the flag in a match with one flag. On some maps it is always the first team that takes part.
//   In:  nothing
//   Out: r3 = the team
// (name unconfirmed)
H3_REPLACE_INT(822E53C0, flag_get_defending_team, {
    // Such a map always has the same team there: the first one that takes part (one bit for each team)
    if ((uint32_t(Load16(Load32(kScenario) + 2)) & 8) != 0)
    {
        const uint32_t teamsThere = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12);
        for (uint32_t team = 0; team < 8; ++team)
        {
            if ((ShiftBit(team) & teamsThere) != 0)
                return team;
        }
        return kNone;
    }
    return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 63432);
})

// Says whether a player may appear at a place that depends on the flag: some places are only for the time when the flag is at home,
// others only for the time when it is away.
//   In:  r3 engine: the kind of match (not used)
//        r4 the player
//        r5 place: the place {.., +12 bit 0: only while the flag is at home, bit 1: only while it is away}
//   Out: r3 = 1 if the player may appear there
// (name unconfirmed)
H3_REPLACE_INT(822E5438, flag_place_allows_player, {
    const uint32_t player = ctx.r4.u32, place = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t bits = Load32(place + 12);
    if ((bits & 1) == 0 && (bits & 2) == 0)
        return 1;
    // Which flag is meant: the only one (bit 0 of +63446: only one team has a flag), or that of the player's own team
    const uint32_t team = (uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) & 1) != 0 ? Load32(TlsSlot(ctx,
        kMatch) + 63432) : Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
    const uint32_t flag = Call(ctx, base, engine_record_find, Signed16(team));
    if (flag == 0)
        return 1;
    // One byte for each flag; bit 0 = it is away. Look whether that fits to the place
    const uint32_t state = Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63540);
    const uint32_t notState = ~state;
    if (((bits & 1) == 0 || (notState & 1) == 0) && ((bits & 2) == 0 || (notState & 1) != 0))
        return 1;
    return 0;
})

// Says whether a player may pick up a weapon. A flag may be picked up unless it belongs to the player's own team.
//   In:  r3 engine: the kind of match
//        r4 the player
//        r5 the weapon
//   Out: r3 = 1 if it is allowed
H3_REPLACE_INT(822E5520, flag_player_may_pick_up, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32, weapon = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, weapon);
    const uint32_t kind = SignedShort(TagData(Load32(data)) + 1028);
    uint32_t isAllowed = 1;
    // +1028 of the weapon's tag: 1 is a flag. For everything else the usual rules decide
    if (kind != 1)
        isAllowed = Call(ctx, base, match_player_may_pick_up, engine, player);
    if (!True(isAllowed))
        return isAllowed;
    if (player == kNone)
        return isAllowed;
    if (weapon == kNone)
        return isAllowed;
    const uint32_t teamOfFlag = SignedShort(data + 390);
    if (kind != 1)
        return isAllowed;
    if (teamOfFlag == kNone)
        return isAllowed;
    // Nobody's flag may be taken by everybody
    if (teamOfFlag == 8)
        return isAllowed;
    // Left is the flag of the player's own team: it can't be carried
    if (teamOfFlag != Load32(TlsElement(ctx, kPlayers, player, 880) + 312))
        return isAllowed;
    return 0;
})

// Says whether a player sits in the same vehicle as a player of the same team who carries a flag.
//   In:  r3 the player
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822E5600, player_rides_with_flag_carrier, {
    constexpr uint32_t kFlag = 1;  // a kind of weapon
    const uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t player = TlsElement(ctx, kPlayers, handle, 880), body = Load32(player + 40);
    if (body == kNone)
        return 0;
    // Goes up to the outermost object, which is the vehicle; +16 is what a thing sits in
    const auto Outermost = [&](uint32_t object) {
        for (uint32_t parent = Load32(Data(ctx, object) + 16); parent != kNone; parent = Load32(Data(ctx, object) + 16))
            object = parent;
        return object;
    };
    const uint32_t vehicle = Outermost(body);
    if (vehicle == body)
        return 0;

    // Is another player of the same team in the same vehicle, and has a flag in the hands? {the player's data, +4 the table, +8 the player, ..}
    const uint32_t search = frame.Address(0);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    uint32_t isWithFlag = 0;
    while (True(Call(ctx, base, iterator_next_skipping_unowned, search)))
    {
        const uint32_t other = Load32(search + 8);
        if (other == handle)
            continue;
        const uint32_t otherPlayer = Load32(search);
        if (Load32(otherPlayer + 312) != Load32(player + 312) || Call(ctx, base, player_find_weapon_of_type, other, kFlag) == kNone)
            continue;
        if (const uint32_t otherBody = Load32(otherPlayer + 40); otherBody != kNone && Outermost(otherBody) == vehicle)
            isWithFlag = 1;
    }
    return isWithFlag;
})

// Says whether anybody in a team carries a flag.
//   In:  r3 the team
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822E5720, team_has_flag_carrier, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    const uint32_t hasPlayer = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    if (!True(hasPlayer))
        return 0;
    // Look at all players of the team
    while (true)
    {
        if (Load32(Load32(frame.Address(0)) + 312) == team)
        {
            // Kind 1 is a flag
            const uint32_t weaponOfType = Call(ctx, base, player_find_weapon_of_type, Load32(frame.Address(8)), 1u);
            if (weaponOfType != kNone)
                return 1;
        }
        const uint32_t hasNext = Call(ctx, base, players_iterator_next_active, frame.Address(0));
        if (!True(hasNext))
            return 0;
    }
    return 0;
})

// Draws the marks of a match with flags on one player's screen: where to bring the flag, and where the flags are.
//   In:  r3 engine: the rules
//        r4 screen: which part of the screen, or kNone
//        r5 ownPlayer: the player whose view it is
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E57C8, flag_draw_marks, {
    // The places where a team has to bring flags, in the state of the match: 316 bytes for each team, with up to 3 places of 100 bytes
    // {.., +64 the middle, .., +96 the object that marks it} and their number at +300
    constexpr uint32_t kPlacesOfTeams = 0xE18C, kBytesOfTeam = 316, kPlaceSize = 100, kPlaceCount = 300;
    constexpr uint32_t kRuleBits = 63446;   // bit 0: the own flag has a mark even when it is at home
    constexpr uint32_t kFlagStates = 63540;  // a byte for each team; bit 0: its flag is away
    constexpr uint32_t kTeamCount = 8;
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, ownPlayer = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t mark = frame.Address(0);

    // The marks over the heads of the players are the same in all matches
    Call(ctx, base, match_draw_player_marks, engine, screen, ownPlayer);
    const uint32_t watcher = screen != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (screen + 46) * 4) : kNone;
    const uint32_t player = TlsElement(ctx, kPlayers, watcher, 880);
    // Does this player have the flag, or drive the one who has it?
    const bool isCarrier = True(Call(ctx, base, player_rides_with_flag_carrier, watcher))
        || Call(ctx, base, player_find_weapon_of_type, watcher, 1u) != kNone;

    // Somebody of the own team has a flag: mark the places where it has to go
    if (True(Call(ctx, base, team_has_flag_carrier, Load32(player + 312))) && True(Call(ctx, base, engine_round_counts)))
    {
        const uint32_t side = Call(ctx, base, team_get_role, Load32(player + 312));
        if (side != kTeamCount)
        {
            const uint32_t places = TlsSlot(ctx, tls::kGameEngineGlobals) + kPlacesOfTeams + side * kBytesOfTeam;
            for (uint32_t place = places; place != places + Load32(places + kPlaceCount) * kPlaceSize; place += kPlaceSize)
            {
                Store32(mark + marks::kObject, Load32(place + 96));
                Store32(mark + marks::kKind, marks::kThingOrPlace);
                Store32(mark + marks::kPicture, kNone);
                Store32(mark + marks::kWhose, isCarrier ? marks::kOwn : marks::kNobodys);
                Store32(mark + marks::kBits, 193);
                StoreFloat(mark + marks::kHowClear, Real(kOne));
                Store16(mark + marks::kLetters, 0);
                Copy(mark + marks::kPlace, place + 64, 12);
                marks::ShowMark(ctx, base, screen, mark);
            }
        }
    }

    // Every flag that nobody carries
    if (!True(Call(ctx, base, engine_round_counts)))
        return ctx.r3.u32;
    for (uint32_t team = 0; team < kTeamCount; ++team)
    {
        const uint32_t flag = Call(ctx, base, engine_record_find, team);
        if (flag == 0 || Load32(flag + 12) != kNone)
            continue;
        const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
        const uint32_t isEnemy = team != Load32(player + 312) ? 1 : 0;
        const uint32_t isAtHome = ~uint32_t(Load8(match + kFlagStates + team)) & 1;
        // The own one only when it is away, if the rules don't say something else
        if (isEnemy == 0 && isAtHome != 0 && (Load16(match + kRuleBits) & 1) == 0)
            continue;
        if (True(Call(ctx, base, flag_fill_mark, mark, Load32(flag), 1u, isEnemy, isAtHome)))
            marks::ShowMark(ctx, base, screen, mark);
    }
    return ctx.r3.u32;
})

// Makes the mark over a player's head. A player with a flag gets a special one that everybody sees.
//   In:  r3 engine: the kind of match
//        r4 screen: for whose screen
//        r5 the player
//        r6 lookedAt: this and the next are only handed on
//        r7 isPlain: (byte) 1 for a mark without a picture
//        r8 mark: the mark {.., +4 the picture, +8 the kind, .., +16 bits}
//   Out: r3 = 1 if there is a mark
H3_REPLACE_INT(822E5A48, flag_get_player_mark, {
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, player = ctx.r5.u32, lookedAt = ctx.r6.u32, isPlain = ctx.r7.u32, mark = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    // The usual mark first
    const uint32_t isShown = Call(ctx, base, engine_make_player_mark, engine, screen, player, lookedAt, isPlain, mark);
    if (!True(isShown))
        return isShown;
    const uint32_t weaponOfType = Call(ctx, base, player_find_weapon_of_type, player, 1u);
    if (weaponOfType == kNone)
        return isShown;
    const uint32_t picture = Load32(mark + 4);
    // Then change it: kind 6 is a flag, and bit 0 lets everybody see it
    Store32(mark + 8, 6);
    if (picture == kNone)
        Store32(mark + 4, 1);
    Store32(mark + 16, Load32(mark + 16) | 1);
    return isShown;
})

// When a new round of a match with one flag begins, the flag goes to the next team.
//   In:  r3 engine: the kind of match
//        r4 moment: what happens; only 1 matters: a round begins
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(822E5AD0, flag_change_sides, {
    const uint32_t engine = ctx.r3.u32, moment = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (moment != 1)
        return engine;
    const uint32_t team = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 63432);
    const uint32_t teamBehind = Call(ctx, base, team_get_next_active, team);
    // Nobody behind it: begin again with the first team that takes part
    if (teamBehind == kNone)
    {
        const uint32_t teams = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12);
        for (uint32_t firstTeam = 0; firstTeam < 8; ++firstTeam)
        {
            if ((ShiftBit(firstTeam) & teams) == 0)
                continue;
            const uint32_t newTeam = firstTeam == kNone && team != kNone ? team : firstTeam;
            const uint32_t isAllowed = Call(ctx, base, game_engine_get_round_index);
            // Not in the very first round (0)
            if (isAllowed == 0)
                return 0;
            return Call(ctx, base, flag_set_defending_team, newTeam);
        }
        // Nobody takes part: it stays with the same team
        const uint32_t newTeam2 = teamBehind == kNone && team != kNone ? team : teamBehind;
        const uint32_t isAllowed = Call(ctx, base, game_engine_get_round_index);
        if (isAllowed == 0)
            return 0;
        return Call(ctx, base, flag_set_defending_team, newTeam2);
    }
    const uint32_t isAllowed3 = Call(ctx, base, game_engine_get_round_index);
    if (isAllowed3 == 0)
        return 0;
    return Call(ctx, base, flag_set_defending_team, teamBehind);
})

// Says whether a number is 0.
//   In:  r4 the number
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822E5B78, number_is_zero, {
    const uint32_t number = ctx.r4.u32;
    if (number != 0)
        return 0;
    return 1;
})

// A player who carries a flag gets the special abilities from the settings, for example slower legs.
//   In:  r4 the player
//        r5 traits: where the abilities go
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E5B90, flag_get_carrier_traits, {
    const uint32_t player = ctx.r4.u32, traits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t weaponOfType = Call(ctx, base, player_find_weapon_of_type, player, 1u);
    if (weaponOfType == kNone)
        return weaponOfType;
    return Call(ctx, base, player_traits_copy, traits, Load32(kFlagRules) + 444, 0u);
})

// Looks for the places of a team's flag in the level: where it stands, and where flags have to be brought. Each kind is only searched once.
//   In:  r3 engine: the kind of match (not used)
//        r4 the team; 8 = the flag that belongs to nobody
//   Out: r3 = 1 if there is at least one place of either kind
// (name unconfirmed)
H3_REPLACE_INT(822E5BE8, flag_find_places, {
    const uint32_t team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Two lists for each of 9 flags, 316 bytes each: where it has to be brought (from +0xE18C on), and where it stands (from +0xECA8 on). +300 of
    // each says how many places there are
    const uint32_t flag = TlsSlot(ctx, tls::kGameEngineGlobals) + team * 316, goals = flag + 0xE18C, stands = flag + 0xECA8;
    const auto HasPlaces = [](uint32_t list) { return int32_t(Load32(list + 300)) > 0; };
    // 256 are the places where a flag stands, 1024 those where flags have to be brought. (They come into the other list than in
    // flag_begin_round_again. That doesn't matter here: it is only asked whether there are any)
    if (!HasPlaces(goals))
        Call(ctx, base, match_areas_prepare, goals, 0u, 256u, team);
    if (!HasPlaces(stands))
        Call(ctx, base, match_areas_prepare, stands, 0u, 1024u, team);
    return HasPlaces(stands) || HasPlaces(goals) ? 1 : 0;
})

// The answer of kinds of matches that have nothing special here.
//   In:  r5 isDone: gets 1
//   Out: r3 = always kNone
// (name unconfirmed)
H3_REPLACE_INT(822E5CF0, match_get_nothing_special, {
    const uint32_t isDone = ctx.r5.u32;
    Store8(isDone, 1);
    return kNone;
})

// Chooses by chance one of the places where a team's flag can stand.
//   In:  r3 the team; 8 = the flag that belongs to nobody
//        r4 position: where the position goes (three numbers)
//        r5 standAt: gets the address of the place's data, or 0 if that is not wanted
//   Out: r3 = 1 if there is a place
H3_REPLACE_INT(822E5D00, flag_choose_stand, {
    const uint32_t team = ctx.r3.u32, position = ctx.r4.u32, standAt = ctx.r5.u32;
    const uint32_t offset = team * 316;
    const uint32_t entry = TlsSlot(ctx, tls::kGameEngineGlobals) + offset;
    const uint32_t count = Load32(entry + 60884);
    if (int32_t(count) <= 0)
        return 0;
    // The game's own random numbers, so that all consoles draw the same. The upper 16 bits times the count, again the upper 16
    // bits: a number below the count
    const uint32_t newSeed = NextRandom(TlsSlot(ctx, tls::kRandomState));
    const uint32_t random = newSeed >> 16;
    const uint32_t drawn = random * Signed16(count);
    const uint32_t index = drawn >> 16;
    // 100 bytes for each place; the position is at +64
    const uint32_t standOffset = Signed16(index) * 100;
    const uint32_t stands = entry + 0xECA8;
    const uint32_t stand = standOffset + stands;
    const uint32_t y = Load32(stand + 68);
    const uint32_t z = Load32(stand + 72);
    Store32(position, Load32(stand + 64));
    Store32(position + 4, y);
    Store32(position + 8, z);
    if (standAt != 0)
        Store32(standAt, stand);
    return 1;
})

// Makes a team's flag at one of its places, and fixes it there.
//   In:  r3 the team; 8 = the flag that belongs to nobody
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E5DB0, flag_make, {
    constexpr uint32_t kResetCounters = 332, kGetWeaponTag = 320;  // functions of the kind of match
    constexpr uint32_t kNobodysPlaces = 8;                         // the ninth list of places
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 480);
    const uint32_t standAt = frame.Address(0), position = frame.Address(8), description = frame.Address(32);
    CallMethod(ctx, base, EngineOfMatch(ctx), kResetCounters, team);
    // The map names roles such as defender and attacker, not teams. Nobody's flag (bit 1 of +63446) has its own places
    const uint32_t role = Call(ctx, base, team_get_role, team);
    const bool isNobodys = (Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446) >> 1 & 1) != 0;
    const uint32_t hasPlace = Call(ctx, base, flag_choose_stand, isNobodys ? kNobodysPlaces : role, position, standAt);
    if (!True(hasPlace))
        return hasPlace;

    // The flag is a weapon
    Store16(frame.Address(372), 0);
    Store8(frame.Address(379), 0);
    const uint32_t weaponTag = CallMethod(ctx, base, EngineOfMatch(ctx), kGetWeaponTag, position, standAt, TlsSlot(ctx, tls::kGameEngineGlobals));
    Call(ctx, base, object_description_begin, description, weaponTag, kNone, 0u);
    Copy(description + 28, position, 12);
    const uint32_t flag = Call(ctx, base, object_new, description);
    if (flag != kNone)
        Call(ctx, base, game_mode_objects_attach, flag);
    // Fix it to the stand, both at the marker "spawn"
    Call(ctx, base, object_attach_to_marker, Load32(Load32(standAt) + 96), matches::kSpawn, flag, matches::kSpawn);
    const uint32_t answer = Call(ctx, base, object_changed, flag, 2048u);
    return flag != kNone ? Call(ctx, base, game_mode_add_thing, flag, Signed16(team)) : answer;
})

// Makes the flags of all teams that need one in this kind of match.
//   In:  nothing
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E5F20, flags_make_all, {
    GuestFrame frame(ctx, base, 48);
    uint32_t left = 0;
    // Eight teams, and the ninth is the flag that belongs to nobody
    for (uint32_t team = 0; team < 9; ++team)
    {
        const uint32_t rules = EngineOfMatch(ctx);
        // Function 86 of the kind of match says whether this team has one
        const uint32_t isNeeded = CallMethod(ctx, base, rules, 344, team);
        left = isNeeded;
        if (True(isNeeded))
            left = Call(ctx, base, flag_make, team);
    }
    return left;
})

// Puts a flag back at one of its places, and fixes it there.
//   In:  r3 the flag
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E61A8, flag_bring_home, {
    const uint32_t flag = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, flag);
    const uint32_t team = SignedShort(data + 390);
    if (team == kNone)
        return team;
    const uint32_t areaIndex = Call(ctx, base, team_get_role, team);
    const uint32_t area = ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) >> 1) & 1) != 0 ? 8 : areaIndex;
    const uint32_t hasPlace = Call(ctx, base, flag_choose_stand, area, frame.Address(8), frame.Address(0));
    // The map has no place for it
    if (!True(hasPlace))
        return hasPlace;
    // Take it out of the hands of whoever has it. Meanwhile bit 0 of +63444 is set, so that nobody hears that it was dropped
    if (Load32(data + 16) != kNone)
        Call(ctx, base, objects_detach, flag);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444, uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444)) | 1);
    Call(ctx, base, game_engine_put_object_at_place, flag, frame.Address(8));
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444, uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63444)) & ~1u);
    Call(ctx, base, object_attach_to_marker, Load32(Load32(frame.Address(0)) + 96), matches::kSpawn, flag, matches::kSpawn);
    return Call(ctx, base, object_changed, flag, 2048u);
})

// A player has brought a flag to its goal: the point, the medal, and the news to all players.
//   In:  r3 the player
//        r4 flagTeam: the flag's team, or kNone
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E62A8, flag_scored, {
    const uint32_t player = ctx.r3.u32, flagTeam = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // Number 15 of the statistics are the flags brought home, 51 is the medal for it
    const uint32_t isAdded = Call(ctx, base, player_add_points, player, 1u);
    if (True(isAdded))
    {
        Call(ctx, base, statistics_add, uint32_t(uint16_t(player)), Load32(TlsElement(ctx, kPlayers, player, 880) + 312), 15u, 1u);
        Store32(frame.Address(0), 0);
        Call(ctx, base, give_medal, 51u, uint32_t(uint16_t(player)), player, kNone, frame.Address(0));
    }
    // Tell everybody who has scored, and whose flag it was
    return match_news::Send(ctx, base, frame.Address(16),
        { .kind = match_news::kFlags, .which = match_news::flags::kCaptured, .player = player,
            .team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312), .otherTeam = flagTeam });
})

// With one flag, tells a player (or all) whether to attack or to defend.
//   In:  r3 the player, or kNone for all
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E6390, flag_side_event_send, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return player;
    // Only if just one team has a flag (bit 0 of +63446)
    if ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) & 1) == 0)
        return player;
    // Which team has the flag now, so that the others know that they attack
    const uint32_t withFlag = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 63432);
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kFlags, .which = match_news::flags::kNewDefenders, .listener = player, .team = withFlag });
})

// Gives the flag to another team, and makes the flags again.
//   In:  r3 the team
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E6450, flag_set_defending_team, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Only the host moves things; the others hear of it (bit 64: the team at +63432)
    if (!(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
        Call(ctx, base, game_engine_delete_goals);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 63432, team);
    const uint32_t notified = Call(ctx, base, engine_state_note_change, 64u);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return notified;
    Call(ctx, base, teams_assign_to_roles);
    Call(ctx, base, flag_side_event_send, kNone);
    return Call(ctx, base, flags_make_all);
})

// Prepares the places of the flags again, and lets the rules do the rest.
//   In:  r3 engine: the kind of match
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(822E64E8, flag_begin_round_again, {
    const uint32_t engine = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // 316 bytes for each of 9 flags: 8 teams and nobody's. First the places where flags have to be brought (1024), then those
    // where a flag stands (256)
    for (uint32_t index = 0; index < 9; ++index)
    {
        const uint32_t offset = index * 316;
        Call(ctx, base, match_areas_prepare, TlsSlot(ctx, tls::kGameEngineGlobals) + offset + 0xE18C, 0u, 1024u, index);
        Call(ctx, base, match_areas_prepare, TlsSlot(ctx, tls::kGameEngineGlobals) + offset + 0xECA8, 0u, 256u, index);
    }
    return CallMethod(ctx, base, engine, 352);
})

// With one flag, finds out which team has it in this round: every round it goes to the next team.
//   In:  r3 engine: the kind of match (not used)
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E6580, flag_choose_side_for_round, {
    const uint32_t engine = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t left = engine;
    if ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) & 1) == 0)
        return left;
    // Only with one flag (bit 0 of +63446), and not in the first round
    const uint32_t round = SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 57610);
    if (int32_t(round) <= 0)
        return left;
    const uint32_t teams = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12);
    uint32_t first = kNone;
    for (uint32_t team = 0; team < 8; ++team)
    {
        // Begin with the first team that takes part
        if ((ShiftBit(team) & teams) != 0)
        {
            first = team;
            break;
        }
    }
    uint32_t now = first;
    // One step for each round that was played
    for (uint32_t i = 0; i < round; ++i)
    {
        const uint32_t next = Call(ctx, base, team_get_next_active, now);
        now = next;
        if (next == kNone)
            now = Call(ctx, base, team_get_next_active, next);
    }
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 63432, now);
    return Call(ctx, base, engine_state_note_change, 64u);
})

// Fills in the state of a match with flags as it is before anything was sent over the network.
//   In:  r3 engine: the kind of match
//        r5 state: the state (176 bytes): +44 the team with the flag, +52 the 9 times beside a flag, +88 the 9 times that a flag was away (2
//        bytes each), +136 nine more numbers
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E6658, flag_match_state_clear, {
    const uint32_t engine = ctx.r3.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 176u);
    // Function 62 of the kind of match fills in what all kinds have
    const uint32_t usual = CallMethod(ctx, base, engine, 248, state);
    const uint32_t teams = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12);
    uint32_t firstTeam = kNone;
    for (uint32_t team = 0; team < 8; ++team)
    {
        if ((ShiftBit(team) & teams) != 0)
        {
            firstTeam = team;
            break;
        }
    }
    // The first team that takes part has the flag; "none" for all nine flags
    Store32(state + 44, firstTeam);
    Store32(state + 88, kNone);
    Store32(state + 92, kNone);
    Store32(state + 96, kNone);
    Store32(state + 100, kNone);
    Store16(state + 104, kNone);
    FillWords(state + 52, kNone, 9);
    FillWords(state + 136, kNone, 9);
    return usual;
})

// Compares a match for flags with what the other consoles were told about it last, and notes what is different, so that they can be told.
//   In:  r3 engine: the kind of match
//        r4 partsAt: which parts to look at, one bit each (see kParts below); gets the parts that are different
//        r6 told: what the others know {.., +44 who attacks, .., +52, +88, +124 three lists about the flags, +172 extra time}; it is
//           brought up to date here
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E6748, flag_match_state_collect, {
    enum : uint32_t { kUsualParts = 0x3F, kAttackers = 0x40, kTimeNear = 0x100, kTimeAway = 0x200, kIsAtHome = 0x400, kExtraTime = 0x800 };  // kParts
    constexpr uint32_t kFlags = 9;             // one for each of the 8 teams, and one that belongs to nobody
    constexpr uint32_t kCollectUsual = 252;    // place in the engine's list of functions
    const uint32_t engine = ctx.r3.u32, partsAt = ctx.r4.u32, told = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t left = engine, different = 0;

    // The first six parts are the same in every kind of match, and have a function of their own
    if (const uint32_t usual = Load32(partsAt) & kUsualParts; usual != 0)
    {
        Store32(frame.Address(0), 0);
        left = CallMethod(ctx, base, engine, kCollectUsual, usual, frame.Address(0), told, 0u);
        different = Load32(frame.Address(0));
    }

    // The others: compare number by number, and take over what is new
    const auto Read = [&](uint32_t at, uint32_t size) { return size == 4 ? Load32(at) : size == 2 ? uint32_t(Load16(at)) : uint32_t(Load8(at)); };
    const auto Compare = [&](uint32_t part, uint32_t toldAt, uint32_t inMatch, uint32_t count, uint32_t size) {
        if ((Load32(partsAt) & part) == 0)
            return;
        const uint32_t nowAt = TlsSlot(ctx, tls::kGameEngineGlobals) + inMatch;
        for (uint32_t at = 0; at < count * size; at += size)
        {
            const uint32_t now = Read(nowAt + at, size);
            if (Read(toldAt + at, size) == now)
                continue;
            if (size == 4)
                Store32(toldAt + at, now);
            else if (size == 2)
                Store16(toldAt + at, now);
            else
                Store8(toldAt + at, now);
            different |= part;
        }
    };
    Compare(kAttackers, told + 44, 63432, 1, 4);         // which team attacks
    Compare(kTimeAway, told + 88, 63484, kFlags, 2);     // how long each flag has been away
    Compare(kTimeNear, told + 52, 63448, kFlags, 4);     // how long a player has stood next to it
    Compare(kIsAtHome, told + 124, 63540, kFlags, 1);    // whether it is at home
    Compare(kExtraTime, told + 172, 63444, 1, 2);        // whether extra time runs (see round_get_ticks_left, 822E4F58)
    Store32(partsAt, different);
    return left;
})

// Takes over the state of a match with flags that another console has sent.
//   In:  r3 engine: the rules
//        r4 changes: one bit for each part that was sent
//        r6 the state
//   Out: r3 = 1 if all went well
H3_REPLACE_INT(822E6958, flag_match_state_apply, {
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    constexpr uint32_t kUsualParts = 0x3F, kTakeUsualParts = 256;  // parts that all kinds of matches have, and the function that takes them over
    constexpr uint32_t kTeams = 9, kAttackers = 63432, kBits = 63444;                 // in the state of the match; the ninth team is for "nobody"
    constexpr uint32_t kStoodNextTo = 0xF7D8, kAwayFor = 0xF7FC, kIsAtHome = 0xF834;  // one entry for each team
    GuestFrame frame(ctx, base, 32);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    bool isFine = true;
    if ((changes & kUsualParts) != 0)
        isFine = True(CallMethod(ctx, base, engine, kTakeUsualParts, changes & kUsualParts, state));
    // Which team attacks
    if ((changes & 0x40) != 0 && Load32(Match() + kAttackers) != Load32(state + 44))
        Call(ctx, base, flag_set_defending_team, Load32(state + 44));
    // How long each flag has been away, how long a player has stood next to it, and whether it is at home
    if ((changes & 0x200) != 0)
        CopyBytes(Match() + kAwayFor, state + 88, kTeams * 2);
    if ((changes & 0x100) != 0)
        Copy(Match() + kStoodNextTo, state + 52, kTeams * 4);
    if ((changes & 0x400) != 0)
        CopyBytes(Match() + kIsAtHome, state + 124, kTeams);
    if ((changes & 0x800) != 0)
        Store16(Match() + kBits, Load16(state + 172));
    return isFine ? 1 : 0;
})

// Gives the flag of the team at a certain place of the score list.
//   In:  r3 index: the place in the list, 0 to 8
//        r4 flagAt: gets the flag, or kNone
//   Out: r3 = 1 if the flag is away from home
H3_REPLACE_INT(822E6AD8, flag_get_by_place_in_list, {
    const uint32_t index = ctx.r3.u32, flagAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(flagAt, kNone);
    // The order of the list is at +16 of the match, 2 bytes for each place
    const uint32_t team = SignedShort(((index + 8) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals));
    if (index > 8)
        return 0;
    const uint32_t flag = Call(ctx, base, engine_record_find, team);
    if (flag != 0)
    {
        Store32(flagAt, Load32(flag));
        return uint32_t(Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + team + 63540)) & 1;
    }
    return 0;
})

// Says whether a team has a flag of its own under the present settings.
//   In:  r4 the team; 8 = the flag that belongs to nobody
//   Out: r3 = 1 if it has one
H3_REPLACE_INT(822E6B68, flag_team_needs_flag, {
    const uint32_t team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (team <= 7)
    {
        const uint32_t bits = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446);
        // Only a flag that belongs to nobody
        if (((bits >> 1) & 1) != 0)
            return 0;
        const uint32_t isPlaying = Call(ctx, base, team_is_active, team);
        if (!True(isPlaying))
            return 0;
        // Only one flag: the attackers' team
        if ((bits & 1) != 0)
            return ((Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 63432) - team) == 0 ? 1u : 0u);
        return 1;
    }
    if (team == 8)
        return (uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) >> 1) & 1;
    return 0;
})

// Fills in the mark that is drawn over a flag.
//   In:  r3 mark: the mark {the object, +4 kind, +8 picture, +12 color, +16 bits, +20 how clear, .., +32 position}
//        r4 the flag
//        r5 isFlag: 1 for a flag, 0 for something else
//        r6 isEnemy: 1 if it belongs to another team
//        r7 isAtHome: 1 if it is at its place
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(822E6C68, flag_fill_mark, {
    const uint32_t mark = ctx.r3.u32, flag = ctx.r4.u32, isFlag = ctx.r5.u32, isEnemy = ctx.r6.u32, isAtHome = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // The numbers and names of what stands where are in game/screen_marks.h
    Store32(mark, flag);
    Store32(mark + 16, 193);
    Store32(mark + 4, 2);
    // Pictures 5 and 6; colors 0 and 1 for the own one (away or at home), 2 for that of others
    Store32(mark + 8, (uint32_t(uint8_t(isFlag)) != 0 ? 1u : 0u) + 5);
    uint32_t color = 2;
    if (!True(isEnemy))
        color = (uint32_t(uint8_t(isAtHome)) != 0 ? 1u : 0u);
    Store32(mark + 12, color);
    StoreFloat(mark + 20, Real(kOne));
    Store16(mark + 24, 0);
    const uint32_t data = Data(ctx, flag);
    // +353: somebody carries it (+364). Then the mark is over their head, otherwise where the thing lies
    if (Load8(data + 353) != 0)
    {
        const uint32_t position = mark + 32;
        Call(ctx, base, object_get_head_position, Load32(data + 364), position);
        return 1;
    }
    Store32(mark + 32, Load32(data + 32));
    Store32(mark + 36, Load32(data + 36));
    Store32(mark + 40, Load32(data + 40));
    return 1;
})

// Looks for a living player near a flag: one of the flag's own side, or one of the other sides.
//   In:  r3 flag: the object
//        r5 ownSide: 1: players of the flag's side; 0: all others
//        f1 distance: how near
//   Out: r3 = 1 if there is one, else 0
H3_REPLACE_INT(822E6D50, flag_player_is_near, {
    constexpr uint32_t kNobodysFlag = 8;
    const uint32_t flag = ctx.r3.u32;
    const bool ownSide = True(ctx.r5.u32);
    const double distance = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t flagSide = SignedShort(Data(ctx, flag) + 390);
    if (flagSide == kNone)
        return 0;
    const uint32_t side = flagSide != kNobodysFlag ? flagSide : kNone;
    const uint32_t place = frame.Address(0), search = frame.Address(16);  // {the player, the table, the handle, the number}
    Call(ctx, base, object_get_origin, flag, place);
    // Look at one player after the other
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, iterator_next_skipping_unowned, search)))
    {
        if ((Load32(Load32(search) + 312) == side) != ownSide)
            continue;
        ctx.f1.f64 = Single(distance * distance);
        if (True(Call(ctx, base, player_is_near_point, Load32(search + 8), place)))
            return 1;
    }
    return 0;
})
