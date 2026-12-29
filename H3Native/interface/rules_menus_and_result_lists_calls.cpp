// Functions for the menus with the rules of a game, for the lists with the results of a match and of a mission, and for its medals.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_statistics_layout.h"
#include "interface/list_columns.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/menu_names.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game\'s own names for parts, animations and values

H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(82247260, statistics_sum_for_weapons);
H3_GAME_FUNCTION(8229A978, place_get_text);
H3_GAME_FUNCTION(8229AA38, engine_get_result_text);
H3_GAME_FUNCTION(8246B830, lobby_find_player_who_stays);
H3_GAME_FUNCTION(8246BE08, lobby_get_user_of_player);
H3_GAME_FUNCTION(8246C010, lobby_player_is_here);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(82484760, time_print);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(824F47A0, rules_menu_find_setting);
H3_GAME_FUNCTION(824F4908, rules_menu_find_group);
H3_GAME_FUNCTION(824F6088, mission_result_find_player);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F570, game_wcschr);  // wcschr

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace statistics = h3::native::game::statistics;
    namespace number = statistics::number;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::menu_lists::AddColumns;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kMedalOrder = 0x82033DE0;  // {which kind of medal, its place among them (2 bytes)}, 8 bytes for each medal
    constexpr uint32_t kEvenText = 0x82056E5C;  // the text for as many kills as deaths
    constexpr uint32_t kMoreFormat = 0x82056E64;  // how more is written: +%d
    constexpr uint32_t kLessFormat = 0x82056E70;  // how less is written: -%d
    constexpr uint32_t kBaseFunctions = 0x820584E0;  // the functions of the base kind
}

// Tells how many players or teams the list with the results of a match has.
//   In:  r3 record: the list {.., +332 how many}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824F5898, result_list_get_count, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 332);
})

// Gives the number of a setting for certain players. The abilities (how strong the shield is, which weapons they get, how fast they are ..) exist
// for all players and again for many special ones, such as the VIP. The menu has them only once, as the settings 600 to 620; the page that it stands
// on says whom they are for.
//   In:  r3 page: the number of the page or group that leads to it, 4 to 157
//        r4 menuSetting: the setting in the menu, 600 to 620 for the abilities
//   Out: r3 = the number of the setting in the rules, or kNone for all others
// (name unconfirmed)
H3_REPLACE_INT(824F4400, rules_get_own_setting, {
    const uint32_t page = ctx.r3.u32, menuSetting = ctx.r4.u32;
    const uint32_t pageNumber = page - 4;
    // There are 21 abilities. Seven pages belong together: one that leads to the other six, and these six
    if ((menuSetting - 600) > 20 || pageNumber > 153)
        return kNone;
    // All players: settings 46 to 66
    if (pageNumber == 0 || pageNumber == 1 || pageNumber == 2 || pageNumber == 3 || pageNumber == 4 || pageNumber == 5)
        return menuSetting - 554;
    // The pages that only lead to others have no abilities
    if (pageNumber == 6 || pageNumber == 13 || pageNumber == 20 || pageNumber == 27 || pageNumber == 34 || pageNumber == 35 || pageNumber == 42
        || pageNumber == 49 || pageNumber == 56 || pageNumber == 63 || pageNumber == 70 || pageNumber == 77 || pageNumber == 84 || pageNumber == 91
        || pageNumber == 98 || pageNumber == 105 || pageNumber == 106 || pageNumber == 107 || pageNumber == 108 || pageNumber == 109
        || pageNumber == 110 || pageNumber == 111 || pageNumber == 112 || pageNumber == 119 || pageNumber == 126 || pageNumber == 133
        || pageNumber == 140 || pageNumber == 147)
        return kNone;
    // Players who have just come back (from 16 on), then those with the red, the blue and the yellow power-up
    if (pageNumber == 7 || pageNumber == 8 || pageNumber == 9 || pageNumber == 10 || pageNumber == 11 || pageNumber == 12)
        return menuSetting - 584;
    if (pageNumber == 14 || pageNumber == 15 || pageNumber == 16 || pageNumber == 17 || pageNumber == 18 || pageNumber == 19)
        return menuSetting - 531;
    if (pageNumber == 21 || pageNumber == 22 || pageNumber == 23 || pageNumber == 24 || pageNumber == 25 || pageNumber == 26)
        return menuSetting - 510;
    if (pageNumber == 28 || pageNumber == 29 || pageNumber == 30 || pageNumber == 31 || pageNumber == 32 || pageNumber == 33)
        return menuSetting - 489;
    // The leader in Slayer, and who has the ball in Oddball, the bomb in Assault, the flag in Capture the flag
    if (pageNumber == 36 || pageNumber == 37 || pageNumber == 38 || pageNumber == 39 || pageNumber == 40 || pageNumber == 41)
        return menuSetting - 450;
    if (pageNumber == 43 || pageNumber == 44 || pageNumber == 45 || pageNumber == 46 || pageNumber == 47 || pageNumber == 48)
        return menuSetting - 417;
    if (pageNumber == 50 || pageNumber == 51 || pageNumber == 52 || pageNumber == 53 || pageNumber == 54 || pageNumber == 55)
        return menuSetting - 51;
    if (pageNumber == 57 || pageNumber == 58 || pageNumber == 59 || pageNumber == 60 || pageNumber == 61 || pageNumber == 62)
        return menuSetting - 384;
    // The juggernaut, and players in the hill
    if (pageNumber == 64 || pageNumber == 65 || pageNumber == 66 || pageNumber == 67 || pageNumber == 68 || pageNumber == 69)
        return menuSetting - 97;
    if (pageNumber == 71 || pageNumber == 72 || pageNumber == 73 || pageNumber == 74 || pageNumber == 75 || pageNumber == 76)
        return menuSetting - 259;
    // Infection: zombies, the first zombies, players in the haven, the last human
    if (pageNumber == 78 || pageNumber == 79 || pageNumber == 80 || pageNumber == 81 || pageNumber == 82 || pageNumber == 83)
        return menuSetting - 352;
    if (pageNumber == 85 || pageNumber == 86 || pageNumber == 87 || pageNumber == 88 || pageNumber == 89 || pageNumber == 90)
        return menuSetting - 331;
    if (pageNumber == 92 || pageNumber == 93 || pageNumber == 94 || pageNumber == 95 || pageNumber == 96 || pageNumber == 97)
        return menuSetting - 310;
    if (pageNumber == 99 || pageNumber == 100 || pageNumber == 101 || pageNumber == 102 || pageNumber == 103 || pageNumber == 104)
        return menuSetting - 289;
    // Territories: those who defend and those who attack
    if (pageNumber == 113 || pageNumber == 114 || pageNumber == 115 || pageNumber == 116 || pageNumber == 117 || pageNumber == 118)
        return menuSetting - 233;
    if (pageNumber == 120 || pageNumber == 121 || pageNumber == 122 || pageNumber == 123 || pageNumber == 124 || pageNumber == 125)
        return menuSetting - 212;
    // VIP: their team, players near them, and the VIP
    if (pageNumber == 127 || pageNumber == 128 || pageNumber == 129 || pageNumber == 130 || pageNumber == 131 || pageNumber == 132)
        return menuSetting - 175;
    if (pageNumber == 134 || pageNumber == 135 || pageNumber == 136 || pageNumber == 137 || pageNumber == 138 || pageNumber == 139)
        return menuSetting - 154;
    if (pageNumber == 141 || pageNumber == 142 || pageNumber == 143 || pageNumber == 144 || pageNumber == 145 || pageNumber == 146)
        return menuSetting - 133;
    // What is left: the players in Forge (579 to 599)
    return menuSetting - 21;
})

