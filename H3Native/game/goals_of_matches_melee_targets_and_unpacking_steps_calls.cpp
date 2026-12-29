// What the kinds of multiplayer games do in every step (flags, hills, territories and other areas), whom a blow hits, taking ammunition,
// and steps of unpacking and of sounds.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82111810, multiplayer_object_iterator_next);
H3_GAME_FUNCTION(82130378, weapon_ammo_total);
H3_GAME_FUNCTION(82137AA8, recording_use_ended);
H3_GAME_FUNCTION(82137BD8, decoder_get_status);
H3_GAME_FUNCTION(821380E0, voice_stop);
H3_GAME_FUNCTION(821394C0, channel_stop_voice);
H3_GAME_FUNCTION(8219F058, sha1_make);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(8220AF70, player_get_colors);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(8226A598, king_hill_time);
H3_GAME_FUNCTION(82277A28, engine_forget_goal_object);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(822B24C8, collision_tree_test);
H3_GAME_FUNCTION(822E5DB0, flag_make);
H3_GAME_FUNCTION(822EA620, king_count_points);
H3_GAME_FUNCTION(822EAB60, players_get_teams);
H3_GAME_FUNCTION(822EAC00, hill_match_tell_owner_change);
H3_GAME_FUNCTION(822EAE88, hills_prepare);
H3_GAME_FUNCTION(822EAF10, hills_choose_next);
H3_GAME_FUNCTION(822EB060, hills_find_active);
H3_GAME_FUNCTION(822EB0E0, bits_count_16);
H3_GAME_FUNCTION(822EB330, areas_find_hills);
H3_GAME_FUNCTION(822FE9B8, game_area_is_on);
H3_GAME_FUNCTION(82314A50, byte_reader_next_long);
H3_GAME_FUNCTION(82314AE8, unpack_get_more_bits);
H3_GAME_FUNCTION(82314BB0, inflate_bits_read);
H3_GAME_FUNCTION(82314DB0, unpack_write_out);
H3_GAME_FUNCTION(82315408, inflate_codes_into_window);
H3_GAME_FUNCTION(82315B70, inflate_codes);
H3_GAME_FUNCTION(82316758, unpack_block);
H3_GAME_FUNCTION(82316A00, inflate_make_codes);
H3_GAME_FUNCTION(82316DC0, inflate_make_distance_codes);
H3_GAME_FUNCTION(823479C0, biped_plan_melee);
H3_GAME_FUNCTION(82347E50, melee_can_reach_target);
H3_GAME_FUNCTION(82347F68, weapon_is_energy_blade);
H3_GAME_FUNCTION(82350F90, weapon_has_infinite_ammo);
H3_GAME_FUNCTION(82351ED0, area_show);
H3_GAME_FUNCTION(82351FF8, unit_describe_body);
H3_GAME_FUNCTION(8239D880, multiplayer_color_get);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823AA930, unit_mark_parent_weapon_slot);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F458, game_abort);
H3_GAME_FUNCTION(8259FE40, SwitchToFiber);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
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
    // the state of the match {.., +57612 when the round began, .., +57740 areas, .., +58816, +58820 times, +58824 who has the hill, ..,
    // +81228 kind of game, +81232 things it is about, ..}

    // Places in the game's memory
    constexpr uint32_t kSlowestBack = 0x82001FE4;  // -0.0000001
    constexpr uint32_t kLongerBy = 0x82022510;  // 0.8
    constexpr uint32_t kHighestUp = 0x82022518;  // 0.3
    constexpr uint32_t kLittle = 0x8202490C;  // 0.0001
    constexpr uint32_t kNoWay = 0x8202989C;  // 0.000001
    constexpr uint32_t kSlowest = 0x820298A0;  // 0.0000001
    constexpr uint32_t kFarthest = 0x8202B128;  // 1.2
    constexpr uint32_t kNobodysColor = 0x8203ACA0;  // {how much it covers, red, green, blue}
    constexpr uint32_t kNear = 0x82058B64;  // 0.525: about 1.5 meters
    constexpr uint32_t kGameAreaCompare = 0x822FEA30;  // the function that compares two areas for sorting

    // Looks for areas on the map again, such as hills or goals, and puts them into a list, in the order that the map gives. An area that was in
    // the list before keeps what is known about it.
    //   areas: the list; size: how many bytes an area has {80 bytes that describe its shape, .., +96 the object that marks it, ..}; most: how
    //   many fit there. Behind them: {+0 how many there are, +4 which team they are for, +8 which kind of place, +12 which kinds of objects}
    uint32_t FindAreas(PPCContext& ctx, uint8_t* base, uint32_t areas, uint32_t size, int32_t most, uint32_t stackSize)
    {
        constexpr int32_t kMostFound = 20;
        constexpr uint32_t kObject = 96, kIsHidden = 0x10;
        const uint32_t list = areas + size * uint32_t(most);
        GuestFrame frame(ctx, base, stackSize);
        // Search all objects of the map with a part for multiplayer
        const uint32_t search = frame.Address(0), found = frame.Address(32), areaBefore = frame.Address(112);
        const uint32_t kind = Load32(list + 8), objectKinds = Load32(list + 12);
        Store32(search, 0);
        Store32(search + 24, 0x86868686);
        Store32(search + 4, kind == 0 ? kNone : kind);
        Store32(search + 8, 0);
        Store32(search + 12, objectKinds);
        Store32(search + 16, 0);
        Store32(search + 20, kNone);
        const auto IsForTeam = [&](uint32_t object) {
            // Its part for multiplayer {.., +10 (2 bytes) the team, ..}, if the object still exists
            uint32_t part = 0;
            const uint32_t objects = TlsSlot(ctx, tls::kObjects), index = object & 0xFFFF;
            if (object != kNone && int32_t(index) < int32_t(Load32(objects + 56)))
            {
                const uint32_t entry = Load32(objects + 36) * index + Load32(objects + 68), salt = SignedShort(entry);
                if (salt != 0 && salt == uint32_t(int32_t(object) >> 16) && ShiftBit(uint32_t(Load8(entry + 3))) != 0)
                    if (const uint32_t data = Load32(entry + 12); data != 0)
                        if (const uint32_t offset = SignedShort(data + 340); offset != kNone)
                            part = data + offset;
            }
            return part == 0 || Load16(part + 10) == Load32(list + 4);
        };
        int32_t count = 0;
        while (True(Call(ctx, base, multiplayer_object_iterator_next, search)) && count < kMostFound)
        {
            const uint32_t object = Load32(search + 20);
            if ((uint32_t(Load8(ObjectEntry(ctx, object) + 2)) & kIsHidden) == 0 && IsForTeam(object))
                Store32(found + uint32_t(count++) * 4, object);
        }
        // Put them into order; what doesn't fit is left out
        uint32_t leftover = Call(ctx, base, crt_sort, found, uint32_t(count), 4u, kGameAreaCompare);
        count = std::min(count, most);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t object = Load32(found + uint32_t(i) * 4), area = areas + uint32_t(i) * size;
            if (Load32(area + kObject) != object)
            {
                // Was it at another place of the list? Then change places with the area that is here now
                Call(ctx, base, memory_copy, areaBefore, area, size);
                for (int32_t k = i; k < int32_t(Load32(list)); ++k)
                {
                    const uint32_t other = areas + uint32_t(k) * size;
                    if (Load32(other + kObject) != object)
                        continue;
                    Call(ctx, base, memory_copy, area, other, size);
                    Call(ctx, base, memory_copy, other, areaBefore, size);
                    break;
                }
            }
            Store32(area + kObject, object);
            leftover = object == kNone ? object : Call(ctx, base, unit_describe_body, object, area);
        }
        Store32(list, uint32_t(count));
        return leftover;
    }
}

