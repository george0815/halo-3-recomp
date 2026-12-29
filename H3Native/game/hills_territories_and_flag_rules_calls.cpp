// Functions for the kinds of matches: what each player gets in every tick, the marks on the screen, flags, hills, territories, the
// juggernaut, and the message with what has changed.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_news.h"
#include "game/screen_marks.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <iterator>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7940, game_is_not_kind_four);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(821AB128, usprintf_s);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821B6FA8, bit_count);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821BFB68, texts_copy_by_name);
H3_GAME_FUNCTION(821D8198, player_color_object);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(82207368, engine_count_sides);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(822086C8, game_engine_get_leader);
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(82208C38, player_add_points);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(8220AF70, player_get_colors);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(8224EF98, text_fill_in_parts);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(822E11E0, match_draw_player_marks);
H3_GAME_FUNCTION(822E3F48, flag_show_sudden_death);
H3_GAME_FUNCTION(822E5FB0, flags_check);
H3_GAME_FUNCTION(822E6E48, player_is_near_point);
H3_GAME_FUNCTION(822EAB60, players_get_teams);
H3_GAME_FUNCTION(822EB060, hills_find_active);
H3_GAME_FUNCTION(822EB0E0, bits_count_16);
H3_GAME_FUNCTION(822EED20, juggernaut_choose_by_chance);
H3_GAME_FUNCTION(822EEEB8, juggernaut_count_down);
H3_GAME_FUNCTION(822EF0B8, juggernaut_move_goal);
H3_GAME_FUNCTION(822EF358, juggernaut_find_active_goal);
H3_GAME_FUNCTION(822EF510, areas_find_goals_of_juggernaut);
H3_GAME_FUNCTION(822F1800, territory_take);
H3_GAME_FUNCTION(822F1C40, territory_get_blink);
H3_GAME_FUNCTION(822F1E30, territory_color_flag);
H3_GAME_FUNCTION(82351E38, player_is_in_area);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8239D880, multiplayer_color_get);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9A60, game_rules_note_change);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823AB838, player_tell_picked_up_grenade);
H3_GAME_FUNCTION(82472658, chud_note_grenade);
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace match_news = h3::native::game::match_news;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace marks = h3::native::game::marks;  // what is where in a mark on the screen
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kMostInByte = 0x82000A2C;  // 255
    constexpr uint32_t kDecimalNumber = 0x82000C80;  // the wide text "%d"
    constexpr uint32_t kSevenTenths = 0x820226CC;  // 0.7
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kFive = 0x82024264;  // 5
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kEight = 0x82026480;  // 8
    constexpr uint32_t kTwelve = 0x8202B100;  // 12
    constexpr uint32_t kThreeTwentieths = 0x8202B10C;  // 0.15
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kTerritoryNumberName = 0x820420A4;  // the word "#territory_number" in a text, which stands for a number
    constexpr uint32_t kLeastShare = 0x827C6054;  // 0.375, the least part of the way in one step
}

// What every kind of match does for a player in each tick: gives new grenades every 5 seconds if the rules say so, and notes when the
// player becomes invisible.
//   In:  r3 engine: the kind of match
//        r4 which: the player
// (name unconfirmed)
H3_REPLACE_INT(822E1798, match_update_player, {
    constexpr uint32_t kPlayerSize = 880, kGetsGrenades = 1, kGrenadeKinds = 3, kGrenadeKindSize = 68, kMostGrenades = 4;
    constexpr uint32_t kGrenadesChanged = 0x4000000, kTellInvisible = 308, kIsMatch = 8;
    const uint32_t engine = ctx.r3.u32, which = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t colors = frame.Address(16), areChanged = frame.Address(0);

    // One more grenade of each kind, if there is room for it
    const auto GiveGrenades = [&](uint32_t player, uint32_t data) {
        for (uint32_t i = 0; i < kGrenadeKinds; ++i)
        {
            // The kind {how many one can carry, .., +48 the grenade's tag}, from the settings that all levels share
            const uint32_t globals = Load32(kGameGlobalsTag), countAt = data + 652 + i;
            const uint32_t kind = Load32(globals + 284) != 0 ? Load32(globals + 288) + i * kGrenadeKindSize : 0;
            const int32_t count = int8_t(Load8(countAt));
            if (count >= Short(kind) || count >= int32_t(kMostGrenades))
                continue;
            Store8(countAt, uint32_t(count + 1));
            // Tell the other consoles, and the display of everybody at this console who plays as this player
            Call(ctx, base, object_changed, Load32(player + 40), kGrenadesChanged);
            Call(ctx, base, player_tell_picked_up_grenade, Load32(player + 40), Load32(kind + 48));
            uint32_t user = kNone;
            while (which != kNone && (user = Call(ctx, base, player_next_user_get, which, user)) != kNone)
                Call(ctx, base, chud_note_grenade, user, Load32(kind + 48));
        }
    };

    // Not where another console decides what happens
    const uint32_t player = TlsElement(ctx, kPlayers, which, kPlayerSize), unit = Load32(player + 40);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient && unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        // The rules give new grenades: +652 counts the ticks since the last ones
        if (Load8(player + 733) == kGetsGrenades)
        {
            const uint32_t ticks = Load32(player + 652);
            const double ticksPerSecond = double(Short(TlsSlot(ctx, kGameTime) + 4));
            const int32_t wait = ppc::Fctiwz(Single(ticksPerSecond * Real(kFive) + Real(kHalf)));
            Store32(player + 652, ticks + 1);
            if (int32_t(ticks) >= wait)
            {
                GiveGrenades(player, data);
                Store32(player + 652, 0);
            }
        }
        // Is the player more than half invisible now? Tell it when that changes
        const uint32_t wasInvisible = Load8(player + 706), isInvisible = Real(data + 880) > Real(kHalf) ? 1 : 0;
        Store8(player + 705, wasInvisible);
        Store8(player + 706, isInvisible);
        if (isInvisible != wasInvisible)
            CallMethod(ctx, base, engine, kTellInvisible, which);
    }

    // The colors of the armor: some rules change them, for the last one standing for example. Then the body gets them
    const bool isMatch = True(Call(ctx, base, game_engine_is_running)) && (Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) & kIsMatch) != 0;
    const uint32_t playerNow = TlsElement(ctx, kPlayers, which, kPlayerSize), body = isMatch ? Load32(playerNow + 312) : kNone;
    uint32_t last = Call(ctx, base, player_get_colors, which, playerNow + 112, body, colors, areChanged);
    if (const uint32_t unitNow = Load32(playerNow + 40); Load8(areChanged) != 0 && unitNow != kNone)
        last = Call(ctx, base, player_color_object, which, unitNow);
    return last;
})