// Looks for a setting in the menus with the rules, also in the pages that they lead to.
//   In:  r3 menu: where to look: {.., +4 how many groups, +8 the groups, 20 bytes each: {.., +8 how many lines, +12 the lines, 60 bytes each:
//        {.., +12 a menu that the line leads to, +28 another page, +56 a setting}}}
//        r4 number: the setting's number
//   Out: r3 = the setting {number, .., +12 how many choices, +16 the choices, 20 bytes each}, or 0
// (name unconfirmed)
H3_REPLACE_INT(824F47A0, rules_menu_find_setting, {
    constexpr uint32_t kGroupBytes = 20, kLineBytes = 60, kMenu = 12, kPage = 28, kSetting = 56;
    const uint32_t menu = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(menu + 4)); ++i)
    {
        const uint32_t group = Load32(menu + 8) + i * kGroupBytes;
        const auto LineCount = [group] { return int32_t(Load32(group + 8)); };
        const auto TagOf = [group](uint32_t line, uint32_t at) { return Load32(Load32(group + 12) + line * kLineBytes + at); };
        // First look at the settings in the lines of this group themselves. A setting begins with its number
        for (uint32_t line = 0; int32_t(line) < LineCount(); ++line)
            if (const uint32_t tag = TagOf(line, kSetting); tag != kNone && Load32(TagData(tag)) == number)
                return TagData(tag);
        // Not there: look inside of the menus that the lines lead to, and then of the other pages. This function calls itself for each
        for (const uint32_t place : {kMenu, kPage})
            for (uint32_t line = 0; int32_t(line) < LineCount(); ++line)
                if (const uint32_t tag = TagOf(line, place); tag != kNone)
                    if (const uint32_t inside = Call(ctx, base, rules_menu_find_setting, TagData(tag), number); inside != 0)
                        return inside;
    }
    return 0;
})

// Looks for a group of lines in the menus with the rules, also in the pages that they lead to.
//   In:  r3 menu: where to look: {.., +4 how many groups, +8 the groups, 20 bytes each: {.., +4 number, +8 how many lines, +12 the lines, 60
//        bytes each: {.., +12 a menu that the line leads to, +28 another page, ..}}}
//        r4 number: the group's number, 0 to 216
//   Out: r3 = the group, or 0
// (name unconfirmed)
H3_REPLACE_INT(824F4908, rules_menu_find_group, {
    constexpr uint32_t kGroupBytes = 20, kLineBytes = 60, kMenu = 12, kPage = 28;
    const uint32_t menu = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(menu + 4)); ++i)
    {
        const uint32_t group = Load32(menu + 8) + i * kGroupBytes;
        if (Load32(group + 4) == number)
            return group;
        // Not this one: look inside of what its lines lead to, a menu or a page (one of them is usually empty). This function calls itself for
        // each
        for (uint32_t k = 0; int32_t(k) < int32_t(Load32(group + 8)); ++k)
        {
            const uint32_t line = Load32(group + 12) + k * kLineBytes;
            for (const uint32_t place : {kMenu, kPage})
                if (const uint32_t tag = Load32(line + place); tag != kNone)
                    if (const uint32_t inside = Call(ctx, base, rules_menu_find_group, TagData(tag), number); inside != 0)
                        return inside;
        }
    }
    return 0;
})