// Looks whether each team has exactly one flag. Flags too many, and those of teams that don't play, are taken away; missing ones are
// made.
//   Out: r3 = 1 if all was in order
H3_REPLACE_INT(822E5FB0, flags_check, {
    constexpr uint32_t kCount = 81232, kThings = 81236, kThingSize = 16, kTeams = 9, kTeamHasFlag = 344;
    GuestFrame frame(ctx, base, 208);
    // The flag of each team, and all that are too many
    const uint32_t tooMany = frame.Address(0), flags = frame.Address(32);
    for (uint32_t team = 0; team < kTeams; ++team)
        Store32(flags + team * 4, kNone);
    const auto TeamHasFlag = [&](uint32_t team) {
        const uint32_t game = EngineOfMatch(ctx);
        return True(CallMethod(ctx, base, game, kTeamHasFlag, team));
    };
    uint32_t isInOrder = 1;
    uint32_t tooManyCount = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kCount)); ++i)
    {
        const uint32_t flag = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kThings + i * kThingSize), data = Data(ctx, flag);
        // The first flag of a team that plays stays; +390 is the team
        if (TeamHasFlag(SignedShort(data + 390)))
        {
            const uint32_t flagOfTeam = flags + SignedShort(data + 390) * 4;
            if (Load32(flagOfTeam) == kNone)
            {
                Store32(flagOfTeam, flag);
                continue;
            }
        }
        isInOrder = 0;
        Store32(tooMany + tooManyCount * 4, flag);
        ++tooManyCount;
    }
    // Take away what is too much, but only now, because that changes the list
    for (uint32_t i = 0; i < tooManyCount; ++i)
    {
        const uint32_t flag = Load32(tooMany + i * 4);
        Call(ctx, base, engine_forget_goal_object, flag);
        Call(ctx, base, object_delete, flag);
    }
    // And make what is missing
    for (uint32_t team = 0; team < kTeams; ++team)
        if (TeamHasFlag(team) && Load32(flags + team * 4) == kNone)
        {
            Call(ctx, base, flag_make, team);
            isInOrder = 0;
        }
    return isInOrder;
})

// Looks for the goals on the map in a match with flags or bombs, up to 3.
//   In:  r3 areas: the list of areas, 100 bytes each
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E7208, areas_find_goals_of_flags, {
    return FindAreas(ctx, base, ctx.r3.u32, 100, 3, 288);
})

// Looks for the hills on the map, up to 10.
//   In:  r3 areas: the list of areas, 100 bytes each
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EB330, areas_find_hills, {
    return FindAreas(ctx, base, ctx.r3.u32, 100, 10, 288);
})

// Looks for the goals on the map in a match with a juggernaut, and for the havens in a match with zombies, up to 12.
//   In:  r3 areas: the list of areas, 100 bytes each
//   Out: r3 = nothing of use
H3_REPLACE_INT(822EF510, areas_find_goals_of_juggernaut, {
    return FindAreas(ctx, base, ctx.r3.u32, 100, 12, 288);
})

// Looks for the goals on the map in a match with VIPs, up to 12.
//   In:  r3 areas: the list of areas, 104 bytes each
//   Out: r3 = nothing of use
H3_REPLACE_INT(822ED920, areas_find_goals_of_vip, {
    return FindAreas(ctx, base, ctx.r3.u32, 104, 12, 288);
})

// Looks for the territories on the map, up to 8.
//   In:  r3 areas: the list of areas, 132 bytes each
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F2048, areas_find_territories, {
    return FindAreas(ctx, base, ctx.r3.u32, 132, 8, 320);
})

