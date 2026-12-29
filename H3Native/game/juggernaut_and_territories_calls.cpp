// More functions for matches of juggernaut (one strong player against all others) and territories (teams take areas and hold them), and
// the first ones of infection.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/match_statistics_layout.h"
#include "game/next_goal.h"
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

H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208668, game_engine_get_round_index);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82277930, game_mode_add_thing);
H3_GAME_FUNCTION(82277A28, engine_forget_goal_object);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(82278198, teams_assign_to_roles);
H3_GAME_FUNCTION(82278490, team_get_next_active);
H3_GAME_FUNCTION(8229B5E8, points_add_to_player);
H3_GAME_FUNCTION(8229B748, points_add_to_team);
H3_GAME_FUNCTION(822E11E0, match_draw_player_marks);
H3_GAME_FUNCTION(822E1300, engine_make_player_mark);
H3_GAME_FUNCTION(822E1C60, match_player_killed);
H3_GAME_FUNCTION(822EEE10, juggernaut_set);
H3_GAME_FUNCTION(822EEF98, juggernaut_announce);
H3_GAME_FUNCTION(822EF068, player_is_juggernaut);
H3_GAME_FUNCTION(822EF0B8, juggernaut_move_goal);
H3_GAME_FUNCTION(822EF208, juggernaut_choose_next_goal);
H3_GAME_FUNCTION(822EF358, juggernaut_find_active_goal);
H3_GAME_FUNCTION(822EF3D8, juggernaut_clear_goals);
H3_GAME_FUNCTION(822EF510, areas_find_goals_of_juggernaut);
H3_GAME_FUNCTION(822F1108, territory_update);
H3_GAME_FUNCTION(822F14A8, territories_update_last_attack);
H3_GAME_FUNCTION(822F1C40, territory_get_blink);
H3_GAME_FUNCTION(822F1D00, territory_create_flag);
H3_GAME_FUNCTION(822F1E30, territory_color_flag);
H3_GAME_FUNCTION(822F1EE8, territory_add_statistic);
H3_GAME_FUNCTION(822F1F68, territories_prepare);
H3_GAME_FUNCTION(822F2048, areas_find_territories);
H3_GAME_FUNCTION(822F3E48, player_is_zombie);
H3_GAME_FUNCTION(822FE928, game_area_switch);
H3_GAME_FUNCTION(822FE9B8, game_area_is_on);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231C6F8, object_set_change_color);
H3_GAME_FUNCTION(82351E38, player_is_in_area);
H3_GAME_FUNCTION(8239D880, multiplayer_color_get);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9A60, game_rules_note_change);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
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

    // Places in the game's memory
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25 (how visible the mark of a closed territory is)
    constexpr uint32_t kNoTurnX = 0x8203ACA0;  // 1 (the four numbers of a turn that turns nothing)
    constexpr uint32_t kNoTurnY = 0x8203ACA4;  // 0.5
    constexpr uint32_t kNoTurnZ = 0x8203ACA8;  // 0.5
    constexpr uint32_t kNoTurnW = 0x8203ACAC;  // 0.5
    constexpr uint32_t kInfectionRules = 0x828C43D8;  // the settings of infection
}

// Sets the number of a player's kills as the juggernaut back to 0.
//   In:  r4 the player
//   Out: r3 = as it came
H3_REPLACE_INT(822EE290, juggernaut_forget_kills, {
    const uint32_t player = ctx.r4.u32;
    Store32(((uint32_t(uint16_t(player)) + 0x3996) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
    return ctx.r3.u32;
})

// A player has got another handle: if the player was the juggernaut, the new handle is the juggernaut.
//   In:  r3 leftover: only returned if the player wasn't the juggernaut
//        r4 oldPlayer: the player so far
//        r5 newPlayer: the player from now on
H3_REPLACE_INT(822EE2B8, juggernaut_replace_player, {
    const uint32_t leftover = ctx.r3.u32, oldPlayer = ctx.r4.u32, newPlayer = ctx.r5.u32;
    if (oldPlayer != Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740))
        return leftover;
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740, newPlayer);
    // 64: who the juggernaut is. The other consoles must hear of it
    return Call(ctx, base, engine_state_note_change, 64u);
})

// Does nothing.
H3_REPLACE_INT(822EE2E4, unused_function_822ee2e4, {
    return ctx.r3.u32;
})

// Puts a mark on the screen where the goal of the juggernaut is.
//   In:  r3 engine: the rules
//        r4 screen: which part of the screen, or kNone
//        r5 ownPlayer: the player whose view it is
//   Out: r3 = a leftover
H3_REPLACE_INT(822EE2E8, juggernaut_draw_goal_mark, {
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, ownPlayer = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t mark = frame.Address(0);
    // First the marks over the players, as in every kind of match
    Call(ctx, base, match_draw_player_marks, engine, screen, ownPlayer);
    // Without a goal that is switched on there is no mark, and between two rounds there is none either
    const uint32_t goal = Call(ctx, base, juggernaut_find_active_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198);
    if (goal == 0 || !True(Call(ctx, base, engine_round_counts)))
        return ctx.r3.u32;
    // Which player looks at this screen? (The controllers' players are in a list that begins at +184)
    const uint32_t player = screen != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (screen + 46) * 4) : kNone;
    Store32(mark + marks::kBits, 1);
    Store16(mark + marks::kLetters, 0);
    Store32(mark + marks::kKind, marks::kThingOrPlace);
    Store32(mark + marks::kPicture, marks::kGoal);
    const bool isJuggernaut = True(Call(ctx, base, player_is_juggernaut, player));
    Store32(mark + marks::kObject, 0);
    StoreFloat(mark + marks::kHowClear, Real(kOne));
    // Only the juggernaut has to go there
    Store32(mark + marks::kWhose, isJuggernaut ? marks::kOwn : marks::kNobodys);
    Copy(mark + marks::kPlace, goal + 64, 12);  // the middle of the goal
    marks::ShowMark(ctx, base, screen, mark);
    return ctx.r3.u32;
})

// Makes the mark over a player's head. The living juggernaut gets a special one.
//   In:  r3 engine: the rules
//        r4 screen: the controller
//        r5 the player
//        r6 lookedAt: the player whom they aim at, or kNone
//        r7 isPlain: (byte) 1 for a mark without a picture
//        r8 mark: the mark {.., +4 the picture, +8 the kind, .., +16 bits}
//   Out: r3 = 1 if there is a mark
H3_REPLACE_INT(822EE3F8, juggernaut_get_player_mark, {
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, player = ctx.r5.u32, lookedAt = ctx.r6.u32, isPlain = ctx.r7.u32, mark = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all kinds of games do
    const uint32_t isShown = Call(ctx, base, engine_make_player_mark, engine, screen, player, lookedAt, isPlain, mark);
    if (!True(isShown))
        return isShown;
    const uint32_t isJuggernaut = Call(ctx, base, player_is_juggernaut, player);
    // +40 is the body: a dead juggernaut gets the usual mark
    if (!True(isJuggernaut) || Load32(TlsElement(ctx, kPlayers, player, 880) + 40) == kNone)
        return isShown;
    const uint32_t picture = Load32(mark + 4);
    Store32(mark + 8, 3);
    // A picture that is there already (such as "speaks") stays
    if (picture == kNone)
        Store32(mark + 4, 1);
    Store32(mark + 16, Load32(mark + 16) | 1);
    return isShown;
})

// Notes for a player's screen that this player is the juggernaut.
//   In:  r4 the player
//        r5 display: what is shown: +420 the bits
//   Out: r3 = a leftover
H3_REPLACE_INT(822EE4A8, juggernaut_fill_player_display, {
    const uint32_t player = ctx.r4.u32, display = ctx.r5.u32;
    if (player == kNone || player != Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740)
        || Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748) != 0)
        return ctx.r3.u32;
    Store32(display + 420, Load32(display + 420) | 1);
    return ctx.r3.u32;
})