// Gives the player with the best result, of all or of one team.
//   In:  r3 list: the list {.., +268 the players in order, .., +332 how many, +336 the players by result, .., +400 1 = these are sorted}
//        r4 team: which team, or kNone for all
//   Out: r3 = the player's number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(824F4A08, result_list_get_best_player, {
    const uint32_t list = ctx.r3.u32, team = ctx.r4.u32;
    constexpr uint32_t kCompareByResult = 0x82247838;
    constexpr uint32_t kLines = 268, kLineCount = 332, kByResult = 336, kIsSorted = 400;                    // in the list
    constexpr uint32_t kIsOver = 96, kPlayersAt = 1072, kPlayerSize = 304, kPlayerCount = 16, kTeam = 248;  // in the results of the match
    GuestFrame frame(ctx, base, 48);
    if (int32_t(Load32(list + kLineCount)) <= 0)
        return kNone;
    const uint32_t results = Call(ctx, base, match_statistics_get);
    if (results == 0)
        return kNone;
    // Nobody knows yet who has won: simply take the first one of the list
    if (Load8(results + kIsOver) == 0)
        return Signed16(Load32(list + kLines));
    // Sort the players who took part by their result, if that wasn't done yet. The function that compares two of them looks at kResultsToSort
    if (Load8(list + kIsSorted) == 0)
    {
        uint32_t count = 0;
        for (uint32_t player = 0; player < kPlayerCount; ++player)
            if (Load8(results + kPlayersAt + player * kPlayerSize) != 0)
                Store32(list + kByResult + count++ * 4, player);
        Store32(kResultsToSort, results);
        Call(ctx, base, crt_sort, list + kByResult, count, 4u, kCompareByResult);
        Store8(list + kIsSorted, 1);
        Store32(kResultsToSort, 0);
    }
    // The first one of this team
    for (uint32_t place = 0; int32_t(place) < int32_t(Load32(list + kLineCount)); ++place)
    {
        const uint32_t player = Load32(list + kByResult + place * 4);
        if (team == kNone || Load32(results + kPlayersAt + player * kPlayerSize + kTeam) == team)
            return Signed16(player);
    }
    return kNone;
})

// Tells which columns the list with the results of a match has.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F4B48, result_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    // First what every match has: the name, the place, the points
    AddColumns(columns, countAt, {names::kName, menu::kResultsPlace, menu::kResultsScore});
    // The page about kills: kills, helped, deaths, and kills against deaths
    AddColumns(columns, countAt, {menu::kCarnageKills, menu::kCarnageAssists, menu::kCarnageDeaths, menu::kCarnageKdspread});
    // What the player has killed with: guns, grenades, blows, everything else
    AddColumns(columns, countAt, {menu::kKillbreakdownWeapon, menu::kKillbreakdownGrenade, menu::kKillbreakdownMelee, menu::kKillbreakdownOther});
    // Shots in the head, most kills without dying, how long a life lasted, medals
    AddColumns(columns, countAt, {menu::kFieldstatsHeadshots, menu::kFieldstatsBestspree, menu::kFieldstatsAveragelife, menu::kFieldstatsMedals});
    // Four columns whose meaning depends on the kind of match, such as flags or time in the hill
    AddColumns(columns, countAt, {menu::kObjectives1, menu::kObjectives2, menu::kObjectives3, menu::kObjectives4});
    return menu::kObjectives3;  // a leftover
})

// Fills the list with the players that took part in a match, and sorts them by their places.
//   In:  r3 list: the list {.., +268 the players, .., +332 how many}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F4D68, result_list_update, {
    const uint32_t list = ctx.r3.u32;
    constexpr uint32_t kStatisticsComparePlayers = 0x82247720;
    constexpr uint32_t kLines = 268, kLineCount = 332, kPlayers = 1072, kPlayerSize = 304, kPlayerCount = 16;  // in the list; in the results
    GuestFrame frame(ctx, base, 16);
    const bool areThere = Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 && Load8(kStatisticsAreValid) != 0;
    Store32(list + kLineCount, 0);
    if (!areThere)
        return list;
    // Whoever took part gets a line. The first byte of a player says so
    uint32_t count = 0;
    for (uint32_t player = 0; player < kPlayerCount; ++player)
        if (Load8(kMatchStatistics + kPlayers + player * kPlayerSize) != 0)
            Store32(list + kLines + count++ * 4, player);
    Store32(list + kLineCount, count);
    // Put them in order. The function that compares two players looks at kResultsToSort
    Store32(kResultsToSort, kMatchStatistics);
    const uint32_t answer = Call(ctx, base, crt_sort, list + kLines, count, 4u, kStatisticsComparePlayers);
    Store32(kResultsToSort, 0);
    return answer;
})

namespace
{
    // Kinds of matches
    enum Kind : uint32_t
    {
        kCaptureTheFlag = 1,
        kSlayer = 2,
        kOddball = 3,
        kKing = 4,
        kForge = 5,
        kVip = 6,
        kJuggernaut = 7,
        kTerritories = 8,
        kAssault = 9,
        kInfection = 10,
    };