// Notes for the display of a player whether somebody with a ball is on their side, and whether the one that is shown to them has one.
//   In:  r4 the player
//        r5 display: what their display shows {.., +112 (byte) their side has a ball, .., +125 (byte) the other one has it, .., +136 the
//          other one: a team or a player, ..}
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E8090, oddball_note_who_has_ball, {
    constexpr uint32_t kBall = 2, kTeam = 312;
    const uint32_t player = ctx.r4.u32, display = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(0);  // {the player's data, +4 the table, +8 their handle, ..}
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    uint32_t hasNext = 0;
    while (True(hasNext = Call(ctx, base, players_iterator_next_active, search)))
    {
        const uint32_t other = Load32(search + 8);
        if (Call(ctx, base, player_find_weapon_of_type, other, kBall) == kNone)
            continue;
        // They have a ball: is it their own side?
        const uint32_t team = Load32(Load32(search) + kTeam);
        if (team == Load32(TlsElement(ctx, kPlayers, player, 880) + kTeam))
            Store8(display + 112, 1);
        else if (True(Call(ctx, base, engine_has_teams)) && team == Load32(display + 136))
            Store8(display + 125, 1);
        else if (!True(Call(ctx, base, engine_has_teams)) && other == Load32(display + 136))
            Store8(display + 125, 1);
    }
    return hasNext;
})

// Begins a round of a match for the hill: finds the hills and chooses the first one.
//   Out: r3 = 1
H3_REPLACE_INT(822E9780, king_begin_round, {
    constexpr uint32_t kHills = 57740, kTicksLeft = 58820, kInOrder = 439;
    GuestFrame frame(ctx, base, 48);
    // When the hill moves for the first time
    const uint32_t seconds = Signed16(Call(ctx, base, king_hill_time));
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + kTicksLeft, seconds * SignedShort(TlsSlot(ctx, kGameTime) + 4));
    Call(ctx, base, hills_prepare, TlsSlot(ctx, tls::kGameEngineGlobals) + kHills);
    Call(ctx, base, hills_choose_next, TlsSlot(ctx, tls::kGameEngineGlobals) + kHills, Signed8(Load8(Load32(kKingRules) + kInOrder)));
    return 1;
})

// Does one step of a match for the hill: who is on it, points, whether it moves on, and its color.
//   Out: r3 = nothing of use
H3_REPLACE_INT(822E9A10, king_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kHills = 57740, kHillCount = 58740, kHillSize = 100, kTicksLeft = 58820, kOwners = 58824, kPointsHere = 58828;
    constexpr uint32_t kOnHill = 784, kInOrder = 439, kPlayerCount = 16, kTeamCount = 8;
    enum { kSayOwners = 0x40, kSayTime = 0x80 };                 // what a film must know
    GuestFrame frame(ctx, base, 208);
    const uint32_t color = frame.Address(32), search = frame.Address(32), event = frame.Address(48);
    if (Load8(TlsSlot(ctx, kGame) + 63528) == 0 && Load8(TlsSlot(ctx, kGame) + 20) != h3::native::simulation::kClient)
    {
        // Who is on the hill now? One bit for each player
        Store32(search + 12, kNone);
        Store32(search + 8, kNone);
        Store32(search + 4, TlsSlot(ctx, kPlayers));
        uint32_t players = 0;
        while (True(Call(ctx, base, iterator_next_skipping_unowned, search)))
            if (Load16(Load32(search) + kOnHill) != 0)
                players = uint32_t(uint16_t(players | ShiftBit(uint32_t(uint16_t(Load32(search + 8))))));
        const uint32_t before = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + kOwners);
        if (players != before)
        {
            Call(ctx, base, hill_match_tell_owner_change, before, players);
            Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + kOwners, players);
            Call(ctx, base, engine_state_note_change, uint32_t(kSayOwners));
        }
        Call(ctx, base, king_count_points);
        // Does the hill move, and is it time for that?
        if (int16_t(Call(ctx, base, king_hill_time)) != 0)
        {
            const uint32_t left = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kTicksLeft) - 1;
            Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + kTicksLeft, left);
            if (int32_t(left) <= 0)
            {
                const uint32_t seconds = Signed16(Call(ctx, base, king_hill_time));
                Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + kTicksLeft, seconds * SignedShort(TlsSlot(ctx, kGameTime) + 4));
                Call(ctx, base, hills_choose_next, TlsSlot(ctx, tls::kGameEngineGlobals) + kHills, Signed8(Load8(Load32(kKingRules) + kInOrder)));
                // Tell everybody
                match_news::Send(ctx, base, event, { .kind = match_news::kKing, .which = match_news::king::kHillHasMoved });
                const uint32_t points = TlsSlot(ctx, tls::kGameEngineGlobals) + kPointsHere;
                for (uint32_t i = 0; i < kPlayerCount; ++i)
                    Store32(points + i * 4, 0);
            }
            Call(ctx, base, engine_state_note_change, uint32_t(kSayTime));
        }
    }
    Call(ctx, base, areas_find_hills, TlsSlot(ctx, tls::kGameEngineGlobals) + kHills);

    // The color of the hill: that of the only player or the only team on it, or else a color of its own
    const uint32_t owners = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + kOwners);
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(color + i, Load32(kNobodysColor + i));
    const auto SetColor = [&](uint32_t from) {
        StoreFloat(color, Real(kOne));
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(color + 4 + i, Load32(from + i));
    };
    const uint32_t teams = Call(ctx, base, players_get_teams, owners);
    // Only one player, or only one team?
    if (std::popcount(owners) == 1 || Call(ctx, base, bits_count_16, teams) == 1)
    {
        if (True(Call(ctx, base, engine_has_teams)))
        {
            for (uint32_t team = 0; team < kTeamCount; ++team)
                if ((ShiftBit(team) & uint32_t(uint16_t(teams))) != 0)
                {
                    Call(ctx, base, multiplayer_color_get, frame.Address(8), team);
                    SetColor(frame.Address(8));
                    break;
                }
        }
        else
        {
            const uint32_t index = uint32_t(std::bit_width(owners | 1)) - 1, players = TlsSlot(ctx, kPlayers);
            const uint32_t player = uint32_t(Load16(Load32(players + 36) * index + Load32(players + 68))) << 16 | index;
            if (player != kNone)
            {
                Call(ctx, base, player_get_colors, player, TlsElement(ctx, kPlayers, player, 880) + 112, kNone, frame.Address(96),
                    frame.Address(0));
                SetColor(frame.Address(96));
            }
        }
    }
    const uint32_t hills = TlsSlot(ctx, tls::kGameEngineGlobals) + kHills, active = Call(ctx, base, hills_find_active, hills);
    if (active == 0)
        return active;
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(active + 80 + i, Load32(color + i));
    // Draw the hills that are switched on
    uint32_t leftover = active;
    for (uint32_t hill = hills; hill != Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kHillCount) * kHillSize + hills; hill += kHillSize)
    {
        leftover = Call(ctx, base, game_area_is_on, hill);
        if (True(leftover))
            leftover = Call(ctx, base, area_show, hill, hill + 80, Load32(hill + 96));
    }
    return leftover;
})