// Checks that the juggernaut is still in the match. If not, there is no juggernaut any more.
//   In:  r3 leftover: only returned if there is no juggernaut
//   Out: r3 = a leftover
H3_REPLACE_INT(822EE9C0, juggernaut_check, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Nobody is the juggernaut: nothing to check
    const uint32_t juggernautAt = TlsSlot(ctx, tls::kGameEngineGlobals) + 57740;
    if (Load32(juggernautAt) == kNone)
        return leftover;
    // A search through all players that take part {.., +4 the table, +8 the player, +12 where in the table}: is it one of them?
    const uint32_t player = frame.Address(8);
    BeginTableSearch(frame.Address(4), TlsSlot(ctx, kPlayers));
    uint32_t isThere = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    for (; True(isThere); isThere = Call(ctx, base, players_iterator_next_active, frame.Address(0)))
        if (Load32(player) == Load32(juggernautAt))
            return isThere;
    // (Asked again, because the search could have changed it)
    if (Load32(juggernautAt) == kNone)
        return isThere;
    Store32(juggernautAt, kNone);
    return Call(ctx, base, engine_state_note_change, 64u);
})

// Fills in the state of a match of juggernaut as it is before anything was sent over the network.
//   In:  r3 engine: the rules
//        r5 state: the state (48 bytes) {44 bytes like in every kind of match, +44 the juggernaut, +46 the seconds until the start, +47 the goal
//        is reached}
//        r6 to r9: only handed on
//   Out: r3 = what the usual part leaves
H3_REPLACE_INT(822EEA78, juggernaut_state_clear, {
    const uint32_t engine = ctx.r3.u32, state = ctx.r5.u32, leftoverFourth = ctx.r6.u32, leftoverFifth = ctx.r7.u32, leftoverSixth = ctx.r8.u32;
    const uint32_t leftoverSeventh = ctx.r9.u32;
    Store8(state + 46, 0);
    Store8(state + 47, 0);
    Store16(state + 44, kNone);
    // The usual part (the function at +248) clears the first 44 bytes
    return CallMethod(ctx, base, engine, 248, state, state, leftoverFourth, leftoverFifth, leftoverSixth, leftoverSeventh, kNone);
})

// Compares a match of juggernaut with the state that was last sent to the other consoles, and copies what has changed.
//   In:  r3 engine: the rules
//        r4 changesAt: one bit for each part: which ones to look at; gets those that have changed
//        r6 state: the state that was sent
//   Out: r3 = a leftover
H3_REPLACE_INT(822EEAA0, juggernaut_state_collect, {
    const uint32_t engine = ctx.r3.u32, changesAt = ctx.r4.u32, state = ctx.r6.u32;
    enum Part : uint32_t
    {
        kUsualParts = 0x3F,
        kJuggernaut = 0x40,
        kSecondsLeft = 0x80,
        kIsReached = 0x100
    };
    GuestFrame frame(ctx, base, 32);
    const uint32_t changesSoFar = frame.Address(0), usual = Load32(changesAt) & kUsualParts;
    Store32(changesSoFar, 0);
    // The first six parts are the same in every kind of match
    const uint32_t leftover = usual != 0 ? CallMethod(ctx, base, engine, 252, usual, changesSoFar) : engine;
    uint32_t changes = Load32(changesSoFar);
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    const auto IsWanted = [&](uint32_t part) { return (Load32(changesAt) & part) != 0; };
    // Who the juggernaut is. Only the place in the table is sent. (It is compared with its sign, so nobody, 0xFFFF, always counts as a change)
    const uint32_t juggernaut = Load32(match + 57740) & 0xFFFF;
    if (IsWanted(kJuggernaut) && SignedShort(state + 44) != juggernaut)
    {
        Store16(state + 44, juggernaut);
        changes |= kJuggernaut;
        Store32(changesSoFar, changes);
    }
    // The seconds until the juggernaut can start
    if (IsWanted(kSecondsLeft) && Load8(state + 46) != SignedShort(match + 57744))
    {
        Store8(state + 46, Load16(match + 57744));
        changes |= kSecondsLeft;
        Store32(changesSoFar, changes);
    }
    // Whether the goal has been reached
    const uint32_t isReached = Load8(match + 57746);
    if (IsWanted(kIsReached) && Load8(state + 47) != isReached)
    {
        Store8(state + 47, isReached);
        changes |= kIsReached;
    }
    Store32(changesAt, changes);
    return leftover;
})

// Takes over the state of a match of juggernaut that another console has sent.
//   In:  r3 engine: the rules
//        r4 changes: one bit for each part that was sent
//        r6 state: the state {44 bytes like in every kind of match, +44 the juggernaut, +46 the seconds until the start, +47 the goal is reached}
//   Out: r3 = 1 if all went well
H3_REPLACE_INT(822EEBD8, juggernaut_state_apply, {
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t isFine = 1;
    // The first six parts are the same in every kind of match (the function at +256)
    if ((changes & 0x3F) != 0)
    {
        const uint32_t result = CallMethod(ctx, base, engine, 256, changes & 0x3F, state);
        isFine = (uint32_t(uint8_t(result)) != 0 ? 1u : 0u);
    }
    // Who the juggernaut is: only the number was sent, so make a handle from it
    if ((changes & 0x40) != 0)
    {
        const uint32_t place = SignedShort(state + 44);
        const uint32_t juggernaut = place != kNone
            ? std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * place + Load32(TlsSlot(ctx, kPlayers) + 68))),
            16) | place : kNone;
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740, juggernaut);
    }
    // The seconds until the start; count them in steps of the game
    if ((changes & 0x80) != 0)
    {
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57744, Load8(state + 46));
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, SignedShort(TlsSlot(ctx, kGameTime) + 4) * SignedShort(TlsSlot(ctx,
            tls::kGameEngineGlobals) + 57744));
    }
    // Whether the goal has been reached
    if ((changes & 0x100) == 0)
        return isFine;
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 57746, Load8(state + 47));
    return isFine;
})

// Makes one of the players the juggernaut, by chance, but not the one who is it now.
//   Out: r3 = a leftover
H3_REPLACE_INT(822EED20, juggernaut_choose_by_chance, {
    GuestFrame frame(ctx, base, 128);
    const uint32_t juggernautAt = TlsSlot(ctx, tls::kGameEngineGlobals) + 57740;
    // A search through all players that take part {.., +4 the table, +8 the player, +12 where in the table}
    BeginTableSearch(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Make a list of all other players: +16 how many, +20 the players
    const uint32_t countAt = frame.Address(16), others = frame.Address(20);
    Store32(countAt, 0);
    uint32_t isThere = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    for (; True(isThere); isThere = Call(ctx, base, players_iterator_next_active, frame.Address(0)))
    {
        const uint32_t player = Load32(frame.Address(8)), count = Load32(countAt);
        if (player != Load32(juggernautAt) && player != kNone)
        {
            Store32(countAt, count + 1);
            Store32(others + count * 4, player);
        }
    }
    const uint32_t count = Load32(countAt);
    if (int32_t(count) <= 0)
        return isThere;
    // Take one of them, with the next random number of the game's own row, which is the same each time a film is played
    const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
    return Call(ctx, base, juggernaut_set, Load32(others + Signed16((random * Signed16(count)) >> 16) * 4));
})

// Makes a player the juggernaut. The settings can say that some seconds must pass before it starts.
//   In:  r3 the player, or kNone for nobody
//   Out: r3 = a leftover
H3_REPLACE_INT(822EEE10, juggernaut_set, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (player == Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740))
        return player;
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740, player);
    if (player != kNone)
    {
        // +447 is the "juggernaut delay" of the settings, in seconds
        const uint32_t waitSeconds = Load8(Load32(kJuggernautRules) + 447);
        if (waitSeconds != 0)
        {
            Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, SignedShort(TlsSlot(ctx, kGameTime) + 4) * waitSeconds);
            Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57744, Load8(Load32(kJuggernautRules) + 447));
            Call(ctx, base, engine_state_note_change, 128u);
            return Call(ctx, base, engine_state_note_change, 64u);
        }
        // No delay: it starts at once
        Call(ctx, base, juggernaut_announce, player);
    }
    return Call(ctx, base, engine_state_note_change, 64u);
})