    // The numbers that a page of results shows in its four columns that depend on the kind of match. Those that are missing here are a time or the
    // points (result_list_get_text), or there is nothing to show
    struct Objectives
    {
        Kind kind;
        uint32_t columns[4];
    };
    constexpr Objectives kObjectives[] = {
        {kCaptureTheFlag, {number::kCtfFlagScores, number::kCtfFlagGrabs, number::kCtfFlagReturns, number::kCtfFlagCarrierKills}},
        {kSlayer, {number::kKills, number::kSuicides, number::kBetrayals, kNone}},
        {kOddball, {kNone, number::kOddballKillsAsCarrier, number::kOddballBallCarrierKills, kNone}},
        {kVip, {number::kVipTakedowns, number::kVipKillsAsVip, kNone, kNone}},
        {kJuggernaut, {number::kJuggernautKills, number::kJuggernautKillsAsJuggernaut, kNone, kNone}},
        {kTerritories, {number::kTerritoriesCaptures, number::kTerritoriesOusts, kNone, kNone}},
        {kAssault, {number::kAssaultBombDetonations, number::kAssaultBombArms, number::kAssaultBombDisarms, kNone}},
        {kInfection, {kNone, number::kInfectionZombieKills, number::kInfectionInfections, kNone}},
    };
    constexpr uint32_t kResultPlayerBytes = 304, kResultNumbersBytes = 1048;  // who a player is, and what they have done

    // The player in a line of the results, or kNone if there is no such line, or if the statistics aren't complete
    uint32_t ResultPlayer(uint32_t list, uint32_t line)
    {
        if (Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0 || Load8(kStatisticsAreValid) == 0)
            return kNone;
        if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 332)))
            return kNone;
        return Load32(list + 268 + line * 4);
    }

    // One of a player's numbers. They are stored doubled: the lowest bit only says that the number has changed
    uint32_t ResultNumber(uint32_t player, uint32_t which)
    {
        return Load16(kStatisticsCounts + player * kResultNumbersBytes + which * 2) >> 1;
    }
}

// Gives one of the many numbers about a player's result.
//   In:  r3 list: the list {.., +268 the players, .., +332 how many}
//        r4 line: which line
//        r5 column: which column, one of the names of the menu
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F4ED8, result_list_get_number, {
    constexpr uint32_t kColor = 49, kTeam = 248;                                         // in the record of a player
    enum Weapons : uint32_t { kAll = 1, kGuns = 2, kBlows = 3, kGrenades = 4 };  // for statistics_sum_for_weapons
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t player = ResultPlayer(list, line);
    if (player == kNone)
        return 0;
    const uint32_t record = kStatisticsPlayers + player * kResultPlayerBytes;
    const auto Give = [numberAt](uint32_t number) {
        Store32(numberAt, number);
        return 1u;
    };
    // Kills with one kind of weapon, or only those with a shot in the head
    const auto Kills = [&](Weapons weapons, uint32_t which = statistics::kDamageKills) {
        return Call(ctx, base, statistics_sum_for_weapons, player, which, weapons);
    };
    switch (column)
    {
    case menu::kBaseColor:
        return Give(Signed8(Load8(record + kColor)));
    case menu::kTeamColor:
        return Give(Load32(record + kTeam));
    case menu::kControllerIndex:
    {
        // Which controller the player uses. That is only known while the lobby still has them
        Store32(numberAt, kNone);
        if (!True(Call(ctx, base, session_is_active)))
            return 1;
        const uint32_t inLobby = Call(ctx, base, lobby_find_player_who_stays, record + 2);
        if (inLobby == kNone || !True(Call(ctx, base, lobby_player_is_here, inLobby)))
            return 1;
        return Give(Call(ctx, base, lobby_get_user_of_player, inLobby));
    }
    case menu::kCarnageKills:
        return Give(ResultNumber(player, number::kKills));
    case menu::kCarnageAssists:
        return Give(ResultNumber(player, number::kAssists));
    case menu::kCarnageDeaths:
        return Give(ResultNumber(player, number::kDeaths));
    case menu::kFieldstatsBestspree:
        return Give(ResultNumber(player, number::kMostKillsInARow));
    case menu::kKillbreakdownWeapon:
        return Give(Kills(kGuns));
    case menu::kKillbreakdownMelee:
        return Give(Kills(kBlows));
    case menu::kKillbreakdownGrenade:
        return Give(Kills(kGrenades));
    case menu::kKillbreakdownOther:
    {
        // All others: with vehicles, by falls and so on
        const uint32_t guns = Kills(kGuns), all = Kills(kAll), blows = Kills(kBlows), grenades = Kills(kGrenades);
        return Give(all - guns - blows - grenades);
    }
    case menu::kFieldstatsHeadshots:
        return Give(Kills(kAll, statistics::kDamageHeadshots));
    case menu::kFieldstatsMedals:
    {
        // The medals come behind the general numbers
        uint32_t medals = 0;
        for (uint32_t i = 0; i < statistics::kMedalNumbers; ++i)
            medals += ResultNumber(player, statistics::kGeneralNumbers + i);
        return Give(medals);
    }
    case menu::kObjectives1:
    case menu::kObjectives2:
    case menu::kObjectives3:
    case menu::kObjectives4:
        for (const Objectives& shown : kObjectives)
            if (const uint32_t which = shown.columns[column - menu::kObjectives1]; shown.kind == Load32(kStatisticsRules) && which != kNone)
                return Give(ResultNumber(player, which));
        return 0;
    default:
        return 0;
    }
})