// Somebody was killed by another player: next time the one who was killed has to wait longer until they come back, at most five times the
// growth that the rules say, and the one who did it not so long.
//   In:  r3 killer: the player who did it
//        r4 victim: the player who was killed, or kNone
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822E2F50, players_change_respawn_growth, {
    const uint32_t killer = ctx.r3.u32, victim = ctx.r4.u32;
    constexpr uint32_t kMultiplayer = 2, kRules = 568, kGrowth = 270, kExtraWait = 636;  // the growth in seconds; in a player's data, in ticks
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t game = TlsSlot(ctx, kGame), rules = Load32(game + 16) == kMultiplayer ? game + kRules : 0;
    const double growth = ToReal(Load8(rules + kGrowth)), ticksPerSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
    const int32_t amount = int32_t(ToWhole(Single(ticksPerSecond * growth + Real(kHalf))));
    if (amount <= 0)
        return ctx.r3.u32;
    const auto WaitOf = [&](uint32_t player) { return TlsElement(ctx, kPlayers, player, 880) + kExtraWait; };
    // Shorter for one, longer for the other
    const uint32_t ofKiller = WaitOf(killer);
    Store32(ofKiller, uint32_t(std::max(int32_t(Load32(ofKiller) - uint32_t(amount)), 0)));
    if (victim == kNone)
        return ctx.r3.u32;
    const uint32_t ofVictim = WaitOf(victim);
    Store32(ofVictim, uint32_t(std::min(int32_t(uint32_t(amount) + Load32(ofVictim)), amount * 5)));
    return ctx.r3.u32;
})

// In a match for flags: what does a player's display show about them? How long it takes until the own flag goes home (if they stand next to
// it), and who has which flag.
//   In:  r4 which: the player
//        r5 display: {.., +214 (byte) the clock of the flag is shown, +216 which part of the time is left, +220 the color, +224 the text, up
//          to 64 letters, .., +420 bits}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E3FF0, flag_match_draw_marks, {
    // Bits at +420 of the display
    constexpr uint32_t kTeamHasAFlag = 1, kOwnFlagIsStolen = 2, kOwnFlagIsAway = 4;
    // In the state of the match: 4 bytes for each team, how many ticks until its flag goes home; a byte for each team, bit 0: the flag is away
    constexpr uint32_t kTicksUntilHome = 63448, kFlagStates = 63540;
    constexpr uint32_t kFlagCount = 9;  // of the eight teams, and nobody's
    const uint32_t which = ctx.r4.u32, display = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 656);
    const uint32_t team = Load32(TlsElement(ctx, kPlayers, which, 880) + 312);
    const uint32_t flag = Call(ctx, base, engine_record_find, Signed16(team));
    Call(ctx, base, flag_show_sudden_death, which, display);
    if (flag != 0)
    {
        // The level's tag for matches {.., +4 texts, +16 {.., +280 the numbers for flags {.., +372 how near one has to be}}}
        const uint32_t definition = TagData(Load32(Load32(kGameGlobalsTag) + 416));
        const uint32_t texts = Load32(definition + 4), flagSettings = Load32(Load32(definition + 16) + 280);
        const uint32_t place = frame.Address(48), text = frame.Address(64);
        Call(ctx, base, object_get_origin, Load32(flag), place);
        const uint32_t ticksAt = kTicksUntilHome + Signed16(team) * 4;
        const auto IsNear = [&] {
            const double distance = Real(flagSettings + 372);
            ctx.f1.f64 = Single(distance * distance);
            return True(Call(ctx, base, player_is_near_point, which, place));
        };
        // Its time runs, and the player is there
        if (int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + ticksAt)) > 0 && IsNear())
        {
            Store16(text, 0);
            Call(ctx, base, text_list_find, Load32(texts + 68), matches::kReturningFlag, text);
            Call(ctx, base, wide_text_print, display + 224, 64u, text);
            Store8(display + 214, 1);
            // Which part of the time is left. The rules know the whole time in seconds
            const uint32_t left = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + ticksAt);
            const uint32_t whole = SignedShort(TlsSlot(ctx, kGameTime) + 4) * SignedShort(Load32(kFlagRules) + 436);
            Store64(frame.Address(32), uint64_t(int64_t(int32_t(left))));
            Store64(frame.Address(48), uint64_t(int64_t(int32_t(whole))));
            StoreFloat(display + 216, Single(ToReal(left) / ToReal(whole)));
            // The color of the team: red, green and blue from 0 to 1 become one byte each, behind 255 for "not transparent"
            const uint32_t color = frame.Address(48), number = frame.Address(32);
            Copy(color, Call(ctx, base, multiplayer_color_get, frame.Address(32), team), 12);
            uint32_t packed = 0xFF;
            for (uint32_t part = 0; part < 3; ++part)
            {
                Store32(number, ToWhole(Single(Real(color + part * 4) * Real(kMostInByte))));
                packed = packed << 8 | Load32(number);
            }
            Store32(display + 220, packed);
        }
    }

    // Does somebody have the own flag, or is it lying around?
    if (const uint32_t ownFlag = Call(ctx, base, engine_record_find, Signed16(team)); ownFlag != 0)
    {
        if (Load32(ownFlag + 12) != kNone)
            Store32(display + 420, Load32(display + 420) | kOwnFlagIsStolen);
        else if ((Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + kFlagStates + team) & 1) != 0)
            Store32(display + 420, Load32(display + 420) | kOwnFlagIsAway);
    }
    // And does somebody of the own team have one?
    for (uint32_t i = 0; i < kFlagCount; ++i)
    {
        const uint32_t record = Call(ctx, base, engine_record_find, i);
        const uint32_t carrier = record != 0 ? Load32(record + 12) : kNone;
        if (carrier != kNone && Load32(TlsElement(ctx, kPlayers, carrier, 880) + 312) == team)
        {
            Store32(display + 420, Load32(display + 420) | kTeamHasAFlag);
            break;
        }
    }
    return ctx.r3.u32;
})