// Counts down the time until a new juggernaut starts. When it is over, everybody is told.
//   In:  r3 leftover: only returned if nothing changes
//   Out: r3 = a leftover
H3_REPLACE_INT(822EEEB8, juggernaut_count_down, {
    const uint32_t leftover = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // +57748 the ticks until the start, +57744 the same in seconds
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748)) <= 0)
        return leftover;
    const uint32_t secondsBefore = SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 57744);
    const uint32_t stepsLeft = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748);
    const uint32_t stepsLeftNow = stepsLeft - 1;
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, stepsLeftNow);
    const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
    // How many full seconds are left?
    ctx.f1.f64 = Single(secondsPerTick * ToReal(stepsLeftNow));
    Call(ctx, base, game_ceil);
    const double rounded = ctx.f1.f64;
    // The game's own way of rounding: half is added, and then the fraction is cut off
    const double half = Real(kHalf);
    const double roundedSingle = Single(rounded);
    const double withHalf = Single(roundedSingle + half);
    const uint32_t seconds = ToWhole(withHalf);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57744, seconds);
    uint32_t left = leftover;
    // The others only have to know the seconds
    if (Signed16(seconds) != secondsBefore)
        left = Call(ctx, base, engine_state_note_change, 128u);
    if (Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748) != 0)
        return left;
    return Call(ctx, base, juggernaut_announce, Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740));
})

// Tells everybody that there is a new juggernaut, and moves the goal if the settings say so.
//   In:  r3 player: the juggernaut, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(822EEF98, juggernaut_announce, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (True(isRunning))
    {
        // Nobody any more: only the goal starts anew. (+57746: the juggernaut has reached it)
        if (player == kNone)
        {
            Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 57746, 0);
            return Call(ctx, base, engine_state_note_change, 256u);
        }
        // +439 is when the goal moves: 10 with each new juggernaut, 9 when it was reached, 1 to 8 after some time, 0 never
        if (Load8(Load32(kJuggernautRules) + 439) == 10)
            Call(ctx, base, juggernaut_move_goal, 1u);
    }
    if (player != kNone)
    {
        // Tell everybody who is the juggernaut now
        match_news::Send(ctx, base, frame.Address(0),
            { .kind = match_news::kJuggernaut, .which = match_news::juggernaut::kNewJuggernaut, .player = player });
    }
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 57746, 0);
    return Call(ctx, base, engine_state_note_change, 256u);
})

// Says whether a player is the juggernaut and has started already.
//   In:  r3 the player, or kNone
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822EF068, player_is_juggernaut, {
    const uint32_t player = ctx.r3.u32;
    return player == kNone || player != Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740)
        || Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748) != 0 ? 0 : 1;
})

// Chooses another goal for the juggernaut.
//   In:  r3 isAnnounced: 1 to tell everybody
//   Out: r3 = a leftover
H3_REPLACE_INT(822EF0B8, juggernaut_move_goal, {
    const uint32_t isAnnounced = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // +440 of the settings: 1 for one goal after the other, 0 by chance
    const uint32_t left = Call(ctx, base, juggernaut_choose_next_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198,
        (uint32_t(Load8(Load32(kJuggernautRules) + 440)) != 0 ? 1u : 0u));
    // With a single goal nothing has moved
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58952)) <= 1)
        return left;
    if (True(isAnnounced))
    {
        // Tell everybody that there is a new goal
        match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kJuggernaut, .which = match_news::juggernaut::kGoalHasMoved });
    }
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 57746, 0);
    return Call(ctx, base, engine_state_note_change, 256u);
})

// Looks for the goals in the level. If one of them is switched on, it is switched off.
//   In:  r3 goals: the list of goals, 100 bytes each {.., +1200 how many, +1204 to +1212 what to look for}
//        r5 kind: which kind of object marks such a place
//   Out: r3 = a leftover
H3_REPLACE_INT(822EF180, juggernaut_prepare_goals, {
    const uint32_t goals = ctx.r3.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Look for places of no single team (8), of the kinds 1088 (0x440)
    Store32(goals + 1212, kind);
    Store32(goals + 1204, 8);
    Store32(goals + 1208, 1088);
    const uint32_t found = Call(ctx, base, areas_find_goals_of_juggernaut, goals);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return found;
    // All begin switched off. (juggernaut_choose_next_goal switches one on)
    const uint32_t goal = Call(ctx, base, juggernaut_find_active_goal, goals);
    if (goal == 0)
        return 0;
    return Call(ctx, base, game_area_switch, goal, 0u);
})

// Chooses the next goal, one after the other or by chance, and switches it on. The old one is switched off.
//   In:  r3 list: the goals, 100 bytes each {.., +96 its object, .., +1200 how many}
//        r4 inOrder: 1 for one after the other, 0 for a goal by chance
//   Out: r3 = a leftover
H3_REPLACE_INT(822EF208, juggernaut_choose_next_goal, {
    const uint32_t list = ctx.r3.u32, inOrder = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr goals::Kind kGoalsOfJuggernaut = {100, 1200, juggernaut_find_active_goal, game_area_switch};
    return goals::ChooseNext(ctx, base, kGoalsOfJuggernaut, list, inOrder);
})

// Finds the goal that is switched on.
//   In:  r3 goals: the list of goals, 100 bytes each {.., +1200 how many}
//   Out: r3 = the goal, or 0
H3_REPLACE_INT(822EF358, juggernaut_find_active_goal, {
    const uint32_t goals = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // 100 bytes for each goal, one behind the other. Take the first one that is on
    const uint32_t end = Load32(goals + 1200) * 100 + goals;
    for (uint32_t goal = goals; goal != end; goal += 100)
        if (True(Call(ctx, base, game_area_is_on, goal)))
            return goal;
    return 0;
})

// Empties the twelve places in the list of goals: no order, and a turn that turns nothing. Six are done at once, twice.
//   In:  r3 goals: the list, 100 bytes each
//   Out: r3 = a leftover
H3_REPLACE_INT(822EF3D8, juggernaut_clear_goals, {
    constexpr uint32_t kGoalCount = 12, kGoalSize = 100, kTurn = 80, kOrder = 96;
    const uint32_t goals = ctx.r3.u32;
    for (uint32_t goal = goals; goal != goals + kGoalCount * kGoalSize; goal += kGoalSize)
    {
        // The turn, as four numbers (0, 0, 0, 1)
        Store32(goal + kTurn, Load32(kNoTurnX));
        Store32(goal + kTurn + 4, Load32(kNoTurnY));
        Store32(goal + kTurn + 8, Load32(kNoTurnZ));
        Store32(goal + kTurn + 12, Load32(kNoTurnW));
        Store32(goal + kOrder, kNone);
    }
    return goals;
})

// Tells how many territories the level has.
//   Out: r3 = how many
H3_REPLACE_INT(822EF758, territories_get_count, {
    return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58796);
})