// Gives a text about a player's result, such as the name, the place or a time.
//   In:  r3 list: the list {.., +268 the players, .., +332 how many}
//        r4 line: which line
//        r5 column: which column, one of the names of the menu; 668 is the name
//        r6 textAt: where to put it
//        r7 only handed on
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F53C8, result_list_get_text, {
    constexpr uint32_t kNameOfPlayer = 216, kPlace = 288, kScore = 300;  // in the record of a player
    constexpr uint32_t kSecondsOnHill = 29, kSecondsAloneOnHill = 30;    // two numbers that are called "unused" in the game's table
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 528);
    const uint32_t text = frame.Address(0);
    Store16(text, 0);
    const uint32_t player = ResultPlayer(list, line);
    if (player == kNone)
        return 0;
    const uint32_t record = kStatisticsPlayers + player * kResultPlayerBytes, kind = Load32(kStatisticsRules);
    const auto Give = [&](uint32_t which) {
        Call(ctx, base, wchar_string_copy_1024, textAt, which);
        return 1u;
    };
    const auto GiveTime = [&](uint32_t which) {
        Call(ctx, base, time_print, ResultNumber(player, which), 1u, 0u, textAt);
        return 1u;
    };
    // The points of the match. Each kind of match writes them in its own way, some as a time
    const auto GiveScore = [&] {
        Call(ctx, base, engine_get_result_text, SignedShort(record + kScore), text, column, textAt, fifth);
        return Give(text);
    };
    switch (column)
    {
    case names::kName:
        return Give(record + kNameOfPlayer);
    case menu::kResultsPlace:
        // Such as "1st"
        Call(ctx, base, place_get_text, Signed8(Load8(record + kPlace)), text);
        return Give(text);
    case menu::kResultsScore:
        return GiveScore();
    case menu::kCarnageKdspread:
    {
        // Kills without deaths, with its sign: "+3", "-2", or a word if both are equal
        const uint32_t deaths = ResultNumber(player, number::kDeaths);
        const int32_t spread = int32_t(ResultNumber(player, number::kKills) - deaths);
        if (spread == 0)
            return Give(kEvenText);
        Call(ctx, base, wide_text_print_1024, textAt, spread > 0 ? kMoreFormat : kLessFormat, uint32_t(std::abs(spread)));
        return 1;
    }
    case menu::kFieldstatsAveragelife:
        // How long a life lasted: one life more than deaths
        return Call(ctx, base, time_print, Divide(ResultNumber(player, number::kSecondsAlive), ResultNumber(player, number::kDeaths) + 1), 1u, 0u,
            textAt);
    // Four columns that depend on the kind of match. Here are only the times and the points; result_list_get_number has the others
    case menu::kObjectives1:
        return kind == kOddball ? GiveTime(number::kOddballTimeWithBall)
            : kind == kKing     ? GiveTime(kSecondsOnHill)
            : kind == kInfection ? GiveTime(number::kInfectionTimeAsHuman) : 0;
    case menu::kObjectives2:
        return kind == kKing ? GiveTime(kSecondsAloneOnHill) : 0;
    case menu::kObjectives3:
        return kind == kKing ? GiveScore()
            : kind == kVip   ? GiveTime(number::kVipTimeAsVip)
            : kind == kJuggernaut ? GiveTime(number::kJuggernautTotalControlTime)
            : kind == kTerritories ? GiveTime(number::kTerritoriesTimeInTerritory) : 0;
    case menu::kObjectives4:
        return kind == kSlayer || kind == kOddball || kind == kVip || kind == kJuggernaut || kind == kInfection ? GiveScore() : 0;
    default:
        return 0;
    }
})

// Gives a player's name and armor.
//   In:  r3 list: the list {.., +268 the players, .., +332 how many}
//        r4 line: which line
//        r5 lookAt: where to put it, 272 bytes
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F5750, result_list_get_look, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, lookAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Only with complete statistics that can be shown, and for a line that exists
    if (Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0)
        return 0;
    if (Load8(kStatisticsAreValid) == 0)
        return 0;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 332)))
        return 0;
    const uint32_t player = Load32(((line + 67) << 2) + list);
    if (player == kNone)
        return 0;
    // 304 bytes for each player; the name and the armor begin at +16
    Call(ctx, base, memory_copy, lookAt, player * 304 + kStatisticsPlayerLook, 272u);
    return 1;
})

// Gives only how a player looks.
//   In:  r3 the list
//        r4 line: which line
//        r5 armorAt: where to put it, 30 bytes
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F5800, result_list_get_armor, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, armorAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 304);
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 200u);
    Call(ctx, base, memory_fill, frame.Address(200), 0u, 72u);
    const uint32_t methods = Load32(list);
    Store32(frame.Address(236), kNone);
    Store32(frame.Address(232), kNone);
    // Function 28 of the list: gives the name and the armor (result_list_get_look). The armor is at +32 of it
    const uint32_t hasLook = CallIndirect(ctx, base, Load32(methods + 112), list, line, frame.Address(0));
    if (True(hasLook))
    {
        Call(ctx, base, memory_copy, armorAt, frame.Address(32), 30u);
        return 1;
    }
    return 0;
})

// Tells which columns the list with the results of the teams has: name, place and points.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824F58A0, team_result_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    // One column after the other: write it down, then count it. 668 is the name
    Store32(columns, 668);
    const uint32_t count = Load32(countAt);
    const uint32_t nextCount = count + 1;
    Store32(countAt, nextCount);
    Store32((nextCount << 2) + columns, menu::kResultsPlace);
    const uint32_t countThen = Load32(countAt);
    const uint32_t lastCount = countThen + 1;
    Store32(countAt, lastCount);
    Store32((lastCount << 2) + columns, menu::kResultsScore);
    // The last one is only counted
    Store32(countAt, Load32(countAt) + 1);
    return ctx.r3.u32;
})