// Decides in each step of a match for territories whether the round is nearly over: when its time is up, or one side has all of them,
// while somebody is just taking one. Then the attack may go on for some more time, but it ends six seconds after nobody takes one any
// more.
//   In:  r3 leftover: comes back when there is nothing to do
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F14A8, territories_update_last_attack, {
    // A territory: {.., +124 whose it is (8 = nobody's), +128 how it goes with it: 0 it can be taken, 2 or 3 somebody is taking it}
    constexpr uint32_t kTerritories = 57740, kCount = 58796, kSize = 132, kOwner = 124, kState = 128;
    constexpr uint32_t kRoundBegan = 57612, kTicksOfAttack = 58816, kTicksOfWait = 58820;
    constexpr uint32_t kRoundMinutes = 257, kLastAttackSeconds = 438, kNobody = 8, kWaitSeconds = 6;
    enum { kSayAttack = 0x8000, kSayWait = 0x10000 };  // what a film must know
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const auto Match = [&](uint32_t place) { return TlsSlot(ctx, tls::kGameEngineGlobals) + place; };
    const auto TicksPerSecond = [&] { return SignedShort(TlsSlot(ctx, kGameTime) + 4); };
    const uint32_t first = Match(kTerritories);
    const auto End = [&] { return Load32(Match(kCount)) * kSize + first; };
    bool isAttacked = false;
    for (uint32_t territory = first; territory != End(); territory += kSize)
        if (const uint32_t state = Load32(territory + kState); state == 2 || state == 3)
            isAttacked = true;

    // Nobody has taken one for a moment: when that takes too long, the attack is over
    if (const uint32_t wait = Load32(Match(kTicksOfWait)); wait != kNone)
    {
        if (isAttacked)
        {
            Store32(Match(kTicksOfWait), kNone);
            return Call(ctx, base, engine_state_note_change, uint32_t(kSayWait));
        }
        Store32(Match(kTicksOfWait), wait - 1);
        const uint32_t result = Call(ctx, base, engine_state_note_change, uint32_t(kSayWait));
        if (Load32(Match(kTicksOfWait)) != kNone)
            return result;
        Store32(Match(kTicksOfAttack), kNone);
        return Call(ctx, base, engine_state_note_change, uint32_t(kSayAttack));
    }
    // The last attack is on: count its time down
    if (const uint32_t left = Load32(Match(kTicksOfAttack)); left != kNone)
    {
        uint32_t result = leftover;
        if (Short(Load32(kTerritoryRules) + kLastAttackSeconds) > 0)
        {
            Store32(Match(kTicksOfAttack), left - 1);
            result = Call(ctx, base, engine_state_note_change, uint32_t(kSayAttack));
        }
        if (isAttacked)
            return result;
        Store32(Match(kTicksOfWait), TicksPerSecond() * kWaitSeconds - 1);
        return Call(ctx, base, engine_state_note_change, uint32_t(kSayWait));
    }

    // Does it begin now?
    uint32_t rules = Load32(kTerritoryRules);
    if (Load16(rules + kLastAttackSeconds) == 0 || !isAttacked)
        return leftover;
    const auto BeginLastAttack = [&] {
        Store32(Match(kTicksOfAttack), uint32_t(std::max(0, int32_t(TicksPerSecond() * SignedShort(rules + kLastAttackSeconds)))));
        return Call(ctx, base, engine_state_note_change, uint32_t(kSayAttack));
    };
    const uint32_t minutesAt = RulesOfMatch(ctx) + kRoundMinutes + 4;
    const uint32_t ticks = uint32_t(std::max(0, int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(Match(kRoundBegan)))));
    if (Load8(rules + kRoundMinutes) != 0 && TicksPerSecond() * uint32_t(Load8(minutesAt)) * 60 == ticks)
    {
        // The time of the round is up: from now on no other territory can be taken
        for (uint32_t territory = first; territory != End(); territory += kSize)
            if (Load32(territory + kState) == 0)
            {
                Store32(territory + kState, 1);
                Call(ctx, base, engine_state_note_change, ShiftBit((territory - first) / kSize + 6));
            }
        rules = Load32(kTerritoryRules);
        return BeginLastAttack();
    }
    // Or one side has all of them. When only one side attacks, those who defend always have them at the beginning
    const uint32_t end = End();
    if (first == end)
        return leftover;
    const uint32_t owner = Load32(first + kOwner);
    if (owner == kNobody)
        return leftover;
    for (uint32_t territory = first; territory != end; territory += kSize)
        if (const uint32_t its = Load32(territory + kOwner); its != owner || ((uint32_t(Load16(rules + 432)) & 1) != 0 && its == 0))
            return leftover;
    return BeginLastAttack();
})