// Prepares a match of territories: empties the list of the eight territories, and asks for the settings.
//   Out: r3 = always 1
H3_REPLACE_INT(822EF778, territories_initialize, {
    constexpr uint32_t kTerritories = 8, kTerritorySize = 132, kTeams = 8, kNobody = 8;
    constexpr uint32_t kSettingsForTerritories = 8;  // the kind of settings
    GuestFrame frame(ctx, base, 48);
    // In the state of the match: the territories, and after them the numbers for all of them together
    const auto Match = [&](uint32_t offset) { return TlsSlot(ctx, tls::kGameEngineGlobals) + offset; };
    const uint32_t territories = Match(0xE18C);
    for (uint32_t i = 0; i < kTerritories; ++i)
    {
        // A territory {.., +80 how it is turned (four numbers), +96 the object that marks it, +100 (2 bytes) and +116 (1 byte) a number for
        // each team, +124 the team that owns it, +128 how it is}
        const uint32_t territory = territories + i * kTerritorySize;
        Store32(territory + 80, Load32(kNoTurnX));
        Store32(territory + 84, Load32(kNoTurnY));
        Store32(territory + 88, Load32(kNoTurnZ));
        Store32(territory + 92, Load32(kNoTurnW));
        Store32(territory + 96, kNone);
        for (uint32_t team = 0; team < kTeams; ++team)
        {
            Store16(territory + 100 + team * 2, 0);
            Store8(territory + 116 + team, 0);
        }
        Store32(territory + 124, kNobody);
        Store32(territory + 128, 0);
    }
    for (const uint32_t offset : {58796u, 58804u, 58808u})
        Store32(Match(offset), 0);
    for (const uint32_t offset : {58812u, 58816u, 58820u})
        Store32(Match(offset), kNone);

    // The rules of this match (they are only there if it is a match: 2) copy their settings for territories
    const uint32_t rules = RulesOfMatch(ctx) + 4;
    CallMethod(ctx, base, rules, 32, kSettingsForTerritories, kTerritoryRules);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        Store32(Match(58812), kNone);
        Call(ctx, base, engine_state_note_change, 0x4000u);
    }
    return 1;
})

// Prepares a round of territories: finds the areas, removes the old flags, and decides which team defends if only one does.
//   Out: r3 = always 1
H3_REPLACE_INT(822EF8D0, territories_begin_round, {
    constexpr uint32_t kTerritories = 0xE18C, kTerritoryBytes = 132, kTerritoryCount = 58796, kDefender = 58812, kNobodysTeam = 8;
    GuestFrame frame(ctx, base, 128);
    const auto Match = [&](uint32_t at) { return TlsSlot(ctx, tls::kGameEngineGlobals) + at; };
    // The territories lie in the state of the match: 132 bytes each {.., +64 the middle, +96 the object that marks it, +100 2 bytes for each
    // team, +116 1 byte for each team (how far it is in taking it), +124 the owner, 8 for nobody, +128 0 open, 1 closed, 2 and 3 fought for}
    const auto Territory = [&](uint32_t i) { return Match(kTerritories) + i * kTerritoryBytes; };
    Call(ctx, base, territories_prepare, Territory(0));
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 1;
    // +58816 ticks until the last attack ends, +58820 until the round ends: neither runs
    Store32(Match(58816), kNone);
    Store32(Match(58820), kNone);
    Call(ctx, base, engine_state_note_change, 0x18000u);
    // Remove the flags of the last round
    for (uint32_t i = 0; i < 8; ++i)
    {
        const uint32_t record = Call(ctx, base, engine_record_find, i), flag = record != 0 ? Load32(record) : kNone;
        if (flag == kNone)
            continue;
        Call(ctx, base, engine_forget_goal_object, flag);
        Call(ctx, base, object_delete, flag);
    }
    // The territories belong to nobody again. Bits 6 and up tell the others which ones have changed
    for (uint32_t i = 0; Territory(i) != Territory(Load32(Match(kTerritoryCount))); ++i)
    {
        Store32(Territory(i) + 124, kNobodysTeam);
        SetToZero(Territory(i) + 100, 24);
        Store32(Territory(i) + 128, 0);
        Call(ctx, base, engine_state_note_change, ShiftBit(6 + i));
    }
    // Bit 0 of the rules: one team defends all
    if ((Load16(Load32(kTerritoryRules) + 432) & 1) == 0)
        return 1;
    // The next team in turn that plays, and after the last one the first
    const auto FindTeam = [&](uint32_t from) {
        const uint32_t teams = Load16(Match(12));
        for (uint32_t team = from; int32_t(team) < 8; ++team)
            if ((ShiftBit(team) & teams) != 0)
                return team;
        return uint32_t(kNone);
    };
    const uint32_t nextTeam = FindTeam(Load32(Match(kDefender)) + 1);
    Store32(Match(kDefender), nextTeam);
    if (nextTeam == kNone)
        Store32(Match(kDefender), FindTeam(0));
    Call(ctx, base, teams_assign_to_roles);
    Call(ctx, base, engine_state_note_change, 0x4000u);
    // Tell everybody which team defends, but not before the first round (+57610)
    if (EngineOfMatch(ctx) != 0 && Load16(Match(57610)) != 0)
    {
        match_news::Send(ctx, base, frame.Address(0),
            { .kind = match_news::kTerritories, .which = match_news::territories::kNewDefenders, .team = Load32(Match(kDefender)) });
    }
    // All territories belong to the defending team: put up its flags
    for (uint32_t i = 0; Territory(i) != Territory(Load32(Match(kTerritoryCount))); ++i)
    {
        Store32(Territory(i) + 124, 0);
        Call(ctx, base, territory_create_flag, i);
    }
    return 1;
})

// Sends the news that a match of territories begins, and which team defends. Only in the first round.
//   In:  r3 leftover: only returned on a client
//        r4 player: the player whom it is about
//   Out: r3 = a leftover
H3_REPLACE_INT(822EFC30, territories_tell_game_start, {
    const uint32_t leftover = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // Only the console that leads the match sends news
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return leftover;
    const uint32_t round = Call(ctx, base, game_engine_get_round_index);
    if (round != 0)
        return round;
    // "Territories begins"
    const uint32_t sent = match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kTerritories, .which = match_news::territories::kBegins, .listener = player });
    // Bit 1 of the settings: "one-sided", one team defends all
    if ((uint32_t(Load16(Load32(kTerritoryRules) + 432)) & 1) == 0)
        return sent;
    // And which team defends
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kTerritories, .which = match_news::territories::kNewDefenders, .listener = player,
            .team = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58812) });
})

// Gives a player in a territory the special abilities from the settings: there are some for an own territory, and some for one of the
// others.
//   In:  r4 the player
//        r5 traits: where the abilities go
//   Out: r3 = a leftover
H3_REPLACE_INT(822EFD20, territories_get_player_traits, {
    // In the state of the match: how many territories, and those, 132 bytes each {the area, .., +124 whose it is}
    constexpr uint32_t kTerritoryCount = 58796, kTerritories = 0xE18C, kTerritorySize = 132;
    constexpr uint32_t kOfDefenders = 440, kOfAttackers = 468;  // in the rules: the abilities
    const uint32_t player = ctx.r4.u32, traits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    bool isInOwn = false, isInOther = false;
    const uint32_t first = Match() + kTerritories;
    for (uint32_t territory = first; territory != first + Load32(Match() + kTerritoryCount) * kTerritorySize; territory += kTerritorySize)
    {
        if (!True(Call(ctx, base, player_is_in_area, player, territory)))
            continue;
        const uint32_t role = Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, 880) + 312));
        (role == Load32(territory + 124) ? isInOwn : isInOther) = true;
    }
    // A player can be in two at once: an own one counts first
    if (isInOwn || isInOther)
        Call(ctx, base, player_traits_copy, traits, Load32(kTerritoryRules) + (isInOwn ? kOfDefenders : kOfAttackers), 0u);
    return ctx.r3.u32;
})

// Does what is needed in a match of territories when a player was killed. A kill in an own territory counts for the statistics.
//   In:  r3 engine: the rules, handed on
//        r4 killer: who did it
//        r6 victim: who was killed
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill
//        r9 seventh: handed on
//   Out: r3 = a leftover
H3_REPLACE_INT(822EFE28, territories_player_killed, {
    const uint32_t engine = ctx.r3.u32, killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32, how = ctx.r8.u32,
                   seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 48);
    // First what all kinds of games do
    const uint32_t usual = Call(ctx, base, match_player_killed, engine, killer, 0u, victim, isBetrayal, how, seventh);
    if (killer == kNone || True(isBetrayal))
        return usual;
    // Was the victim in a territory of the killer's team? Then the killer has defended it. Each territory has 132 bytes; +1056 how many there are
    const uint32_t teamPlace = Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, killer, 880) + 312));
    const uint32_t territories = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    uint32_t leftover = teamPlace;
    for (uint32_t territory = territories; territory != Load32(territories + 1056) * 132 + territories; territory += 132)
    {
        if (Load32(territory + 124) != teamPlace)
            continue;
        leftover = Call(ctx, base, player_is_in_area, victim, territory);
        if (True(leftover))
        {
            const uint32_t state = Call(ctx, base, game_engine_get_state);
            return Call(ctx, base, points_add_to_player, state, killer, 10u, 1u, uint32_t(statistics::number::kTerritoriesOusts), 1u);
        }
    }
    return leftover;
})