// Fills the list with the teams that took part in a match, and sorts them by their places.
//   In:  r3 list: the list {.., +268 the teams, .., +332 how many}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F58F8, team_result_list_update, {
    const uint32_t list = ctx.r3.u32;
    constexpr uint32_t kStatisticsCompareTeams = 0x822477E0;
    constexpr uint32_t kLines = 268, kLineCount = 332, kTeams = 5936, kTeamCount = 16;  // in the list; in the results: 4 bytes for each team
    GuestFrame frame(ctx, base, 16);
    const bool areThere = Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 && Load8(kStatisticsAreValid) != 0;
    Store32(list + kLineCount, 0);
    if (!areThere)
        return list;
    // Whoever took part gets a line. The first byte of a team says so
    uint32_t count = 0;
    for (uint32_t team = 0; team < kTeamCount; ++team)
        if (Load8(kMatchStatistics + kTeams + team * 4) != 0)
            Store32(list + kLines + count++ * 4, team);
    Store32(list + kLineCount, count);
    if (count == 0)
        return list;
    // Put them in order. The function that compares two teams looks at kResultsToSort
    Store32(kResultsToSort, kMatchStatistics);
    const uint32_t answer = Call(ctx, base, crt_sort, list + kLines, count, 4u, kStatisticsCompareTeams);
    Store32(kResultsToSort, 0);
    return answer;
})

// Gives the number of a team.
//   In:  r3 list: the list {.., +268 the teams, .., +332 how many}
//        r4 line: which line
//        r5 column: which column; only the color of the team
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F5A70, team_result_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // Only with complete statistics that can be shown, and for a line that exists
    if (Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0)
        return 0;
    if (Load8(kStatisticsAreValid) == 0)
        return 0;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 332)))
        return 0;
    const uint32_t team = Load32(((line + 67) << 2) + list);
    if (team == kNone)
        return 0;
    // The menu makes the color out of the team's number
    if (column != menu::kTeamColor)
        return 0;
    Store32(numberAt, team);
    return 1;
})

// Tells how many medals the list shows.
//   In:  r3 list: the list {.., +280 how many, 2 bytes}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824F5CC0, medal_list_get_count_2, {
    const uint32_t list = ctx.r3.u32;
    return SignedShort(list + 280);
})

// Tells which columns the list with medals has: the player's name, the medal, and its picture.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824F5CD0, medal_list_get_columns_2, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    // One column after the other: write it down, then count it. 686 is "player_name", 1013 is "image"
    Store32(columns, 686);
    const uint32_t count = Load32(countAt);
    const uint32_t nextCount = count + 1;
    Store32(countAt, nextCount);
    Store32((nextCount << 2) + columns, menu::kPlayerMedal);
    const uint32_t countThen = Load32(countAt);
    const uint32_t lastCount = countThen + 1;
    Store32(countAt, lastCount);
    Store32((lastCount << 2) + columns, 1013);
    // The last one is only counted
    Store32(countAt, Load32(countAt) + 1);
    return ctx.r3.u32;
})

// Chooses the three most remarkable medals of a match: of all players and medals the best ones, and not too many of a kind.
//   In:  r3 list: the list {.., +268 three entries, 4 bytes each: {player, medal, how many}, +280 how many}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F5D28, medal_list_begin, {
    constexpr uint32_t kMedalPlacesCompare = 0x824F5C20;
    constexpr uint32_t kPlayers16 = 16, kPlayerBytes = 304, kNumbersBytes = 1048, kFirstMedal = 51, kMedals = 58;
    constexpr int32_t kMostShown = 3, kBestKinds = 2, kKindsThatVary = 6;
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 3776);
    Store32(list + 4, name);
    // Collect the medals of all players who took part. Entries of 4 bytes {(byte) player, (byte) medal, +2 how often}
    const uint32_t entries = frame.Address(0);
    int32_t found = 0;
    if (Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 && Load8(kStatisticsAreValid) != 0)
        for (uint32_t player = 0; player < kPlayers16; ++player)
        {
            if (Load8(kStatisticsPlayers + player * kPlayerBytes) == 0)
                continue;
            for (uint32_t medal = 0; medal < kMedals; ++medal)
            {
                // The numbers of a player are stored doubled, the lowest bit doesn't count
                const uint32_t count = Load16(kStatisticsCounts + player * kNumbersBytes + (kFirstMedal + medal) * 2) >> 1;
                if (count == 0)
                    continue;
                const uint32_t entry = entries + uint32_t(found++) * 4;
                Store8(entry + 1, medal);
                Store8(entry, player);
                Store16(entry + 2, count);
            }
        }
    // First the kinds of medals with the smallest number, those are the most remarkable ones
    if (found >= 2)
        Call(ctx, base, sort_values, entries, uint32_t(found), kMedalPlacesCompare, 0u);
    // Take three of them, but not the same kind twice in a row, so that there is some variety. Except for the best two kinds, when there aren't
    // enough others left. Kinds: 0 nobody else had a chance, 1 many kills with one weapon, 2 many without dying, 3 several at once, 4 goals of
    // the match, 5 and 6 a special kill
    Store16(list + 280, 0);
    int32_t lastKind = -1;
    for (int32_t i = 0; i < found && Short(list + 280) < kMostShown; ++i)
    {
        const int32_t shown = Short(list + 280);
        const uint32_t entry = entries + uint32_t(i) * 4, to = list + 268 + uint32_t(shown) * 4;
        const int32_t kind = int16_t(Load32(kMedalOrder + Load8(entry + 1) * 8));
        const bool isNeeded = kind < kBestKinds && kMostShown - shown >= found - i;
        if (kind == lastKind && kind < kKindsThatVary && !isNeeded)
            continue;
        Store16(to, Load16(entry));
        Store16(to + 2, Load16(entry + 2));
        Store16(list + 280, Load16(list + 280) + 1);
        lastKind = kind;
    }
    return 1;
})