// Says how much longer a round goes on. Usually the clock decides that. In matches for flags there is extra time: as long as somebody
// carries a flag, or is near their own one, the round doesn't end, and after that there are a few seconds more in which they may come back.
//   In:  r3 engine: the kind of match
//        r4 ticksLeft: ticks that are left by the clock
//        r5 countsDown: 1 = a tick has gone by, 0 = this only asks
//        r6 mayHaveExtraTime: 0 = only the clock decides
//   Out: r3 = ticks that are left; 0 = the round may end
// (name unconfirmed)
H3_REPLACE_INT(822E4F58, round_get_ticks_left, {
    // In the data of the match: {.., +63436 ticks of extra time, +63440 ticks to come back, +63444 its state (see below), +63446 the rules}
    constexpr uint32_t kExtraTicks = 63436, kTicksToComeBack = 63440, kState = 63444, kRules = 63446, kHasOneFlag = 2;
    enum : uint32_t { kExtraTimeRuns = 2, kNobodyIsNear = 4 };
    constexpr uint32_t kGetExtraSeconds = 336, kIsWithin = 348;  // places in the engine's list of functions
    constexpr uint32_t kStateChanged = 2048;
    const uint32_t engine = ctx.r3.u32, ticksLeft = ctx.r4.u32, countsDown = ctx.r5.u32, mayHaveExtraTime = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    if (!True(mayHaveExtraTime))
        return ticksLeft;
    // Extra time begins in the last tick of the round
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (Load32(match + kExtraTicks) == 0 && ticksLeft != 1)
        return ticksLeft;
    if (int16_t(CallMethod(ctx, base, engine, kGetExtraSeconds, ticksLeft, countsDown)) == 0)
        return ticksLeft;  // the rules don't allow any

    const auto TicksPerSecond = [&] { return SignedShort(TlsSlot(ctx, kGameTime) + 4); };
    const auto ChangeState = [&](uint32_t on, uint32_t off) {
        Store16(match + kState, (Load16(match + kState) | on) & ~off);
        Call(ctx, base, engine_state_note_change, kStateChanged);
    };
    const auto IsNear = [&](uint32_t which) {
        // Whoever carries a flag counts, wherever they are
        if (Call(ctx, base, player_find_weapon_of_type, which, 1u) != kNone)
            return true;
        // Else their own flag is what matters. If there is only one in the match, that belongs to nobody (team 8)
        constexpr uint32_t kPlayerSize = 880, kLastTeam = 7, kNobodysTeam = 8;
        const uint32_t settings = Load32(Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 16) + 280);
        const uint32_t player = TlsElement(ctx, kPlayers, which, kPlayerSize), team = Load32(player + 312);
        if (team > kLastTeam)
            return false;
        const bool hasOneFlag = (Load16(match + kRules) & kHasOneFlag) != 0;
        const uint32_t flag = Call(ctx, base, engine_record_find, hasOneFlag ? kNobodysTeam : Signed16(team));
        if (flag == 0)
            return false;
        ctx.f1.f64 = Real(settings + 376);
        if (True(CallMethod(ctx, base, engine, kIsWithin, Load32(flag), which)))
            return true;

        // A little farther away they count too, but only if something IS between them and the flag. One would expect the opposite
        const uint32_t playersPlace = frame.Address(24), flagsPlace = frame.Address(40), hit = frame.Address(64);
        Call(ctx, base, object_get_origin, Load32(flag), flagsPlace);
        const uint32_t body = Load32(player + 40);
        if (body == kNone)
            return false;
        Call(ctx, base, object_get_origin, body, playersPlace);
        const uint32_t functions = Load32(engine);
        Store16(hit + 32, kNone);
        ctx.f1.f64 = Real(settings + 380);
        if (!True(CallIndirect(ctx, base, Load32(functions + kIsWithin), engine, Load32(flag))))
            return false;
        const uint32_t whatStops = frame.Address(16);  // two words of bits: what can be in the way
        Store32(whatStops, 9);
        Store32(whatStops + 4, 385);
        return True(Call(ctx, base, collision_test_between, h3::native::Whole{Load64(whatStops)}, playersPlace, flagsPlace,
            Load32(player + 40), Load32(flag), hit));
    };

    // Goes through the players until one is near {+4 the list, +8 the player, +12 where in the list}
    const uint32_t walk = frame.Address(0);
    Store32(walk + 12, kNone);
    Store32(walk + 8, kNone);
    Store32(walk + 4, TlsSlot(ctx, kPlayers));
    bool isSomebodyNear = false;
    while (!isSomebodyNear && True(Call(ctx, base, players_iterator_next_active, walk)))
        isSomebodyNear = IsNear(Load32(walk + 8));

    if (!isSomebodyNear)
    {
        if ((Load16(match + kState) & kExtraTimeRuns) == 0)
            return ticksLeft;
        if ((Load16(match + kState) & kNobodyIsNear) == 0)
        {
            // The last one has just gone: they have 6 seconds to come back
            Store32(match + kTicksToComeBack, TicksPerSecond() * 6 - 1);
            ChangeState(kNobodyIsNear, 0);
        }
        else if (const uint32_t ticks = Load32(match + kTicksToComeBack); int32_t(ticks) <= 0)
            ChangeState(0, kExtraTimeRuns | kNobodyIsNear);  // too late: it is over
        else if (True(countsDown))
            Store32(match + kTicksToComeBack, ticks - 1);
        return Load32(match + kTicksToComeBack);
    }

    const uint32_t extraSeconds = CallMethod(ctx, base, engine, kGetExtraSeconds);
    if (int16_t(extraSeconds) < 0)
    {
        // The extra time has no limit. It is shown as 5 seconds that never get less
        const uint32_t ticks = TicksPerSecond() * 5;
        Store32(match + kExtraTicks, ticks);
        ChangeState(kExtraTimeRuns, kNobodyIsNear);
        return ticks;
    }
    const bool runs = (Load16(match + kState) & kExtraTimeRuns) != 0;
    ChangeState(0, kNobodyIsNear);
    if (runs)
    {
        const uint32_t ticks = Load32(match + kExtraTicks);
        if (int32_t(ticks) <= 0)
            ChangeState(0, kExtraTimeRuns);  // used up
        else if (True(countsDown))
            Store32(match + kExtraTicks, ticks - 1);
        return Load32(match + kExtraTicks);
    }
    if (ticksLeft == 0)
        return 0;
    // The extra time begins now
    ChangeState(kExtraTimeRuns, 0);
    const uint32_t current = Call(ctx, base, multiplayer_engine_get), perSecond = TicksPerSecond();
    const uint32_t seconds = CallMethod(ctx, base, current, kGetExtraSeconds);
    Store32(match + kExtraTicks, Signed16(seconds) * perSecond);
    return Load32(match + kExtraTicks);
})