// Makes a list of the territories that matter to a player: kind 13 for own ones, kind 14 for those of others. At most 16.
//   In:  r3 engine: the rules (not used)
//        r4 the player
//        r5 the list: 8 bytes for each {the kind, the object that marks it}
//        r6 countAt: gets how many there are
//   Out: r3 = a leftover
H3_REPLACE_INT(822EFF10, territories_collect_goals, {
    const uint32_t player = ctx.r4.u32, list = ctx.r5.u32, countAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // The team's number in this round, as the territories have it
    const uint32_t teamPlace = Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, 880) + 312));
    Store32(countAt, 0);
    // Each territory: 132 bytes {.., +96 the object that marks it, .., +124 whose it is: 8 is nobody's}; +1056 how many there are
    const uint32_t territories = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    for (uint32_t territory = territories; territory != Load32(territories + 1056) * 132 + territories; territory += 132)
    {
        // The list is full
        if (Load32(countAt) == 16)
            break;
        const uint32_t owner = Load32(territory + 124);
        if (owner != teamPlace && owner == 8)
            continue;
        const uint32_t entry = list + Load32(countAt) * 8;
        Store32(entry, owner == teamPlace ? 13 : 14);
        Store32(entry + 4, Load32(territory + 96));
        Store32(countAt, Load32(countAt) + 1);
    }
    return teamPlace;
})

// Puts a mark on the screen for each territory: its number, whether it is an own one, and whether somebody is fighting for it.
//   In:  r3 engine: the rules
//        r4 screen: which part of the screen, or kNone
//        r5 ownPlayer: the player whose view it is
//   Out: r3 = a leftover
H3_REPLACE_INT(822F0008, territories_draw_marks, {
    // In the state of the match: how many territories, and those, 132 bytes each {.., +64 the middle, .., +124 whose, +128 its condition}
    constexpr uint32_t kTerritoryCount = 58796, kTerritories = 0xE18C, kTerritorySize = 132, kNobody = 8;
    enum Condition : uint32_t { kClosed = 1, kIsTaken = 2, kIsTakenBySeveral = 3 };
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, ownPlayer = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t mark = frame.Address(0);
    // First the marks over the players, as in every kind of match
    Call(ctx, base, match_draw_player_marks, engine, screen, ownPlayer);
    const uint32_t player = screen != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (screen + 46) * 4) : kNone;
    const uint32_t ownTeam = Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, 880) + 312));

    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals), globals = Load32(kGameGlobalsTag);
    const uint32_t territories = match + kTerritories;
    const auto End = [&] { return territories + Load32(match + kTerritoryCount) * kTerritorySize; };
    Store32(mark + marks::kKind, marks::kThingOrPlace);
    for (uint32_t i = 0, territory = territories; territory != End(); ++i, territory += kTerritorySize)
    {
        const uint32_t owner = Load32(territory + 124), condition = Load32(territory + 128);
        Store32(mark + marks::kObject, i);
        Store32(mark + marks::kPicture, condition == kClosed ? uint32_t(marks::kClosedTerritory) : marks::kFirstTerritory + i);
        Store32(mark + marks::kWhose, owner == ownTeam ? marks::kOwn : owner == kNobody ? marks::kNobodys : marks::kOfOthers);
        Store16(mark + marks::kLetters, 0);

        // Above the middle of the area. How high stands in the level's tag for matches {.., +16 {.., +280 {.., +384 how high}}}. (The
        // original adds the direction "up" times this height, and the 0 of its x and y is multiplied, too)
        const uint32_t settings = Load32(TagData(Load32(globals + 416)) + 16);
        const double height = Real(Load32(settings + 280) + 384), nothing = Single(height * Real(kZero));
        const uint32_t place = mark + marks::kPlace;
        Copy(place, territory + 64, 12);
        StoreFloat(place + 8, Single(Real(place + 8) + height));
        StoreFloat(place, Single(nothing + Real(place)));
        StoreFloat(place + 4, Single(nothing + Real(place + 4)));

        // A closed one is hard to see, and one that is fought for blinks
        const bool blinks = condition == kIsTaken || condition == kIsTakenBySeveral;
        Store32(mark + marks::kBits, blinks ? 193 : 192);
        if (blinks)
            Call(ctx, base, territory_get_blink);
        StoreFloat(mark + marks::kHowClear, blinks ? ctx.f1.f64 : Real(condition == kClosed ? kQuarter : kOne));
        marks::ShowMark(ctx, base, screen, mark);
    }
    return ctx.r3.u32;
})

// The regular work of a match of territories: updates each territory, and then the last attack.
//   In:  nothing
//   Out: r3 = a leftover
H3_REPLACE_INT(822F0248, territories_update, {
    GuestFrame frame(ctx, base, 48);
    // Look again where they are: with the tool that changes maps (Forge) they can move
    Call(ctx, base, areas_find_territories, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C);
    // Between two rounds nothing happens
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    if (!True(isRunning))
        return isRunning;
    // Each territory has 132 bytes, and how many there are is at +1056 behind the first one
    const uint32_t territories = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    for (uint32_t territory = territories; territory != Load32(territories + 1056) * 132 + territories; territory += 132)
        Call(ctx, base, territory_update, (territory - territories) / 132);
    // The host also updates the last attack
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    return Call(ctx, base, territories_update_last_attack);
})

// Finds out whether a round of territories is over: when one team has all territories for six seconds, or when all of them are closed.
// The winner is the team with the most points among the owners.
//   In:  r4 winnerAt: gets the team that wins, or 0 if that is not wanted
//   Out: r3 = 1 if it is over
H3_REPLACE_INT(822F0318, territories_round_is_over, {
    // In the state of the match: how many territories, and those, 132 bytes each {.., +124 whose, +128 its condition}, and how many steps
    // one team must still have all of them (kNone: no team has)
    constexpr uint32_t kTerritoryCount = 58796, kTerritories = 0xE18C, kTerritorySize = 132, kStepsLeft = 58820, kNobody = 8;
    enum Condition : uint32_t { kClosed = 1, kIsTaken = 2, kIsTakenBySeveral = 3 };
    constexpr uint32_t kIsOneSided = 1;  // a bit in the rules
    const uint32_t winnerAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals), first = match + kTerritories;
    const auto End = [&] { return first + Load32(match + kTerritoryCount) * kTerritorySize; };

    // Do all belong to the same team, and is nobody fighting for one?
    const auto OneTeamHasAll = [&] {
        const uint32_t owner = Load32(first + 124), rules = Load32(kTerritoryRules);
        for (uint32_t territory = first; territory != End(); territory += kTerritorySize)
        {
            const uint32_t condition = Load32(territory + 128);
            if (Load32(territory + 124) != owner || condition == kIsTaken || condition == kIsTakenBySeveral)
                return false;
        }
        // In a one-sided match the team that defends begins with all of them, so that doesn't count
        return owner != kNobody && !(owner == 0 && (Load16(rules + 432) & kIsOneSided) != 0);
    };
    bool isOver = false;
    if (first != End() && OneTeamHasAll())
    {
        const uint32_t stepsLeft = Load32(match + kStepsLeft);
        if (stepsLeft == 0)
            isOver = true;
        else if (stepsLeft == kNone)
        {
            // The six seconds begin now
            Store32(match + kStepsLeft, SignedShort(TlsSlot(ctx, kGameTime) + 4) * 6 - 1);
            Call(ctx, base, engine_state_note_change, 0x10000u);
        }
    }

    // Or are all of them closed?
    bool allClosed = int32_t(Load32(match + kTerritoryCount)) > 0;
    for (uint32_t territory = first; territory != End() && allClosed; territory += kTerritorySize)
        allClosed = Load32(territory + 128) == kClosed;
    isOver = isOver || allClosed;
    if (!isOver || winnerAt == 0)
        return isOver ? 1 : 0;

    // Who has the most points? They are in the state of the rules, 24 bytes for each team, from +832 on
    const bool hasRules = EngineOfMatch(ctx) != 0;
    const uint32_t stateOfRules = hasRules ? match + 0xFEA8 : 0;
    // A territory knows its owner by the place that the team has in this round: attacker, defender ..
    const auto TeamAt = [&](uint32_t place) { return SignedShort(match + 16 + place * 2); };
    const auto Points = [&](uint32_t place) { return Short(stateOfRules + 832 + TeamAt(place) * 24); };
    uint32_t best = kNobody;
    for (uint32_t territory = first; territory != End(); territory += kTerritorySize)
        if (const uint32_t owner = Load32(territory + 124); owner != kNobody && (best == kNobody || Points(owner) > Points(best)))
            best = owner;
    Store32(winnerAt, TeamAt(best));
    return 1;
})