// Makes the speed that a push gives to a body smaller when it is much faster than what pushed it, or goes up too fast.
//   In:  r3 push: {.., +28 the speed of what pushed, ..}
//        r4 speed: the new speed of the body; is changed
//   Out: r3 = 1 if it was changed
H3_REPLACE_INT(822F4AC8, push_limit_speed, {
    const uint32_t push = ctx.r3.u32, speed = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t toOwn = frame.Address(0), before = frame.Address(16), own = push + 28;
    const auto Length = [](uint32_t at) {
        const double x = Real(at), y = Real(at + 4), z = Real(at + 8);
        return Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
    };
    uint32_t wasChanged = 0;
    // Not much faster than what pushed it
    const double length = Length(speed), limit = Single(Length(own) + Real(kLongerBy));
    if (length > limit)
    {
        const double share = Single(limit / length);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(speed + i, Single(Real(speed + i) * share));
        wasChanged = 1;
    }
    // Nor too far away from its speed, in any direction
    for (uint32_t i = 0; i < 12; i += 4)
    {
        StoreFloat(toOwn + i, Single(Real(own + i) - Real(speed + i)));
        Store32(before + i, Load32(speed + i));
    }
    Call(ctx, base, vector3d_normalize, toOwn);
    const double distance = ctx.f1.f64, farthest = Real(kFarthest);
    if (distance > farthest)
    {
        // Bring it nearer, but not so far that it goes the other way: not farther than it goes against that direction now
        const double tooFar = Single(distance - farthest);
        const double z = Single(Real(before + 8) * Real(toOwn + 8));
        const double against = -Single(Real(before + 4) * Real(toOwn + 4) + Single(Real(before) * Real(toOwn) + z));
        const double back = against > tooFar ? tooFar : against;
        if (back > Real(kZero))
        {
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(speed + i, Single(Real(toOwn + i) * back + Real(before + i)));
            wasChanged = 1;
        }
    }
    // Upwards only a little faster
    const double ownUp = Real(own + 8), highestUp = Real(kHighestUp);
    if (!(Single(Real(speed + 8) - ownUp) > highestUp))
        return wasChanged;
    StoreFloat(speed + 8, Single(ownUp + highestUp));
    return 1;
})

// Ends the sound of a channel.
//   In:  r3 channel: the channel {(2 bytes) the upper 4 bits are its state: 0 free, .., +2 (2 bytes) marks, .., +12 its voice}
//   Out: r3 = nothing of use
H3_REPLACE_INT(822FA1E0, sound_channel_end, {
    enum { kStateShift = 12, kFree = 0, kWaits = 3, kPlays = 1 };
    const uint32_t channel = ctx.r3.u32, bits = Load16(channel), marks = channel + 2;
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = uint32_t(int32_t(int16_t(bits)) >> kStateShift);
    // Nothing to end
    if (state == kFree)
        return channel;
    // It didn't wait for nothing: it counts as if it had played
    if (state == kWaits)
        Store16(channel, (bits & 0xFFF) | kPlays << kStateShift);
    Store16(marks, uint32_t(Load16(marks)) | 8);
    const uint32_t result = Call(ctx, base, voice_stop, Load32(channel + 12), 0u);
    // It has ended, and nothing waits any more
    Store16(marks, (uint32_t(Load16(marks)) | 4) & 0xFF7F);
    return result;
})

// Frees the recordings that a channel doesn't need any more, and the channel itself when its sound is over.
//   In:  r3 channel: the channel {(2 bytes) bits 3 to 5 how many recordings it still needs, bits 6 to 8 how many it holds, bits 12 to 15
//          its state, +4 and +8 the recordings, +12 its voice}
//   Out: r3 = nothing of use
H3_REPLACE_INT(822FA310, sound_channel_update, {
    constexpr int32_t kNeeded = 3, kHeld = 6, kState = 12;
    constexpr uint32_t kStates[3] = { 1, 4, 5 };  // the state for 0, 1 and 2 recordings that it still holds
    const uint32_t channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Count = [&](int32_t firstBit) { return int32_t(SignedShort(channel) << (29 - firstBit)) >> 29; };
    // Free the recordings that it doesn't need any more
    while (Count(kHeld) > Count(kNeeded))
    {
        Call(ctx, base, recording_use_ended, Load32(channel + uint32_t(Count(kHeld)) * 4));
        const uint32_t fewer = uint32_t(Count(kHeld) - 1) & 7;
        Store16(channel, (SignedShort(channel) & ~(7u << kHeld)) | fewer << kHeld);
    }
    const uint32_t bits = SignedShort(channel), voice = Load32(channel + 12);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(frame.Address(8) + i * 4, kStates[i]);
    const uint32_t state = Load32(frame.Address(8) + uint32_t(Count(kHeld)) * 4);
    Store16(channel, (bits & 0xFFF) | state << kState);
    // Is it still playing, or has it no voice yet?
    const uint32_t result = Call(ctx, base, decoder_get_status, voice, frame.Address(0));
    if ((uint32_t(Load8(frame.Address(0))) & 7) != 0 || int32_t(int16_t(Load16(channel))) >> kState <= 1)
        return result;
    return Call(ctx, base, channel_stop_voice, channel);
})

// Makes check sums of the first and the last 1024 bytes of some data, which is quicker than one of all of it.
//   In:  r3 the data
//        r4 size: how many bytes
//        r6 out: gets {+0 none, +4 20 bytes with 0, +24 the sum of the beginning, +44 that of the end}
//   Out: r3 = 1 if both could be made
H3_REPLACE_INT(822FFB18, data_make_check_sums_of_ends, {
    constexpr uint32_t kMost = 1024;
    const uint32_t data = ctx.r3.u32, size = ctx.r4.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(out, kNone);
    Call(ctx, base, memory_fill, out + 4, 0u, 20u);
    // Data that are shorter than that are summed up twice
    const uint32_t part = std::min(size, kMost);
    const bool hasFirst = True(Call(ctx, base, sha1_make, data, part, 1u, out + 24));
    const bool hasLast = True(Call(ctx, base, sha1_make, data + size - part, part, 1u, out + 44));
    return hasFirst && hasLast ? 1 : 0;
})