// Tells which medal is in a line.
//   In:  r3 list: the list {.., +268 three entries, 4 bytes each, +280 how many}
//        r4 line: which line
//        r5 column: which column; only 1013
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F5F10, medal_list_get_number_2, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // Only the column "image"
    if (column != 1013)
        return 0;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= Short(list + 280))
        return 0;
    // An entry is {player, medal, how often (2 bytes)}
    Store32(numberAt, Load8((line << 2) + list + 269));
    return 1;
})

// Fills the list with the players that took part in a mission with points.
//   In:  r3 list: the list {.., +268 the players, +284 how many, 2 bytes}
//        r4 name: its name
//   Out: r3 = 1 if there are points
// (name unconfirmed)
H3_REPLACE_INT(824F6140, mission_result_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // +9260 of the points of the mission: bit 1 = they are counted in this game
    const uint32_t score = TlsSlot(ctx, tls::kCampaignScore) != 0
        && (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 2) != 0 ? TlsSlot(ctx, tls::kCampaignScore) : 0;
    if (score == 0)
        return 0;
    Store32(list + 4, name);
    uint32_t count = 0;
    for (uint32_t which = 0; which < 4; ++which)
    {
        // Four places of 1008 bytes from +104 on, each begins with the player's account. Is that player here?
        const uint32_t player = Call(ctx, base, mission_result_find_player, which * 1008 + score + 104);
        uint32_t countNow = count;
        if (player != kNone)
        {
            Store32(((Signed16(count) + 67) << 2) + list, which);
            countNow = Signed16(Signed16(count) + 1);
        }
        count = countNow;
    }
    Store16(list + 284, count);
    return 1;
})

// Tells how many players the list with the results of a mission has.
//   In:  r3 list: the list {.., +284 how many, 2 bytes}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824F61E8, mission_result_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return SignedShort(list + 284);
})

// Tells which columns the list with the results of a mission has.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F61F8, mission_result_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    // The name, the points and what went wrong
    AddColumns(columns, countAt, {names::kName, menu::kCampaignScore, menu::kCampaignDeaths, menu::kCampaignBetrayals, menu::kCampaignFriendlyfire});
    // How many enemies they have killed, and how many of each kind: simple soldiers, leaders, heroes, specialists
    AddColumns(columns, countAt,
        {menu::kCampaignKills, menu::kCampaignInfantry, menu::kCampaignLeader, menu::kCampaignHero, menu::kCampaignSpecialist});
    // .., and vehicles: light, usual, heavy and giant ones
    AddColumns(columns, countAt, {menu::kCampaignLight, menu::kCampaignStandard, menu::kCampaignHeavy, menu::kCampaignGiant});
    // How the points came about: medals, style, kills, and all together
    AddColumns(columns, countAt, {menu::kCampaignMedals, menu::kCampaignStyle, menu::kCampaignKillPercent, menu::kCampaignPoints});
    return menu::kCampaignPoints;  // a leftover
})