// In a match for flags: does what is needed in every tick. Whoever carries the own flag is noted, and a flag that has left its place is
// marked.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E6EE0, flag_match_note_flags_away, {
    constexpr uint32_t kTeams = 9, kPlayerSize = 880;
    constexpr uint32_t kFlagStates = 63540, kIsAway = 1 << 0;  // in the state of the match, one byte for each team
    constexpr uint32_t kFlagsHaveChanged = 1024;               // what the other consoles are told
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, flags_check);
    for (uint32_t team = 0; team < kTeams; ++team)
    {
        // The flag of this team {the object, .., +8 the character that carries it, +12 the player}
        const uint32_t flag = Call(ctx, base, engine_record_find, team);
        if (flag == 0 || Load32(flag) == kNone)
            continue;
        const uint32_t player = Load32(flag + 12), character = Load32(flag + 8);
        // Somebody of the same team carries it
        if (player != kNone && character != kNone && Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 312) == team)
            Call(ctx, base, unit_begin_plain_task, character, names::kSurpriseBack);
        // Is it away from its place? It is if somebody carries it, or if it hangs on nothing, or on something of another kind than its stand
        const uint32_t state = TlsSlot(ctx, tls::kGameEngineGlobals) + kFlagStates + team;
        if ((Load8(state) & kIsAway) != 0)
            continue;
        const auto IsAtItsStand = [&] {
            const uint32_t holder = Load32(Data(ctx, Load32(flag)) + 16);
            return holder != kNone && Load8(Data(ctx, holder) + 154) != 0;
        };
        if (Load32(flag + 8) != kNone || !IsAtItsStand())
        {
            Store8(state, Load8(state) | kIsAway);
            Call(ctx, base, engine_state_note_change, kFlagsHaveChanged);
        }
    }
    return 0;
})

// In a match for the hill: shows the mark over the hill, in a color that says whose it is.
//   In:  r3 engine: the kind of match
//        r4 screen: which part of the screen, or kNone
//        r5 ownPlayer: the player whose view it is
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822E9E60, hill_match_draw_marks, {
    // In the state of the match: the hills, 100 bytes each {which shape, .., +16 how high, .., +64 the middle, .., +96 the object that marks
    // it}, and one bit for each player who is on the hill
    constexpr uint32_t kHills = 0xE18C, kPlayersOnHill = 58824;
    constexpr uint32_t kCylinder = 2, kBox = 3;  // the shapes with a height; the third one is a ball
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, ownPlayer = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t mark = frame.Address(0);

    // The marks over the heads of the players are the same in all matches
    Call(ctx, base, match_draw_player_marks, engine, screen, ownPlayer);
    const uint32_t hill = Call(ctx, base, hills_find_active, TlsSlot(ctx, tls::kGameEngineGlobals) + kHills);
    if (hill == 0)
        return ctx.r3.u32;
    const uint32_t player = screen != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (screen + 46) * 4) : kNone;
    // Something is left out for the one who stands on it
    const bool isOnIt = player != kNone && True(Call(ctx, base, player_is_in_area, player, hill));
    Store32(mark + marks::kBits, isOnIt ? 64 : 65);
    Store32(mark + marks::kObject, Load32(hill + 96));
    Store32(mark + marks::kKind, marks::kThingOrPlace);
    Store32(mark + marks::kPicture, marks::kHill);

    // Whose is it? The own team's, or that of others. While two teams are on it, or nobody, it is nobody's
    uint32_t whose = marks::kNobodys;
    if (player != kNone)
    {
        const uint32_t data = TlsElement(ctx, kPlayers, player, 880);
        const uint32_t playersOnIt = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + kPlayersOnHill);
        const uint32_t teamsOnIt = Call(ctx, base, players_get_teams, playersOnIt);
        if (Call(ctx, base, bits_count_16, teamsOnIt) == 1)
        {
            const uint32_t ownTeam = ShiftBit(Load32(data + 312));
            if ((teamsOnIt & 0xFFFF & ownTeam) != 0)
                whose = marks::kOwn;
            else if ((teamsOnIt & 0xFFFF & ~ownTeam) != 0)
                whose = marks::kOfOthers;
        }
    }
    Store32(mark + marks::kWhose, whose);
    Store16(mark + marks::kLetters, 0);
    StoreFloat(mark + marks::kHowClear, Real(kOne));

    // The mark is over the middle of the hill. If the hill has a height, half of that comes on top
    const uint32_t shape = Load32(hill);
    const double height = shape == kCylinder || shape == kBox ? Real(hill + 16) : Real(kZero);
    const uint32_t up = mark + marks::kPlace + 8;
    Copy(mark + marks::kPlace, hill + 64, 12);
    StoreFloat(up, Single(height * Real(kHalf) + Real(up)));
    marks::ShowMark(ctx, base, screen, mark);
    return ctx.r3.u32;
})