// Gives the time that is left in the round. It can be longer than usual while somebody fights for a territory.
//   In:  r3 engine: the rules (not used)
//        r4 timeLeft: the usual time that is left
//   Out: r3 = the time
H3_REPLACE_INT(822F05C0, territories_get_time_left, {
    const uint32_t timeLeft = ctx.r4.u32;
    // The six seconds after which a team that has all wins
    const uint32_t stepsAllOwned = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58820);
    if (stepsAllOwned != kNone)
    {
        if (int32_t(timeLeft) > int32_t(stepsAllOwned))
            return timeLeft;
        return stepsAllOwned;
    }
    const uint32_t lastAttackTicks = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58816);
    if (lastAttackTicks == kNone)
        return timeLeft;
    // The last attack ("sudden death", +438 of the settings). If it has no end, show 1 tick
    if (Short(Load32(kTerritoryRules) + 438) > 0)
        return lastAttackTicks;
    return 1;
})

// Tells which team defends the territories, if only one does.
//   Out: r3 = the team, or kNone
H3_REPLACE_INT(822F09D8, territories_get_defender, {
    return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58812);
})

// Says whether a player may pick something up. Nobody can take the flags of the territories.
//   In:  r3 engine: the rules (not used)
//        r4 the player
//        r5 the object
//   Out: r3 = 1 if it is allowed
// (name unconfirmed)
H3_REPLACE_INT(822F09F8, territories_player_may_pick_up, {
    const uint32_t player = ctx.r4.u32, object = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isRunning = Call(ctx, base, engine_round_counts);
    uint32_t isAllowed = isRunning;
    if (True(isRunning))
        // Not between two rounds, and not a player whose abilities say so (+735 is "weapon pickup", 2 "disallowed")
        isAllowed = ((uint32_t(Load8(TlsElement(ctx, kPlayers, player, 880) + 735)) - 2) != 0 ? 1u : 0u);
    if (!True(isAllowed))
        return isAllowed;
    // Bit 4 is for weapons (type 2). In the weapon's tag +1028 says for which kind of game it is: 1 is a flag
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & 4) == 0)
        return isAllowed;
    if ((uint32_t(Load16(TagData(Load32(Data(ctx, object))) + 1028))) != 1)
        return isAllowed;
    return 0;
})

// Gives a new flag the color of the team that has the territory.
//   In:  r4 the flag
//   Out: r3 = a leftover
H3_REPLACE_INT(822F0AC0, territories_flag_created, {
    const uint32_t flag = ctx.r4.u32;
    return Call(ctx, base, territory_color_flag, SignedShort(Data(ctx, flag) + 390));
})

// Prepares the next round: finds out which team defends, and sets the points of the teams back to 0.
//   In:  r3 engine: the rules
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822F0B70, territories_next_round, {
    const uint32_t engine = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // One team defends all: the teams take turns
    if ((uint32_t(Load16(Load32(kTerritoryRules) + 432)) & 1) != 0)
    {
        const uint32_t round = SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 57610);
        uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
        uint32_t team = kNone;
        if (int32_t(round) > 0)
        {
            for (uint32_t i = 0; i < round; ++i)
            {
                const uint32_t nextActive = Call(ctx, base, team_get_next_active, team);
                team = nextActive;
                // After the last one comes the first
                if (nextActive == kNone)
                    team = Call(ctx, base, team_get_next_active, nextActive);
            }
        }
        Store32(match + 58812, team);
        Call(ctx, base, engine_state_note_change, 0x4000u);
    }
    const uint32_t engineState = EngineOfMatch(ctx) != 0 ? TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8 : 0;
    // The points of the teams, and a note for the other consoles
    // 24 bytes for each team {+0 the points of the round, .., +16 territories held, +18 taken}. From bit 16 on there is one bit
    // for each team. (The original only goes through seven of the eight teams)
    for (uint32_t k = 0; k < 7; ++k)
    {
        const uint32_t teamPoints = engineState + 848 + k * 24;
        Store16(teamPoints + 2, 0);
        const uint32_t bit = ShiftBit(16 + k);
        Call(ctx, base, game_rules_note_change, bit);
        Store16(teamPoints, 0);
        Call(ctx, base, game_rules_note_change, bit);
        Store16(teamPoints - 16, 0);
        Call(ctx, base, game_rules_note_change, bit);
    }
    // Then what all kinds of games do (the function at +28)
    return CallMethod(ctx, base, engine, 28);
})

// Fills in the state of a match of territories as it is before anything was sent over the network. The territories belong to nobody.
//   In:  r3 engine: the rules
//        r5 state: the state (160 bytes) {44 bytes like in every kind of match, +44 the owners, 4 bytes for each of 8, +76 how far each team is,
//        8 bytes for each, +140 how it is, 1 byte for each, +148 the team that defends, +152 and +156 the two times}
//        r7 only handed on
//   Out: r3 = what the usual part leaves
H3_REPLACE_INT(822F0CB8, territories_state_clear, {
    const uint32_t engine = ctx.r3.u32, state = ctx.r5.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 160u);
    Store32(state + 148, kNone);
    Store32(state + 156, kNone);
    Store32(state + 152, kNone);
    // All eight belong to nobody
    const uint32_t owners = state + 44;
    FillWords(owners, 8, 8);
    // The usual part (the function at +248) clears the first 44 bytes
    return CallMethod(ctx, base, engine, 248, state, 0u, 0u, fifth, 8u, 8u, owners);
})