// Makes the codes of a block ready for use, and then unpacks the block with them.
//   In:  r3 stream: the state of unpacking {.., +16 and +304 how long each code is, +356 .. the tables, .., +38956 (byte) bits: 0x40 the
//          window is needed}
//   Out: r3 = nothing of use
H3_REPLACE_INT(823163B8, inflate_make_codes_and_unpack, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, inflate_make_codes, stream, stream + 16, stream + 356, stream + 3428);
    Call(ctx, base, inflate_make_distance_codes, stream, stream + 304, stream + 1380, stream + 5732);
    if ((uint32_t(Load8(stream + 38956)) & 0x40) != 0)
        return Call(ctx, base, inflate_codes_into_window, stream);
    return Call(ctx, base, inflate_codes, stream);
})

// Unpacks a whole stream, block after block, and then gives control back for good. This runs in a fiber.
//   In:  r3 stream: the state of unpacking {+0 the next 64 bits, +8 how many of them count, less 32, +12 .., .., +6140 to +6152 places
//          and numbers of bytes read, +6164 .., +6172 1 = finished, +6180 the fiber that has started it}
//   Out: r3 = nothing: it doesn't come back
H3_REPLACE_INT(823168C0, inflate_run, {
    const uint32_t stream = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The first 64 bits, in two halves
    const uint32_t firstBits = Call(ctx, base, byte_reader_next_long, stream);
    Store64(stream, uint64_t(firstBits));
    const uint32_t nextBits = Call(ctx, base, byte_reader_next_long, stream);
    Store32(stream + 8, 32);
    Store64(stream, uint64_t(nextBits) << 32 | Load64(stream));
    // Block after block; one bit says whether it is the last one
    uint32_t isLast = 0;
    do
    {
        isLast = Call(ctx, base, inflate_bits_read, stream, 1u);
        Call(ctx, base, unpack_block, stream);
    } while (isLast == 0);
    // The rest out of the window
    if ((Load8(stream + 38956) & 0x40) != 0)
        Call(ctx, base, unpack_write_out, stream);
    // Leave out the bits up to the next whole byte
    const uint32_t count = Load32(stream + 8), partOfByte = count & 7;
    Store32(stream + 8, count - partOfByte);
    Store64(stream, ppc::Srd(Load64(stream), partOfByte));
    if (int32_t(count - partOfByte) < 0)
        Call(ctx, base, unpack_get_more_bits, stream);
    // Tell how much is left, and that bytes read too early were not used
    const uint32_t bytesInBits = uint32_t(int32_t(Load32(stream + 8) + 32) >> 3), bytesTooFar = Load32(stream + 12);
    const uint32_t leftAt = Load32(stream + 6140), writtenAt = Load32(stream + 6144);
    Store32(leftAt, Load32(leftAt) - Load32(stream + 6152));
    Store32(leftAt, Load32(leftAt) - (bytesInBits - bytesTooFar));
    Store32(writtenAt, Load32(writtenAt) - Load32(stream + 6164));
    Store32(stream + 6172, 1);
    // Back to the one who has started this fiber. Nobody goes on with it afterwards; otherwise the program ends
    const uint32_t starter = Load32(stream + 6180);
    if (starter != 0)
        Call(ctx, base, SwitchToFiber, starter);
    return Call(ctx, base, game_abort);
})

// Finds in which part of the level, and in which of its rooms ("clusters"), a place is. A small ball around the place counts.
//   In:  r4 position: the place
//        f1 radius: how large the ball is
//        r6 out: gets {(byte) the part, +1 (byte) the room, +2 (2 bytes) the leaf of the tree}
//   Out: r3 = 1 if one was found
H3_REPLACE_INT(82332470, level_find_cluster_near, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPartSize = 108, kFoundCount = 0, kFirstLeaf = 1028;
    const uint32_t position = ctx.r4.u32, out = ctx.r6.u32;
    const double radius = ctx.f1.f64;
    GuestFrame frame(ctx, base, 7280);
    const uint32_t found = frame.Address(16);
    for (uint32_t loaded = Load32(kActiveParts); loaded != 0; loaded &= loaded - 1)
    {
        const uint32_t part = uint32_t(std::countr_zero(loaded));
        ctx.f1.f64 = radius;
        // Each thread has its own list of trees, one for each part
        const uint32_t tree = Load32(kStructureTable + (TlsSlot(ctx, tls::kThreadIndex) * 64 + part) * 4);
        Call(ctx, base, collision_tree_test, tree, 5u, 0u, 0u, position, 0u, found);
        // It isn't in this part
        if (Load32(found + kFoundCount) == 0)
            continue;
        const uint32_t leaf = Load32(found + kFirstLeaf);
        Store16(out + 2, leaf);
        if (leaf == kNone)
        {
            Store16(out, kNone);
            return 1;
        }
        // The part's own tag tells for each leaf to which room it belongs
        const uint32_t partTag = Load32(Load32(Load32(kScenario) + 24) + part * kPartSize + 12);
        const uint32_t room = Load8(Load32(TagData(partTag) + 52) + leaf);
        Store16(out, (part & 0xFF) << 8 | room);
        return 1;
    }
    return 0;
})