// In a match for the hill: other players are on the hill now. Tells everyone who has it, or that it is disputed.
//   In:  r3 before: which players were on it, one bit each
//        r4 now: which are on it now
// (name unconfirmed)
H3_REPLACE_INT(822EAC00, hill_match_tell_owner_change, {
    constexpr uint32_t kPlayerSize = 880;
    // The messages; with teams there is another text for each (+4)
    enum Message : uint32_t { kHasHill = match_news::king::kHillTaken, kIsDisputed = match_news::king::kHillContested, kForTeams = 4 };
    const uint32_t before = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t allBefore = Call(ctx, base, players_get_teams, before & 0xFFFF), teamsBefore = allBefore & 0xFFFF;
    const uint32_t allNow = Call(ctx, base, players_get_teams, now & 0xFFFF), teamsNow = allNow & 0xFFFF;
    if (teamsBefore == teamsNow)
        return 0;
    const auto HasTeams = [&] { return True(Call(ctx, base, engine_has_teams)); };
    const auto TeamOf = [&](uint32_t player) { return Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 312); };
    const auto Tell = [&](Message message, uint32_t player) {
        const uint32_t which = HasTeams() ? message + kForTeams : message;
        match_news::Send(ctx, base, frame.Address(64),
            { .kind = match_news::kKing, .which = which, .player = player, .team = player != kNone ? TeamOf(player) : kNone });
    };
    // Goes through all players with a body who are on the hill and in a team {the player's data, the list, their handle, ..}
    const uint32_t cursor = frame.Address(0);
    const auto BeginPlayers = [&] {
        Store32(cursor + 4, TlsSlot(ctx, kPlayers));
        Store32(cursor + 8, kNone);
        Store32(cursor + 12, kNone);
    };
    const auto NextOnHill = [&] {
        while (True(Call(ctx, base, iterator_next_skipping_unowned, cursor)))
            if (const uint32_t data = Load32(cursor); Load16(data + 784) != 0 && Load32(data + 312) < 16)
                return true;
        return false;
    };

    // Only one team is on the hill: it has it. The message names a player of this team
    if (teamsNow != 0 && (teamsNow & (teamsNow - 1)) == 0)
    {
        BeginPlayers();
        bool isFound = NextOnHill();
        while (isFound && (ShiftBit(Load32(Load32(cursor) + 312)) & teamsNow) == 0)
            isFound = NextOnHill();
        Tell(kHasHill, isFound ? Load32(cursor + 8) : kNone);
    }
    // More than one team (or player) now, and not before: all who are there hear that it is disputed
    const bool byTeams = HasTeams();
    const auto Count = [&](uint32_t teams, uint32_t players) {
        return byTeams ? Call(ctx, base, bits_count_16, teams) : Call(ctx, base, bit_count, players);
    };
    if (Count(allNow, now) < 2 || Count(allBefore, before) > 1)
        return 0;
    BeginPlayers();
    while (NextOnHill())
        Tell(kIsDisputed, Load32(cursor + 8));
    return 0;
})

// In a match for the juggernaut: chooses one if there is none, gives points if the juggernaut has reached the goal, and moves the goal
// after some time.
//   In:  r3 engine: the kind of match
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822EE508, juggernaut_match_update, {
    // In the state of the match: who is the juggernaut, whether they have reached this goal, how long until they may begin, the goals
    constexpr uint32_t kJuggernaut = 57740, kGoalIsReached = 57746, kTicksToWait = 57748, kGoals = 57752;
    // In the rules (all are single bytes): how the first one is chosen, bits, when the goal moves, the points for a goal
    constexpr uint32_t kFirstOne = 436, kRuleBits = 438, kGoalMoves = 439, kGoalPoints = 444;
    enum RuleBits : uint32_t { kRestComesBack = 1 << 1, kHasGoals = 1 << 2 };  // the first: all come back when only the juggernaut lives
    enum GoalMoves : uint32_t { kWhenReached = 9, kWithNewJuggernaut = 10 };   // 0 never, 1 to 8 after some time
    constexpr uint32_t kByChance = 0;
    constexpr uint32_t kJuggernautHasChanged = 64, kGoalHasChanged = 256;                      // what the other consoles must hear about
    constexpr uint32_t kLivesHaveChanged = 512, kWaitHasChanged = 2048;                        // the same for a player
    constexpr uint32_t kPlayerSize = 880, kHasLeft = 2, kUnit = 40;                            // of a player
    constexpr uint32_t kWaitsForLife = 632, kWaitsLonger = 644, kLives = 710;
    constexpr uint32_t kSecondsAsJuggernaut = 41, kOneSideIsLeft = 18;                         // a number of the statistics; why a round ends
    GuestFrame frame(ctx, base, 176);
    const auto State = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const auto Juggernaut = [&] { return Load32(State() + kJuggernaut); };
    const auto IsActive = [&] { return Juggernaut() != kNone && Load32(State() + kTicksToWait) == 0; };
    const auto Rule = [](uint32_t at) -> uint32_t { return Load8(Load32(kJuggernautRules) + at); };
    // Does a time that repeats itself end in this tick?
    const auto IsEvery = [&](uint32_t seconds) {
        const uint32_t time = TlsSlot(ctx, kGameTime), ticks = seconds * SignedShort(time + 4);
        return Remainder(Load32(time + 12), ticks) == 0;
    };

    if ((Rule(kRuleBits) & kHasGoals) != 0)
        Call(ctx, base, areas_find_goals_of_juggernaut, State() + kGoals);
    // All else is decided by the host
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;

    // Is the juggernaut still in the match?
    if (const uint32_t player = Juggernaut(); player != kNone
        && (Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player) == 0
            || (Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 4) & kHasLeft) != 0))
    {
        Store32(State() + kJuggernaut, kNone);
        Call(ctx, base, engine_state_note_change, kJuggernautHasChanged);
    }
    // There is none: choose one. (By other rules, the first one becomes it by a kill or a death)
    if (Juggernaut() == kNone && Rule(kFirstOne) == kByChance)
        Call(ctx, base, juggernaut_choose_by_chance);

    if ((Rule(kRuleBits) & kHasGoals) != 0)
    {
        // Have they reached the goal? Then they get points, once for each goal
        const uint32_t player = Juggernaut();
        if (IsActive() && Load8(State() + kGoalIsReached) == 0)
        {
            const uint32_t goal = Call(ctx, base, juggernaut_find_active_goal, State() + kGoals);
            if (goal != 0 && True(Call(ctx, base, player_is_in_area, player, goal)))
            {
                Call(ctx, base, player_add_points, Juggernaut(), Signed8(Rule(kGoalPoints)));
                Store8(State() + kGoalIsReached, 1);
                Call(ctx, base, engine_state_note_change, kGoalHasChanged);
                if (const uint32_t moves = Rule(kGoalMoves); moves == kWhenReached || moves == kWithNewJuggernaut)
                    Call(ctx, base, juggernaut_move_goal, 1u);
            }
        }
        // Or does it move after some time?
        static constexpr uint32_t kSeconds[] = { 0, 10, 15, 30, 60, 120, 180, 240, 300, 0, 0 };
        const uint32_t seconds = frame.Address(16);
        for (uint32_t i = 0; i < std::size(kSeconds); ++i)
            Store32(seconds + i * 4, kSeconds[i]);
        const uint32_t period = Load32(seconds + Rule(kGoalMoves) * 4);
        if (period != 0 && IsEvery(period))
            Call(ctx, base, juggernaut_move_goal, 1u);
    }

    if (IsActive() && True(Call(ctx, base, game_in_progress)))
    {
        // Are they the only one left? If the others can come back together, those who are dead don't count
        const uint32_t search = frame.Address(0), playerAt = search + 8;  // {the player's data, +4 the table, +8 the player, +12 the entry}
        const auto Begin = [&] {
            Store32(search + 12, kNone);
            Store32(playerAt, kNone);
            Store32(search + 4, TlsSlot(ctx, kPlayers));
        };
        bool isAlone = true;
        Begin();
        while (isAlone && True(Call(ctx, base, players_iterator_next_active, search)))
            if (Load32(playerAt) != Juggernaut())
                isAlone = (Rule(kRuleBits) & kRestComesBack) != 0 && Load32(Load32(search) + kUnit) == kNone;
        // With one side only there is nobody else to begin with
        if (int16_t(Call(ctx, base, engine_count_sides)) == 1)
            isAlone = false;

        if (isAlone && (Rule(kRuleBits) & kRestComesBack) != 0)
        {
            // All others come back at once. Who has no more lives gets one
            Begin();
            while (True(Call(ctx, base, players_iterator_next_active, search)))
            {
                const uint32_t player = Load32(playerAt);
                if (player == Juggernaut())
                    continue;
                const bool hasNoLives = True(Call(ctx, base, player_has_no_lives, player));
                const uint32_t data = Load32(search);
                if (hasNoLives)
                {
                    Store16(data + kLives, 1);
                    Call(ctx, base, player_rules_changed, Signed16(player), kLivesHaveChanged);
                }
                Store32(data + kWaitsForLife, 0);
                Store32(data + kWaitsLonger, 0);
                Call(ctx, base, player_rules_changed, Signed16(player), kWaitHasChanged);
            }
        }
        // Nobody can win any more: end the round
        else if (isAlone && True(Call(ctx, base, engine_round_counts)))
            Call(ctx, base, round_end, Call(ctx, base, game_engine_get_leader), 0u, kOneSideIsLeft);
    }
    // Count the seconds as the juggernaut
    if (IsActive() && IsEvery(1))
        Call(ctx, base, statistics_add, Juggernaut() & 0xFFFF, kNone, kSecondsAsJuggernaut, 1u);
    Call(ctx, base, juggernaut_count_down);
    return ctx.r3.u32;
})