// Gives one of the many numbers about a player's result in a mission.
//   In:  r3 list: the list {.., +268 the players, +284 how many, 2 bytes}
//        r4 line: which line
//        r5 column: which column, one of the names of the menu
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F6400, mission_result_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // +9260 of the points of the mission: bit 1 = they are counted in this game. The totals are kept elsewhere, 24 bytes for
    // each of four players
    const uint32_t score = TlsSlot(ctx, tls::kCampaignScore) != 0
        && (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 2) != 0 ? TlsSlot(ctx, tls::kCampaignScore) : 0;
    const uint32_t totals = Load8(kCampaignHasPoints) != 0 ? kCampaignTotalPoints : 0;
    if (score == 0 || totals == 0 || int32_t(line) < 0 || int32_t(line) >= Short(list + 284))
        return 0;
    const uint32_t which = Load32(((line + 67) << 2) + list);
    if (which > 3)
        return 0;
    const uint32_t offset = which * 1008;
    const uint32_t scoreOfPlayer = offset + score;
    // 1008 bytes for each player from +104 on; the account comes first. Is that player here?
    const uint32_t playerId = scoreOfPlayer + 104;
    const uint32_t player = Call(ctx, base, mission_result_find_player, playerId);
    if (player == kNone)
        return 0;
    if (int32_t(column) <= 66740)
    {
        // The original looks for the column by halves. How many heroes were killed; the kinds of enemies stand at +1080 to +1094
        if (column == menu::kCampaignHero)
        {
            Store32(numberAt, SignedShort(scoreOfPlayer + 1084));
            return 1;
        }
        if (int32_t(column) <= 66735)
        {
            // Killed players of the own side (+20) and deaths (+16) come from the totals
            if (column == menu::kCampaignBetrayals)
            {
                const uint32_t totalsForBetrayals = (which * 24) + totals;
                Store32(numberAt, Load32(totalsForBetrayals + 20));
                return 1;
            }
            if (int32_t(column) <= 66733)
            {
                if (column == menu::kCampaignScore)
                {
                    Store32(numberAt, Load32(scoreOfPlayer + 1108));
                    return 1;
                }
                if (column != menu::kControllerIndex)
                {
                    // The player's own color
                    if (column == menu::kBaseColor)
                    {
                        Store32(numberAt, Signed8(Load8(TlsElement(ctx, kPlayers, player, 880) + 113)));
                        return 1;
                    }
                    return 0;
                }
                // Which controller the player uses. That is only known while the lobby still has them
                Store32(numberAt, kNone);
                const uint32_t isInSession = Call(ctx, base, session_is_active);
                if (!True(isInSession))
                    return 1;
                const uint32_t lobbyPlayer = Call(ctx, base, lobby_find_player_who_stays, playerId);
                if (lobbyPlayer == kNone)
                    return 1;
                const uint32_t isHere = Call(ctx, base, lobby_player_is_here, lobbyPlayer);
                if (!True(isHere))
                    return 1;
                const uint32_t userOfPlayer = Call(ctx, base, lobby_get_user_of_player, lobbyPlayer);
                Store32(numberAt, userOfPlayer);
                return 1;
            }
            if (column != menu::kCampaignDeaths)
                return 0;
            const uint32_t totalsForDeaths = (which * 24) + totals;
            Store32(numberAt, Load32(totalsForDeaths + 16));
            return 1;
        }
        const uint32_t columnIndex = column - menu::kCampaignFriendlyfire;
        if (columnIndex > 3)
            return 0;
        // Points lost through harm to friends, all kills, simple soldiers and leaders
        if (column == menu::kCampaignFriendlyfire)
        {
            Store32(numberAt, Load32(scoreOfPlayer + 1056));
            return 1;
        }
        if (column == menu::kCampaignKills)
        {
            Store32(numberAt, Load32(scoreOfPlayer + 1096));
            return 1;
        }
        if (column == menu::kCampaignInfantry)
        {
            Store32(numberAt, SignedShort(scoreOfPlayer + 1080));
            return 1;
        }
        Store32(numberAt, SignedShort(scoreOfPlayer + 1082));
        return 1;
    }
    const uint32_t upperIndex = column - menu::kCampaignSpecialist;
    if (upperIndex > 9)
        return 0;
    // Specialists, then vehicles: light, usual, heavy, giant ones
    if (column == menu::kCampaignSpecialist)
    {
        Store32(numberAt, SignedShort(scoreOfPlayer + 1086));
        return 1;
    }
    if (column == menu::kCampaignLight)
    {
        Store32(numberAt, SignedShort(scoreOfPlayer + 1088));
        return 1;
    }
    if (column == menu::kCampaignStandard)
    {
        Store32(numberAt, SignedShort(scoreOfPlayer + 1094));
        return 1;
    }
    if (column == menu::kCampaignHeavy)
    {
        Store32(numberAt, SignedShort(scoreOfPlayer + 1090));
        return 1;
    }
    if (column == menu::kCampaignGiant)
    {
        Store32(numberAt, SignedShort(scoreOfPlayer + 1092));
        return 1;
    }
    if (column == menu::kCampaignFieldStats)
        return 0;
    // +116 are the points for kills together with those for style (+120). The column "kill percent" shows the difference
    if (column == menu::kCampaignMedals)
    {
        Store32(numberAt, Load32(scoreOfPlayer + 1100));
        return 1;
    }
    if (column == menu::kCampaignStyle)
    {
        Store32(numberAt, Load32(scoreOfPlayer + 120));
        return 1;
    }
    if (column == menu::kCampaignKillPercent)
    {
        Store32(numberAt, Load32(scoreOfPlayer + 116) - Load32(scoreOfPlayer + 120));
        return 1;
    }
    Store32(numberAt, Load32(scoreOfPlayer + 116));
    return 1;
})

// Gives a player's name.
//   In:  r3 list: the list {.., +268 the players, +284 how many, 2 bytes}
//        r4 line: which line
//        r5 column: which column; only 668, the name
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F6800, mission_result_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // +9260 of the points of the mission: bit 1 = they are counted in this game
    const uint32_t score = TlsSlot(ctx, tls::kCampaignScore) != 0
        && (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 2) != 0 ? TlsSlot(ctx, tls::kCampaignScore) : 0;
    if (score == 0 || int32_t(line) < 0 || int32_t(line) >= Short(list + 284))
        return 0;
    const uint32_t place = Load32(((line + 67) << 2) + list);
    if (place > 3)
        return 0;
    // 1008 bytes for each of four players from +104 on. +280 of the player's own data is the name
    const uint32_t player = Call(ctx, base, mission_result_find_player, place * 1008 + score + 104);
    if (player != kNone && column == 668)
    {
        Call(ctx, base, wchar_string_copy_1024, textAt, TlsElement(ctx, kPlayers, player, 880) + 280);
        return 1;
    }
    return 0;
})

// Clears up something of the menus' base kind, and frees its memory if wished.
//   In:  r3 part: what to clear up
//        r4 options: bit 1 = free the memory too
// (name unconfirmed)
H3_REPLACE_INT(824F6950, profile_part_delete, {
    const uint32_t part = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // It becomes a thing of the base kind again, so that nobody calls a function of the special kind any more
    Store32(part, kBaseFunctions);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, part);
    }
    return part;
})

// Reads a mark in a text that stands for a new line, up to its end.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: gets how long the mark is
//        r6 lettersAt: gets the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: gets how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F69A8, text_tag_parse_line_break, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    // A mark ends with ">" (62)
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    if (end == 0 || int32_t(room) < 1)
        return 0;
    // It becomes one letter: a new line (10)
    Store16(lettersAt, 10);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 1);
    return 1;
})