// Chooses which of two others somebody hits with a blow: one that they can reach; of both, the one that is more in front of them if both
// are near, else the nearer one.
//   In:  r3 biped: who hits
//        r4 first: one of the others
//        r5 second: the other one, or kNone
//   Out: r3 = the one who is hit, or kNone
H3_REPLACE_INT(823477E8, melee_choose_target, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kDistance = 4, kAngle = 24;
    const uint32_t biped = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    GuestFrame frame(ctx, base, 208);
    // Which weapon do they hold? A sword reaches farther
    const uint32_t data = Data(ctx, biped), looksTo = data + 424;
    const uint32_t weaponSlot = Signed8(Load8(data + 602));
    const uint32_t weapon = weaponSlot != kNone ? Load32(data + 608 + weaponSlot * 4) : kNone;
    const uint32_t isSword = Call(ctx, base, weapon_is_energy_blade, weapon);
    // Only one to choose from
    if (second == kNone)
    {
        const uint32_t plan = frame.Address(0);
        Call(ctx, base, biped_plan_melee, biped, first, looksTo, plan);
        return True(Call(ctx, base, melee_can_reach_target, plan, isSword, 0u)) ? first : kNone;
    }
    const uint32_t planOfFirst = frame.Address(80), planOfSecond = frame.Address(0);
    Call(ctx, base, biped_plan_melee, biped, first, looksTo, planOfFirst);
    Call(ctx, base, biped_plan_melee, biped, second, looksTo, planOfSecond);
    const bool reachesFirst = True(Call(ctx, base, melee_can_reach_target, planOfFirst, isSword, 0u));
    const bool reachesSecond = True(Call(ctx, base, melee_can_reach_target, planOfSecond, isSword, 0u));
    if (!reachesFirst || !reachesSecond)
        return reachesFirst ? first : reachesSecond ? second : kNone;
    // Both: who is more in front, or nearer?
    const double distance = Real(planOfFirst + kDistance), distanceToo = Real(planOfSecond + kDistance), near = Real(kNear);
    if (distance < near && distanceToo < near)
        return std::fabs(Real(planOfFirst + kAngle)) < std::fabs(Real(planOfSecond + kAngle)) ? first : second;
    return distance < distanceToo ? first : second;
})

// Takes rounds of ammunition out of a weapon, and when it hasn't enough, out of the other weapons of the same kind that the same unit carries.
//   In:  r3 the weapon
//        r4 magazine: which of its magazines
//        r5 wanted: how many
//   Out: r3 = 1 if there were enough
H3_REPLACE_INT(8234AA38, weapon_take_rounds, {
    const uint32_t weapon = ctx.r3.u32, magazine = ctx.r4.u32, wanted = ctx.r5.u32;
    constexpr uint32_t kRounds = 570, kMagazineBytes = 24, kCarried = 4;  // in a weapon's data; in a unit's
    GuestFrame frame(ctx, base, 112);
    const uint32_t weaponData = Data(ctx, weapon);
    if (int32_t(Call(ctx, base, weapon_ammo_total, weapon, magazine, 0u)) < int32_t(wanted))
        return 0;
    // Which other weapons have given some, and how many (nobody reads these notes)
    const uint32_t givers = frame.Address(0), gifts = frame.Address(16);
    FillWords(givers, kNone, kCarried);
    SetToZero(gifts, kCarried * 4);
    // Takes as many as there are, up to a number
    const auto Take = [&](uint32_t data, uint32_t most) {
        const uint32_t roundsAt = data + magazine * kMagazineBytes + kRounds, left = SignedShort(roundsAt);
        const uint32_t now = uint32_t(std::min(int32_t(most), int32_t(left)));
        return std::pair(roundsAt, now);
    };
    // First out of the weapon itself
    uint32_t taken = 0;
    if (!True(Call(ctx, base, weapon_has_infinite_ammo, weapon)) && int32_t(magazine) >= 0
        && int32_t(magazine) < int32_t(Load32(TagData(Load32(weaponData)) + 1092)))
    {
        const auto [roundsAt, now] = Take(weaponData, wanted);
        Store16(roundsAt, SignedShort(roundsAt) - now);
        Call(ctx, base, unit_mark_parent_weapon_slot, weapon);
        if (int32_t(now) > 0)
            Call(ctx, base, object_wake, weapon);
        taken = now;
    }
    // Not enough: look at the four weapons that the unit carries
    const uint32_t unit = Load32(weaponData + 364);
    if (unit == kNone || int32_t(taken) >= int32_t(wanted))
        return 1;
    const uint32_t carried = Data(ctx, unit) + 608;
    for (uint32_t slot = 0; slot < kCarried; ++slot)
    {
        // Another one of the same kind
        const uint32_t other = Load32(carried + slot * 4);
        if (other == kNone || other == weapon || Load32(Data(ctx, other)) != Load32(weaponData))
            continue;
        const auto [roundsAt, now] = Take(Data(ctx, other), wanted - taken);
        if (int32_t(now) <= 0)
            continue;
        Store16(roundsAt, SignedShort(roundsAt) - now);
        Store32(givers + slot * 4, other);
        Store32(gifts + slot * 4, now);
        Call(ctx, base, unit_mark_parent_weapon_slot, other);
        taken += now;
    }
    return 1;
})