// In a match for territories: shows a player whether the area where they stand is being taken, by whom, and how far that is.
//   In:  r3 engine: the kind of match
//        r4 which: the player, or kNone
//        r5 marks: gets the marks and texts
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822F0630, territory_match_draw_marks, {
    constexpr uint32_t kTerritories = 0xE18C, kTerritoryCount = 58796, kTerritorySize = 132;  // in the memory of the match
    constexpr uint32_t kFirstInPart = 58816, kFirstInWhole = 58820;
    // States of a territory at +128 while it is fought for. Which of the two is which isn't sure: only at the first one the bar blinks
    constexpr uint32_t kFoughtForBlinking = 2, kFoughtFor = 3;
    const uint32_t player = ctx.r4.u32, marks = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 720);
    const uint32_t color = frame.Address(16), values = frame.Address(32), text = frame.Address(80);
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);

    // Which of the two marks for the whole match are to be seen
    if (Load32(match + kFirstInWhole) != kNone)
        Store8(marks + 69, 1);
    else if (Load32(match + kFirstInPart) != kNone)
    {
        Store8(marks + 68, 1);
        Store8(marks + 69, Short(Load32(kTerritoryRules) + 438) > 0 ? 1 : 0);
    }
    if (player == kNone || !True(Call(ctx, base, engine_round_counts)))
        return 0;

    // In which territory {.., +100 how long each team was in it, two bytes each, .., +124 whose it is, +128 state} does the player
    // stand? If in several, then the one that their team has nearly taken
    const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880), team = Call(ctx, base, team_get_role, Load32(playerData + 312));
    const uint32_t territories = match + kTerritories, timeOfTeam = 100 + team * 2;
    uint32_t best = 0;
    for (uint32_t t = territories; t != territories + Load32(match + kTerritoryCount) * kTerritorySize; t += kTerritorySize)
        if (True(Call(ctx, base, player_is_in_area, player, t)) && (best == 0 || Load16(t + timeOfTeam) > Load16(best + timeOfTeam)))
            best = t;
    if (best == 0)
        return 0;

    // What the text can name {+0 kind of event, +4, +8 and +12 nothing, +16 player, +20 their body, +24, +28, +32, +36 which territory}
    const uint32_t texts = Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 4);
    Store32(values, 9);
    for (uint32_t i = 4; i <= 28; i += 4)
        Store32(values + i, kNone);
    Store32(values + 16, player);
    Store32(values + 20, Load32(TlsElement(ctx, kPlayers, player, 880) + 312));
    Store32(values + 32, 0);
    Store16(values + 36, uint32_t(int32_t(best - territories) / int32_t(kTerritorySize)));

    // While it is fought for: one of two texts that say so
    const uint32_t state = Load32(best + 128);
    if (state == kFoughtFor || state == kFoughtForBlinking)
    {
        Call(ctx, base, texts_copy_by_name, Load32(texts + 68), state == kFoughtFor ? matches::kCapturingTerritory : matches::kContestingTerritory,
            text);
        Call(ctx, base, text_fill_in_parts, player, text, values, 64u, marks + 224);
    }
    // And a bar that shows how far it is, if it isn't their team's already and if taking it needs any time
    const uint32_t stateNow = Load32(best + 128);
    if ((stateNow != kFoughtFor && stateNow != kFoughtForBlinking) || team == Load32(best + 124) || Short(Load32(kTerritoryRules) + 436) <= 0)
        return 0;
    // The color of the team
    Copy(color, Call(ctx, base, multiplayer_color_get, frame.Address(0), SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 16 + team * 2)), 12);
    Store8(marks + 214, 1);
    // The setting counts in steps of six seconds
    const int32_t ticks = Load16(best + timeOfTeam);
    const int32_t needed = Short(TlsSlot(ctx, kGameTime) + 4) * Short(Load32(kTerritoryRules) + 436) * 6;
    StoreFloat(marks + 216, Single(Single(double(ticks)) / Single(double(needed))));
    // In one of the two states the bar blinks. The color goes out in one number: how opaque, red, green, blue
    double shines = Real(kOne);
    if (Load32(best + 128) == kFoughtForBlinking)
    {
        Call(ctx, base, territory_get_blink);
        shines = ctx.f1.f64;
    }
    const auto ToByte = [&](double part) { return ToWhole(Single(part * Real(kMostInByte))); };
    uint32_t packed = ToByte(shines);
    for (uint32_t i = 0; i < 12; i += 4)
        packed = packed << 8 | ToByte(Real(color + i));
    Store32(marks + 220, packed);
    return 0;
})