// Compares a match of territories with the state that was last sent to the other consoles, and copies what has changed.
//   In:  r3 engine: the rules
//        r4 changesAt: one bit for each part: which ones to look at; gets those that have changed
//        r6 state: the state that was sent {44 bytes like in every kind of match, +44 the owners, 4 bytes for each of 8, +76 how far each team
//        is, 8 bytes for each, +140 how it is, 1 byte for each, +148 the team that defends, +152 and +156 the two times}
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(822F0D48, territories_state_collect, {
    // The parts: the first six are the same in every kind of match, then one for each territory, and three more
    constexpr uint32_t kUsualParts = 0x3F, kFirstTerritory = 6, kDefenderPart = 1 << 14, kAttackPart = 1 << 15, kOwnedPart = 1 << 16;
    constexpr uint32_t kCollectUsual = 252;                                        // a function in the list of the rules
    constexpr uint32_t kSentOwners = 44, kSentProgress = 76, kSentConditions = 140, kSentDefender = 148, kSentAttack = 152, kSentOwned = 156;
    // In the state of the match: up to 8 territories (132 bytes) {.., +116 how far each team is, +124 the owner, +128 how it is}, how many,
    // the team that defends, since when nobody has attacked, since when one team has all
    constexpr uint32_t kTerritories = 57740, kSize = 132, kProgress = 116, kOwner = 124, kCondition = 128, kTeams = 8;
    constexpr uint32_t kCount = 58796, kDefender = 58812, kAttackTicks = 58816, kOwnedTicks = 58820;
    const uint32_t engine = ctx.r3.u32, changesAt = ctx.r4.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t changesSoFar = frame.Address(0), usual = Load32(changesAt) & kUsualParts;
    Store32(changesSoFar, 0);
    if (usual != 0)
        CallMethod(ctx, base, engine, kCollectUsual, usual, changesSoFar, state);
    uint32_t changes = Load32(changesSoFar);

    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(match + kCount)); ++i)
    {
        const uint32_t bit = ShiftBit(i + kFirstTerritory), territory = match + kTerritories + i * kSize;
        if ((Load32(changesAt) & bit) == 0)
            continue;
        bool isOther = false;
        // Who has the territory
        const uint32_t owner = Load32(territory + kOwner), sentOwner = state + kSentOwners + i * 4;
        if (Load32(sentOwner) != owner)
        {
            Store32(sentOwner, owner);
            isOther = true;
        }
        // How far each team is in taking it. (Only the first of the eight that differs is copied; the others follow in the next steps)
        for (uint32_t team = 0; team < kTeams; ++team)
        {
            const uint32_t progress = Load8(territory + kProgress + team), sentProgress = state + kSentProgress + i * kTeams + team;
            if (Load8(sentProgress) == progress)
                continue;
            Store8(sentProgress, progress);
            isOther = true;
            break;
        }
        // How it is: closed, or fought for
        const uint32_t condition = Load32(territory + kCondition), sentCondition = state + kSentConditions + i;
        if (uint32_t(Byte(sentCondition)) != condition)
        {
            Store8(sentCondition, condition);
            isOther = true;
        }
        changes = isOther ? changes | bit : changes & ~bit;
        Store32(changesSoFar, changes);
    }

    // The team that defends, and the two times
    const auto TakeOver = [&](uint32_t part, uint32_t from, uint32_t to) {
        const uint32_t value = Load32(match + from);
        if ((Load32(changesAt) & part) == 0 || Load32(state + to) == value)
            return;
        Store32(state + to, value);
        changes |= part;
        if (part != kOwnedPart)
            Store32(changesSoFar, changes);
    };
    TakeOver(kDefenderPart, kDefender, kSentDefender);
    TakeOver(kAttackPart, kAttackTicks, kSentAttack);
    TakeOver(kOwnedPart, kOwnedTicks, kSentOwned);
    // Give back only what has really changed
    Store32(changesAt, changes);
    return ctx.r3.u32;
})

// A team takes a territory: tells everybody, puts up the flag of the team, counts it for the statistics, and lets waiting players come
// back if the settings say so.
//   In:  r3 territory: the number of the territory
//        r4 team: the place of the team
//   Out: r3 = a leftover
H3_REPLACE_INT(822F1800, territory_take, {
    // One territory {its area, .., +100 how long each team has stood in it (2 bytes for each of 8), +116 how far each team is (1 byte),
    // +124 the team that has it, +128 1 when it can't be taken any more}
    constexpr uint32_t kTerritories = 0xE18C, kSize = 132, kStood = 100, kProgress = 116, kOwner = 124, kIsClosed = 128;
    constexpr uint32_t kTeams = 8, kNobody = 8;
    constexpr uint32_t kOnlyOnce = 1 << 1;  // in the settings: a territory that was taken stays with its team
    enum News : uint32_t { kIsTaken = 1, kIsLost = 2, kIsClosedNow = 3 };
    enum Counted : uint32_t { kPoints = 0, kTerritoriesHeld = 8, kTerritoriesTaken = 9 };
    enum Statistic : uint32_t { kPointsNumber = 6, kHeldNumber = 44, kTakenNumber = 45 };
    enum ComesBack : uint32_t { kOwnTeam = 1, kOtherTeams = 2, kEverybody = 3 };
    const uint32_t team = ctx.r4.u32, territory = ctx.r3.u32, match = TlsSlot(ctx, tls::kGameEngineGlobals);
    const uint32_t place = match + kTerritories + territory * kSize;
    GuestFrame frame(ctx, base, 272);
    // In news and statistics a team stands with its mark: the same team may have another place in each round
    const auto MarkOf = [&](uint32_t which) { return SignedShort(match + 16 + which * 2); };
    const auto Count = [&](uint32_t which, uint32_t counted, uint32_t amount, uint32_t number) {
        Call(ctx, base, territory_add_statistic, MarkOf(which), counted, amount, number);
    };
    // Tells it to all players
    const auto Tell = [&](News news, uint32_t whose, uint32_t fromWhom) {
        match_news::Send(ctx, base, frame.Address(16),
            { .kind = match_news::kTerritories, .which = news, .team = whose, .otherTeam = fromWhom, .territory = territory });
    };

    // Somebody else had it: they lose it and what it counted
    const bool isFirst = Load32(place + kOwner) == kNobody;
    if (!isFirst)
    {
        Count(Load32(place + kOwner), kPoints, kNone, kPointsNumber);  // kNone = one less
        Count(Load32(place + kOwner), kTerritoriesHeld, kNone, kHeldNumber);
        Tell(kIsLost, MarkOf(team), MarkOf(Load32(place + kOwner)));
    }
    Count(team, kPoints, 1, kPointsNumber);
    Count(team, kTerritoriesHeld, 1, kHeldNumber);
    Count(team, kTerritoriesTaken, 1, kTakenNumber);
    const uint32_t before = Load32(place + kOwner);
    Tell(kIsTaken, MarkOf(team), before != kNobody ? MarkOf(before) : kNone);

    // It is theirs, and nobody else has begun to take it
    Store32(place + kOwner, team);
    Store32(place + kIsClosed, 0);
    for (uint32_t i = 0; i < kTeams; ++i)
    {
        Store16(place + kStood + i * 2, 0);
        Store8(place + kProgress + i, 0);
    }
    // Put up a flag, or change the color of the one that is there
    Call(ctx, base, isFirst ? territory_create_flag : territory_color_flag, territory);
    if ((Load16(Load32(kTerritoryRules) + 432) & kOnlyOnce) != 0)
    {
        Store32(place + kIsClosed, 1);
        Call(ctx, base, engine_state_note_change, ShiftBit(territory + 6));
        if (team != kNobody)
            Tell(kIsClosedNow, MarkOf(team), kNone);
    }
    // (the original gives the number here, not the bit: perhaps a mistake of the game)
    Call(ctx, base, engine_state_note_change, territory + 6);

    // Goes through all players {the player's data, their table, the player, where it is in the table}
    const uint32_t players = frame.Address(0);
    const auto NextPlayer = [&] { return True(Call(ctx, base, players_iterator_next_active, players)); };
    const auto FirstPlayer = [&] {
        Store32(players + 4, TlsSlot(ctx, kPlayers));
        Store32(players + 8, kNone);
        Store32(players + 12, kNone);
        return NextPlayer();
    };
    const auto TeamOf = [&](uint32_t data) { return Call(ctx, base, team_get_role, Load32(data + 312)); };

    // The first player of the team who stands in it gets it counted
    for (bool isOne = FirstPlayer(); isOne; isOne = NextPlayer())
    {
        if (TeamOf(Load32(players)) != team)
            continue;
        const uint32_t player = Load32(players + 8);
        if (!True(Call(ctx, base, player_is_in_area, player, place)))
            continue;
        Call(ctx, base, statistics_add, player & 0xFFFF, kNone, kTakenNumber, 1u);
        break;
    }

    // The settings may let dead players come back at once
    if (Load16(Load32(kTerritoryRules) + 434) == 0)
        return 0;
    for (bool isOne = FirstPlayer(); isOne; isOne = NextPlayer())
    {
        constexpr uint32_t kIsPlaying = 1 << 0, kHasLeft = 1 << 1, kLivesChanged = 1 << 9, kWaitChanged = 1 << 11;
        const uint32_t data = Load32(players), bits = Load32(data + 4);
        if ((bits & kHasLeft) != 0 || (bits & kIsPlaying) == 0 || Load32(data + 40) != kNone)  // +40 the body
            continue;
        const bool isOfTeam = TeamOf(data) == team;
        const uint32_t who = SignedShort(Load32(kTerritoryRules) + 434);
        if (who != kEverybody && !(who == kOwnTeam && isOfTeam) && !(who == kOtherTeams && !isOfTeam))
            continue;
        const uint32_t player = Load32(players + 8);
        if (True(Call(ctx, base, player_has_no_lives, player)))
        {
            // Who had no lives left gets one more
            Store16(data + 710, 1);
            Call(ctx, base, player_rules_changed, uint32_t(Signed16(player)), kLivesChanged);
        }
        Store32(data + 632, 0);  // how long there is yet to wait
        Store32(data + 644, 0);
        Call(ctx, base, player_rules_changed, uint32_t(Signed16(player)), kWaitChanged);
    }
    return 0;
})