// Could a weapon have fired again already? The one who runs a multiplayer game checks this when another console says that somebody has
// fired: not faster than the weapon can, but a little too early is allowed.
//   In:  r3 the weapon
//        r4 barrel: which of its barrels
//        r5 shotsOut: gets how many shots it has fired in a row, or 0
//        r6 waitedOut: gets how long it has waited, if that was too short, or 0
//        r7 waitOut: gets how long it must wait, or 0
//        r8 sinceOut: gets how long the last shot was ago, if that was too short, or 0
//        r9 betweenOut: gets how much time must be between shots, or 0
//   Out: r3 = 1 if it is fine, 0 if it is too early
H3_REPLACE_INT(8234BCF0, weapon_shot_is_too_early, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Of each barrel, in the weapon: {+436 (byte) ticks since the last shot, +437 (byte) what it does: 2 and 3 it waits, +438 (2 bytes) for how
    // many ticks, .., +442 (2 bytes) shots in a row, .., +452 how fast it fires now, 0 to 1, ..}; and in its tag: {.., +4 and +8 shots in a
    // second, slowest and fastest, .., +32 how many seconds it waits, +36 which share of it doesn't count, ..}
    constexpr uint32_t kBarrelSize = 52, kTagBarrelSize = 308, kBarrels = 1120;
    const uint32_t weapon = ctx.r3.u32, barrel = Signed16(ctx.r4.u32), shotsOut = ctx.r5.u32, waitedOut = ctx.r6.u32, waitOut = ctx.r7.u32,
                   sinceOut = ctx.r8.u32, betweenOut = ctx.r9.u32;
    GuestFrame frame(ctx, base, 48);
    const double ticksPerSecond = double(Short(TlsSlot(ctx, kGameTime) + 4));
    const double share = Real(kShotTooEarlyShare), one = Real(kOne), zero = Real(kZero), little = Real(kLittle);
    const uint32_t data = Data(ctx, weapon), state = data + barrel * kBarrelSize;
    if (shotsOut != 0)
        Store32(shotsOut, Load16(state + 442));
    const uint32_t definition = TagData(Load32(data));
    const uint32_t settings = Load32(definition + kBarrels) + barrel * kTagBarrelSize;
    const double allowed = Single(ticksPerSecond * Real(kShotTooEarlySeconds));
    uint32_t isFine = 1;
    // It waits after its shots: long enough?
    const uint32_t does = Load8(state + 437);
    const double wait = Single(Single(one - Real(settings + 36)) * Single(Real(settings + 32) * ticksPerSecond));
    if ((does == 2 || does == 3) && !(Single(wait - allowed) < little))
    {
        const uint32_t waited = SignedShort(state + 438);
        if (!(double(int32_t(waited)) < Single(Single(one - share) * wait)))
        {
            if (waitedOut != 0)
                Store32(waitedOut, waited);
            if (waitOut != 0)
                Store32(waitOut, ToWhole(wait));
            isFine = 0;
        }
    }
    // How many ticks are between two shots? Some weapons fire slower or faster as they get hot
    const double slowest = Real(settings + 4);
    const double shots = Single(Single(Real(settings + 8) - slowest) * Real(state + 452) + slowest);
    double between = shots > little ? Single(ticksPerSecond / shots) : zero;
    if (const double byHeat = Real(definition + 948); byHeat > zero)
        between = Single(Single(Real(data + 400) * byHeat + one) * between);
    if (Load16(state + 442) == 0 || Single(between - allowed) < little)
        return isFine;
    const uint32_t since = Signed8(Load8(state + 436));
    if (!(Single(double(int32_t(since)) + one) < Single(between * share)))
        return isFine;
    if (sinceOut != 0)
        Store32(sinceOut, since);
    if (betweenOut != 0)
        Store32(betweenOut, ToWhole(between));
    return 0;
})

// Plans how a number (such as how far a door is open) goes to a new value in a given time: it gets faster, keeps its speed, and gets
// slower.
//   In:  r3 plan: the plan {+0 the value now, +4 its speed now, +8 how many seconds are left, +12 how many are left when it has its full
//          speed, +16 .. when it gets slower, +20 the full speed, +24 the speed at the end, +28 the value at the end}; is made anew
//        f1 end: the value at the end, 0 to 1
//        f2 seconds: how long it takes
//        f3 speedingUp: how long it gets faster
//        f4 slowingDown: how long it gets slower
//        f5 speedNow: its speed now
//        f6 speedAtEnd: its speed at the end
//   Out: r3 = nothing of use
H3_REPLACE_INT(82359438, movement_plan_make, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kNow = 0, kSpeed = 4, kLeft = 8, kLeftAtFull = 12, kLeftAtSlowing = 16, kFullSpeed = 20, kEndSpeed = 24, kEnd = 28 };
    const uint32_t plan = ctx.r3.u32;
    const double speedNow = ctx.f5.f64, speedAtEnd = ctx.f6.f64;
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const auto NotNegative = [&](double number) { return number > zero ? number : zero; };
    const auto ToShare = [&](double number) { return number > zero ? (number < one ? number : one) : zero; };
    // The two parts at the beginning and at the end can't be longer than the whole
    const double end = ToShare(ctx.f1.f64), seconds = NotNegative(ctx.f2.f64);
    double speedingUp = NotNegative(ctx.f3.f64), slowingDown = NotNegative(ctx.f4.f64);
    if (speedingUp > seconds)
        speedingUp = seconds;
    const double leftAtFull = Single(seconds - speedingUp);
    if (!(leftAtFull > slowingDown))
        slowingDown = leftAtFull;
    const double now = ToShare(Real(plan)), way = Single(end - now);
    const auto Fill = [&](std::initializer_list<double> numbers) {
        uint32_t at = plan;
        for (const double number : numbers)
        {
            StoreFloat(at, number);
            at += 4;
        }
    };
    // No time or no way: it is there at once
    if (std::fabs(seconds) < Real(kLittle) || std::fabs(way) < Real(kNoWay))
    {
        Fill({ end, speedAtEnd, zero, zero, zero, zero, zero, end });
        return ctx.r3.u32;
    }
    // While it speeds up or slows down, it has the middle of both speeds. That gives the full speed with which it goes just as far as the way is
    const double upHalf = Single(speedingUp * half), downHalf = Single(slowingDown * half);
    const double time = Single(Single(Single(leftAtFull - slowingDown) + downHalf) + upHalf);
    const double full = time != zero ? Single(-Single(downHalf * speedAtEnd - -Single(upHalf * speedNow - way)) / time) : Single(way / seconds);
    Fill({ now, speedNow, seconds, leftAtFull, slowingDown, full, speedAtEnd, end });
    // Never quite 0, so that it is still known in which direction it goes
    if (const double slowest = Real(kSlowest); std::fabs(full) < slowest)
        StoreFloat(plan + kFullSpeed, !(full < zero) ? slowest : Real(kSlowestBack));
    return ctx.r3.u32;
})