// Fills in the number of a territory where a text says "#territory_number".
//   In:  r5 name: the word in the text
//        r6 length: how many letters it has
//        r7 facts: what happened: +36 which territory
//        r8 text: gets the number as letters
//        r9 size: how many letters fit
//   Out: r3 = how many letters were written, or 0
H3_REPLACE_INT(822F0AE8, territory_match_get_text_part, {
    const uint32_t name = ctx.r5.u32, length = ctx.r6.u32, facts = ctx.r7.u32, text = ctx.r8.u32, size = ctx.r9.u32;
    GuestFrame frame(ctx, base, 96);
    // Is it this word, and is there a territory?
    if (Call(ctx, base, game_wcsncmp, kTerritoryNumberName, name, length) != 0 || facts == 0)
        return 0;
    const uint32_t territory = SignedShort(facts + 36);
    if (territory == kNone)
        return 0;
    // Players count from 1. Without enough room it returns -1 and has filled all of it
    const uint32_t count = Call(ctx, base, usprintf_s, text, size, kDecimalNumber, territory + 1);
    return int32_t(count) >= 0 ? count : size;
})

// Takes over what a message of the host says about the territories: whose they are, how far they are taken, and which state they have.
//   In:  r3 engine: the kind of match
//        r4 changes: what is in the message: bits 0 to 5 what all matches have, 6 to 13 one for each territory, 14 to 16 three times
//        r6 message: the message {.., +44 the owners (4 bytes each), +76 how far each of the 8 teams has taken each territory (a byte each), +140
//          the states (a byte each), .., +148 the times}
//   Out: r3 = 1 if everything makes sense, else 0
H3_REPLACE_INT(822F0F50, territory_match_state_apply, {
    constexpr uint32_t kOfAllMatches = 0x3F, kFirstTerritory = 6, kFirstTime = 14;
    constexpr uint32_t kTerritories = 8, kTeams = 8, kStates = 4, kTerritorySize = 132;
    // In the state of the match: a territory {.., its owner, +4 its state, .., how far each team has taken it: in steps, and as the message says
    // it}, and the times
    constexpr uint32_t kOwner = 57864, kState = 57868, kSteps = 57840, kShares = 57856, kTimes = 58812;
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, message = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    bool isGood = true;
    if ((changes & kOfAllMatches) != 0)
        isGood = True(CallMethod(ctx, base, engine, 256, changes & kOfAllMatches, message));

    for (uint32_t i = 0; i < kTerritories; ++i)
    {
        if ((ShiftBit(kFirstTerritory + i) & changes) == 0)
            continue;
        const uint32_t owner = Load32(message + 44 + i * 4), territory = Match() + i * kTerritorySize;
        if (Load32(territory + kOwner) != owner)
        {
            // Its flag gets the color of the new owner
            Store32(territory + kOwner, owner);
            Call(ctx, base, territory_color_flag, i);
        }
        for (uint32_t team = 0; team < kTeams; ++team)
        {
            // The message counts in units of six seconds
            const uint32_t share = Load8(message + 76 + i * kTeams + team);
            Store8(territory + kShares + team, share);
            Store16(territory + kSteps + team * 2, Load16(TlsSlot(ctx, kGameTime) + 4) * share * 6);
        }
        const uint32_t state = Load8(message + 140 + i);
        if (state < kStates)
            Store32(territory + kState, state);
        else
            isGood = false;
    }
    for (uint32_t i = 0; i < 3; ++i)
        if ((changes & 1u << (kFirstTime + i)) != 0)
            Store32(Match() + kTimes + i * 4, Load32(message + 148 + i * 4));
    return isGood ? 1 : 0;
})