// Creates the flag in the middle of a territory, in the color of its team.
//   In:  r3 territory: the number of the territory
//   Out: r3 = a leftover
H3_REPLACE_INT(822F1D00, territory_create_flag, {
    constexpr uint32_t kTerritories = 0xE18C, kTerritorySize = 132, kFlagTag = 44;
    const uint32_t territory = ctx.r3.u32;
    GuestFrame frame(ctx, base, 448);
    const uint32_t color = frame.Address(0), description = frame.Address(16);
    // Where it stands {.., +96 the object that is its middle, .., +124 whose it is}, and which color that team has
    const uint32_t entry = TlsSlot(ctx, tls::kGameEngineGlobals) + kTerritories + territory * kTerritorySize, owner = Load32(entry + 124);
    const uint32_t colorNumber = SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 16 + owner * 2);
    // Which object is a flag? The rules of a match say it; without a match there is none
    const auto FlagTag = [&]() -> uint32_t {
        const uint32_t globals = True(Call(ctx, base, game_engine_is_running)) ? Load32(kGameGlobalsTag) : 0;
        const uint32_t rules = globals != 0 ? Load32(globals + 416) : kNone, definition = rules != kNone ? TagData(rules) : 0;
        return definition != 0 ? Load32(Load32(definition + 16) + kFlagTag) : kNone;
    };
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    Call(ctx, base, object_description_begin, description, FlagTag(), kNone, 0u);
    // It is fixed to the territory's object: to which one, and at which marker of each of the two
    Store32(description + 324, Load32(entry + 96));
    Store32(description + 328, matches::kSpawn);
    Store32(description + 332, matches::kSpawn);
    Store32(description + 116, 1);  // it has a color of its own
    Call(ctx, base, multiplayer_color_get, color, colorNumber);
    Copy(description + 120, color, 12);
    const uint32_t flag = Call(ctx, base, object_new, description);
    if (flag == kNone)
        return flag;
    // The match must know it, and the other consoles must hear of it
    Call(ctx, base, game_mode_add_thing, flag, Signed16(territory));
    Call(ctx, base, game_mode_objects_attach, flag);
    return flag;
})

// Gives the flag of a territory the color of the team that has it.
//   In:  r3 territory: the number of the territory
//   Out: r3 = a leftover
H3_REPLACE_INT(822F1E30, territory_color_flag, {
    const uint32_t territory = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Only a territory that there is
    if (int32_t(territory) < 0)
        return territory;
    if (int32_t(territory) >= int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58796)))
        return territory;
    // The flag that stands in it
    const uint32_t flagRecord = Call(ctx, base, engine_record_find, Signed16(territory));
    if (flagRecord == 0)
        return 0;
    Call(ctx, base, multiplayer_color_get, frame.Address(16),
        SignedShort(((Load32(territory * 132 + TlsSlot(ctx, tls::kGameEngineGlobals) + 57864) + 8) << 1) + TlsSlot(ctx, tls::kGameEngineGlobals)));
    const uint32_t flag = Load32(flagRecord);
    Store32(frame.Address(0), Load32(frame.Address(16)));
    const uint32_t blue = Load32(frame.Address(24));
    Store32(frame.Address(4), Load32(frame.Address(20)));
    Store32(frame.Address(8), blue);
    // The first color of the flag
    return Call(ctx, base, object_set_change_color, flag, 0u, frame.Address(0));
})

// Adds to the statistics of a team, but not for the team that defends all territories.
//   In:  r3 the team
//        r4 kind: what is counted
//        r5 amount: how much
//        r6 number: the number of the statistic
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822F1EE8, territory_add_statistic, {
    const uint32_t team = ctx.r3.u32, kind = ctx.r4.u32, amount = ctx.r5.u32, number = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // "One-sided": having territories is no merit of the team that began with all
    if ((uint32_t(Load16(Load32(kTerritoryRules) + 432)) & 1) != 0 && team == Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58812))
        return team;
    const uint32_t state = Call(ctx, base, game_engine_get_state);
    return Call(ctx, base, points_add_to_team, state, team, kind, amount, number);
})

// Looks for the territories in the level. If one of them is switched on, it is switched off.
//   In:  r3 territories: the list of territories, 132 bytes each {.., +1056 how many, +1060 to +1068 what to look for}
//   Out: r3 = a leftover
H3_REPLACE_INT(822F1F68, territories_prepare, {
    const uint32_t territories = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Look for places of no single team (8), of the kinds 1088 (0x440), made of objects of the kind 8192 (0x2000)
    Store32(territories + 1060, 8);
    Store32(territories + 1064, 1088);
    Store32(territories + 1068, 8192);
    const uint32_t found = Call(ctx, base, areas_find_territories, territories);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return found;
    if (territories == (Load32(territories + 1056) * 132 + territories))
        return found;
    // (Only the first one that is on is switched off)
    for (uint32_t territory = territories; territory != (Load32(territories + 1056) * 132 + territories); territory += 132)
    {
        const uint32_t isActive = Call(ctx, base, game_area_is_on, territory);
        if (True(isActive))
        {
            if (territory == 0)
                return isActive;
            return Call(ctx, base, game_area_switch, territory, 0u);
        }
    }
    return ctx.r3.u32;
})

// Says whether a player is one of the zombies.
//   In:  r4 the player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822F2290, infection_player_is_zombie, {
    const uint32_t player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isZombie = Call(ctx, base, player_is_zombie, player);
    if (True(isZombie))
        return 1;
    return 0;
})

// Prepares a match of infection: asks for the settings, and forgets the havens and everything about the players.
//   In:  nothing
//   Out: r3 = always 1
H3_REPLACE_INT(822F22D8, infection_initialize, {
    GuestFrame frame(ctx, base, 32);
    // The rules of the match (they are only there if it is a match: 2) copy their settings for infection (10)
    const uint32_t match = RulesOfMatch(ctx);
    CallMethod(ctx, base, match + 4, 32, 10u, kInfectionRules);
    const uint32_t state = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    if (state == 0)
        return 1;
    Call(ctx, base, juggernaut_clear_goals, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198);
    // The havens {12 places of 100 bytes, +1200 how many}, and what is counted in the round
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58952, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58960, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 58964, 0);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740, 0);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57742, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57744, 0);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, 0);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57750, 0);
    // Two lists with 4 bytes for each of the 16 players
    SetToZero(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE658, 64);
    SetToZero(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE698, 64);
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59096, 0);
    return 1;
})

// Forgets the settings of infection, at the end of a match.
H3_REPLACE_INT(822F23B8, infection_dispose, {
    Store32(kInfectionRules, 0);
    return ctx.r3.u32;
})