// In a match for territories: one tick for one area. Counts who is in it, lets it become theirs little by little, and lets that go back if nobody
// is there.
//   In:  r3 which: the territory
// (name unconfirmed)
H3_REPLACE_INT(822F1108, territory_update, {
    // 132 bytes for each area {where it is, .., +100 how far each of the eight teams is (2 bytes each), +116 the same in seconds (1 byte each),
    // +124 who owns it, +128 the state}
    constexpr uint32_t kAreas = 57740, kAreaBytes = 132, kShares = 100, kSeconds = 116, kOwner = 124, kState = 128;
    constexpr uint32_t kEmpty = 0, kClosed = 1, kContested = 2, kIsTaken = 3;  // states: nobody, nothing happens, several teams, one team takes it
    constexpr uint32_t kTeams = 8, kPlayerBytes = 880, kTimeInTerritory = 47;
    constexpr int32_t kStep = 6;  // one player for one tick
    const uint32_t which = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t area = TlsSlot(ctx, tls::kGameEngineGlobals) + kAreas + which * kAreaBytes;
    const auto IsClient = [&ctx] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    const auto DecidesHere = [&] { return True(Call(ctx, base, game_is_not_kind_four)); };
    const auto NoteChange = [&] { Call(ctx, base, engine_state_note_change, ShiftBit(which + 6)); };
    const uint32_t oldState = Load32(area + kState);
    if (oldState == kClosed)
        return Call(ctx, base, territory_color_flag, which);

    // Count the players of each team who are in it, and the teams
    const uint32_t cursor = frame.Address(16), counts = frame.Address(32);
    uint32_t teams = 0;
    FillWords(counts, 0, kTeams);
    BeginTableSearch(cursor + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, cursor)))
    {
        const uint32_t player = Load32(cursor + 8);
        if (!True(Call(ctx, base, player_is_in_area, player, area)))
            continue;
        // Once in a second: one second more in the statistics
        if (Remainder(Load32(TlsSlot(ctx, kGameTime) + 12), SignedShort(TlsSlot(ctx, kGameTime) + 4)) == 0)
            Call(ctx, base, statistics_add, uint32_t(uint16_t(player)), Load32(TlsElement(ctx, kPlayers, player, kPlayerBytes) + 312),
                kTimeInTerritory, 1u);
        const uint32_t count = counts + Call(ctx, base, team_get_role, Load32(Load32(cursor) + 312)) * 4;
        if (Load32(count) == 0)
            ++teams;
        Store32(count, Load32(count) + 1);
    }
    if (!IsClient())
    {
        if (int32_t(teams) > 1)
            Store32(area + kState, kContested);
        else if (teams == 0)
            Store32(area + kState, kEmpty);
    }

    // How far a team is, in seconds
    const auto NoteSeconds = [&](uint32_t team, uint32_t share, uint32_t ticksAt, uint32_t secondsAt) {
        const uint32_t ticks = uint32_t(int32_t(share) / kStep);
        Store64(ticksAt, uint64_t(int64_t(int32_t(ticks))));
        Store32(secondsAt, ToWhole(Single(ToReal(ticks) * Real(TlsSlot(ctx, kGameTime) + 8))));
        Store8(area + kSeconds + team, Load32(secondsAt));
    };
    for (uint32_t team = 0; team < kTeams; ++team)
    {
        const uint32_t shareAt = area + kShares + team * 2;
        const int32_t count = int32_t(Load32(counts + team * 4));
        if (count <= 0)
        {
            // Nobody of the team is there: what it had won goes down slowly
            const int32_t share = Load16(shareAt);
            if (share == 0)
                continue;
            const uint32_t less = uint32_t(std::max(share - kStep, 0));
            Store16(shareAt, less);
            if (!DecidesHere())
                continue;
            NoteSeconds(team, less, frame.Address(16), frame.Address(4));
            NoteChange();
        }
        else if (teams == 1 && team == Load32(area + kOwner))
        {
            // The team owns the area already
            if (DecidesHere())
                Store32(area + kState, kEmpty);
        }
        else if (teams == 1)
        {
            // Two players take it faster, three or more a little faster still
            if (DecidesHere())
                Store32(area + kState, kIsTaken);
            Store16(shareAt, Load16(shareAt) + (count == 2 ? 8 : count >= 3 ? 9 : kStep));
            if (!DecidesHere())
                continue;
            NoteSeconds(team, Load16(shareAt), frame.Address(8), frame.Address(0));
            // Long enough (+436 of the rules: how many seconds): the area belongs to the team
            const int32_t wanted = Short(TlsSlot(ctx, kGameTime) + 4) * Short(Load32(kTerritoryRules) + 436) * kStep;
            if (int32_t(Load16(shareAt)) >= wanted)
                Call(ctx, base, territory_take, which, team);
            NoteChange();
        }
    }
    // Tell the other consoles
    if (!IsClient() && oldState != Load32(area + kState))
        NoteChange();
    return Call(ctx, base, territory_color_flag, which);
})

// How strongly the mark of a territory shines that is being taken: goes up and down four times a second.
//   Out: f1 = 0.25 to 0.95
H3_REPLACE_DOUBLE(822F1C40, territory_get_blink, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const uint32_t now = Load32(time + 12), ticksPerSecond = SignedShort(time + 4);
    // Eight steps a second: in one it gets brighter, in the next darker again
    const double steps = Single(Single(ToReal(now) * Real(kEight)) / ToReal(ticksPerSecond));
    const uint32_t step = ToWhole(steps);
    const double part = Single(steps - ToReal(step));
    const bool getsDarker = (step & 1) != 0;
    return Single((getsDarker ? Single(Real(kOne) - part) : part) * Real(kSevenTenths) + Real(kQuarter));
})

// Clears three numbers in the results of every player when a match of this kind begins.
//   In:  r3 engine: the kind of match
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822F2580, match_clear_numbers_of_players, {
    constexpr uint32_t kKind = 81228, kResults = 0xFEA8, kResultSize = 52, kLastKind = 10;
    const uint32_t engine = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Only while a match with rules is played
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kKind), results = TlsSlot(ctx, tls::kGameEngineGlobals) + kResults;
    if (kind - 1 >= kLastKind || Load32(kGameEngines + kind * 4) == 0 || results == 0)
        return engine;
    // Go through all players
    const uint32_t walk = frame.Address(4), playerAt = walk + 4;  // {the table, the handle of the player, the place in the table}
    Store32(walk, TlsSlot(ctx, kPlayers));
    Store32(playerAt, kNone);
    Store32(walk + 8, kNone);
    while (Call(ctx, base, data_iterator_next, walk) != 0)
    {
        const uint32_t player = Load32(playerAt) & 0xFFFF;
        for (uint32_t number = 16; number <= 20; number += 2)
        {
            Store16(results + player * kResultSize + number, 0);
            Call(ctx, base, game_rules_note_change, ShiftBit(player));  // tell the other consoles that this player's results are new
        }
    }
    return 0;
})

// How long the first step of a smooth way is: long enough to arrive in time.
//   In:  r4 count: how many steps are left
//        r5 isWide: 1: up to 0.15 is reached in the last step, else up to 0.1
//        f1 distance: how far it is
//   Out: f1 = the length
// (name unconfirmed)
H3_REPLACE_DOUBLE(822F4910, smooth_step_get_length, {
    const uint32_t count = ctx.r4.u32, isWide = ctx.r5.u32;
    const double distance = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const double lastPart = Real(True(isWide) ? kThreeTwentieths : kTenth), tiny = Real(kThousandth);
    // Each step is shorter than the one before by the same amount, so the first one is twice as long as they are on average
    double length = Real(kZero);
    if (int32_t(count) > 1 && distance > lastPart)
        length = Single(Single(Single(distance - lastPart) * Real(kTwo)) / ToReal(count - 1));
    // But not less than a certain part of the way, and not less than a thousandth
    const double leastShare = Single(distance * Real(kLeastShare));
    if (leastShare > length)
        length = leastShare;
    if (!(length > tiny))
        length = tiny;
    // And not faster than 12 in a second
    const double most = Single(Real(TlsSlot(ctx, kGameTime) + 8) * Real(kTwelve));
    return length < most ? length : most;
})
