// Functions for the pages that are seen after a game: the report with points and players, the points of a mission, and the first ones
// for the page that is seen while other players are searched.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"

#include <bit>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <utility>
#include <iterator>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(8220CDF8, game_kind_get_text);
H3_GAME_FUNCTION(82218B28, campaign_metagame_get_difficulty_multiplier);
H3_GAME_FUNCTION(82218BB0, campaign_metagame_get_skull_bonus);
H3_GAME_FUNCTION(82219228, campaign_metagame_close_page);
H3_GAME_FUNCTION(82243A08, game_rules_make_default);
H3_GAME_FUNCTION(8239E008, user_show_page_about_player);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(8246BC58, lobby_find_player_of_user);
H3_GAME_FUNCTION(8246C5E0, lobby_get_player_entry);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(82491EB0, picture_widget_create_2);
H3_GAME_FUNCTION(824927D8, picture_widget_choose_file);
H3_GAME_FUNCTION(824CC938, player_page_message_new);
H3_GAME_FUNCTION(824D7BA0, report_page_show_columns);
H3_GAME_FUNCTION(824D7F58, report_page_choose_pages);
H3_GAME_FUNCTION(824D87E8, report_page_get_name);
H3_GAME_FUNCTION(824D8FB0, report_page_write_multiplier);
H3_GAME_FUNCTION(824DB578, search_page_get_text);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824E80B8, player_figure_set_look);
H3_GAME_FUNCTION(824F4A08, result_list_get_best_player);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kSmallDifference = 0x8202490C;  // 0.0001: smaller differences don't count
    constexpr uint32_t kWideNumberFormat = 0x82054908;  // how a number is written, in letters of 16 bits
    constexpr uint32_t kResultsNames = 0x82A34488;  // the names of these players

    // The page with the report after a game {.., +64 its name, .., +200 its number, .., +364 its sounds, .., +404 its lists, .., +532 how many, ..,
    // +6792 which part of the report is seen (a line of the list "page"), +6796 what for, +6800 whose figure is shown}
    enum WhatFor : uint32_t { kNothing = 0, kGameAgainstOthers = 1, kMission = 2 };

    // What the lists for the pages do {functions}. "One of the list's columns": a text, a number or a color that each line has
    enum ListFunction : uint32_t { kFirstLine = 24, kNextLine = 28, kLineBefore = 32, kGetNumber = 44, kGetName = 52, kShowAll = 92, kLeaveOut = 96 };
    constexpr uint32_t kGetChosenLine = 20;  // the same for a list on the screen
    constexpr uint32_t kPageGetText = 124, kPageClose = 192;

    constexpr uint32_t kPlayerSize = 304;  // in the results: for each player
    constexpr uint32_t kEveryPage = 442;   // "all": the column belongs to all pages

    // The results of the last game, if they are complete and make sense, else 0
    uint32_t LastResults()
    {
        const bool areThere = Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 && Load8(kStatisticsAreValid) != 0;
        return areThere ? kMatchStatistics : 0;
    }

    // Copies a text to where the page wants it. most: how many letters it can have
    uint32_t HandOver(PPCContext& ctx, uint8_t* base, uint32_t to, uint32_t from, uint32_t size, uint32_t most)
    {
        Call(ctx, base, ustrncpy, to, from, std::min(size, most));
        return 1;
    }

    bool IsCampaign(PPCContext& ctx) { return Load32(TlsSlot(ctx, kGame) + 16) == 1; }

    // The points of the mission {.., +104 for each player, 1008 bytes: {(8 bytes) who, ..}, .., +9260 bits, .., +9268 all points}, or 0 if it has
    // none
    uint32_t MissionPoints(PPCContext& ctx)
    {
        constexpr uint32_t kHasPoints = 2;
        const uint32_t points = TlsSlot(ctx, tls::kCampaignScore);
        return points != 0 && (Load32(points + 9260) & kHasPoints) != 0 ? points : 0;
    }

    constexpr uint32_t kRangeFormat = 0x82055720;  // "%d-%d"

    // Is somebody searched for? Then the page knows how good they may be {.., +6792 what the search does, .., +6884 from, +6888 to}
    bool HasSkillRange(uint32_t page)
    {
        const uint32_t state = Load32(page + 6792);
        return state >= 1 && state <= 3;
    }
}

// Prepares the report after a game: opens the page, and adds the seventeen parts that write the texts of the report, such as the map's name.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824D6C50, report_page_make_fill_ins, {
    // The words, and behind them the functions
    constexpr uint32_t kLobbyCampaignLevelWord = 0x82053AD0, kLobbyCampaignDifficultyWord = 0x82053AFC, kRematchTimerWord = 0x820548E0,
        kCurrentPageNameWord = 0x82055280, kGameVariantWord = 0x820552A8,
        kMapNameWord = 0x820552C4, kMvpWord = 0x820552D8, kSaveFilmReminderWord = 0x820552E4, kTimeCompletedWord = 0x8205530C,
            kDifficultyCompleteWord = 0x8205532C,
        kNumberOfSkullsWord = 0x82055358, kDifficultyMultiplierValueWord = 0x8205537C, kSkullsMultiplierValueWord = 0x820553B8,
            kSubtotalValueWord = 0x820553EC, kTimeBonusValueWord = 0x8205540C,
        kTotalMultipliersValueWord = 0x82055430, kTotalScoreValueWord = 0x82055464, kReportPageFillPageName = 0x824D8898,
            kSearchPageGetSecondText = 0x824D8920,
        kReportPageFillGameKind = 0x824D89D8, kReportPageFillMap = 0x824D8AC0, kReportPageFillPlayer = 0x824D8B78,
        kReportPageFillView = 0x824D8C10, kReportPageFillMission = 0x824D8CA8, kReportPageFillDifficulty = 0x824D8D38,
        kReportPageFillTime = 0x824D8E00, kReportPageFillSkullCount = 0x824D8F08, kReportPageGetDifficultyText = 0x824D90B8,
        kReportPageGetSkullText = 0x824D9118, kReportPageGetFactorText = 0x824D9270, kReportPageFillTimeMultiplier = 0x824D92C8,
        kReportPageGetTimeText = 0x824D9350, kReportPageFillPoints = 0x824D93D8;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // A text of the page can contain a word such as "<map-name>". For each of them there is a function here that writes the text
    Call(ctx, base, screen_open, screen);
    // First the words of all games: the page, the time until the next match, the rules, the map, the best player
    AddFillIn(ctx, base, screen, kCurrentPageNameWord, kReportPageFillPageName);
    AddFillIn(ctx, base, screen, kRematchTimerWord, kSearchPageGetSecondText);
    AddFillIn(ctx, base, screen, kGameVariantWord, kReportPageFillGameKind);
    AddFillIn(ctx, base, screen, kMapNameWord, kReportPageFillMap);
    AddFillIn(ctx, base, screen, kMvpWord, kReportPageFillPlayer);
    AddFillIn(ctx, base, screen, kSaveFilmReminderWord, kReportPageFillView);
    AddFillIn(ctx, base, screen, kLobbyCampaignLevelWord, kReportPageFillMission);
    AddFillIn(ctx, base, screen, kLobbyCampaignDifficultyWord, kReportPageFillDifficulty);
    AddFillIn(ctx, base, screen, kTimeCompletedWord, kReportPageFillTime);
    // From here on the words of a mission: difficulty, skulls, and how the points come together
    AddFillIn(ctx, base, screen, kDifficultyCompleteWord, kReportPageFillDifficulty);
    AddFillIn(ctx, base, screen, kNumberOfSkullsWord, kReportPageFillSkullCount);
    AddFillIn(ctx, base, screen, kDifficultyMultiplierValueWord, kReportPageGetDifficultyText);
    AddFillIn(ctx, base, screen, kSkullsMultiplierValueWord, kReportPageGetSkullText);
    AddFillIn(ctx, base, screen, kSubtotalValueWord, kReportPageGetFactorText);
    AddFillIn(ctx, base, screen, kTimeBonusValueWord, kReportPageFillTimeMultiplier);
    AddFillIn(ctx, base, screen, kTotalMultipliersValueWord, kReportPageGetTimeText);
    return AddFillIn(ctx, base, screen, kTotalScoreValueWord, kReportPageFillPoints);
})

// Makes the lists for the report: the players and the teams of a game against each other, or the players of a mission. Then it chooses
// which pages the report has.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many, .., +6792 which page is seen, +6796 what for: 1 = a game, 2 = a
//          mission}
// (name unconfirmed)
H3_REPLACE_INT(824D71D8, report_page_make_lists, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kPlayerListFunctions = 0x82056E88, kTeamListFunctions = 0x82056F00, kColumnNamesFunctions = 0x82056F70;
    constexpr uint32_t kMissionListFunctions = 0x82056FE0, kSetUp = 4;
    // Takes memory for a list and makes it empty; without memory the page has no such list
    const auto NewList = [&](uint32_t bytes) {
        const uint32_t list = Call(ctx, base, menu_memory_allocate, bytes);
        if (list != 0)
        {
            Store32(list + 4, 0);
            Store32(list + 264, 0);
        }
        return list;
    };
    const auto Keep = [&](uint32_t list, uint32_t name) { KeepList(ctx, base, screen, list, CallMethod(ctx, base, list, kSetUp, name)); };
    Call(ctx, base, screen_make_lists, screen);
    const uint32_t whatFor = Load32(screen + 6796);
    if (whatFor == kGameAgainstOthers)
    {
        // The players, the teams, and the names of the columns
        if (const uint32_t players = NewList(404); players != 0)
        {
            Store32(players + 332, 0);
            Store8(players + 400, 0);
            Store32(players, kPlayerListFunctions);
            Keep(players, menu::kPlayerList);
        }
        if (const uint32_t teams = NewList(336); teams != 0)
        {
            Store32(teams + 332, 0);
            Store32(teams, kTeamListFunctions);
            Keep(teams, menu::kTeamsList);
        }
        if (const uint32_t names = NewList(284); names != 0)
        {
            Store16(names + 280, 0);
            Store32(names, kColumnNamesFunctions);
            Keep(names, menu::kTopMedals);
        }
    }
    else if (whatFor == kMission)
    {
        // The players of the mission, 4 at most
        if (const uint32_t players = NewList(288); players != 0)
        {
            Store32(players, kMissionListFunctions);
            FillWords(players + 268, kNone, 4);
            Keep(players, menu::kPlayerList);
        }
    }
    // Choose the pages, and begin with the first one
    const uint32_t answer = Call(ctx, base, report_page_choose_pages, screen, LastResults());
    const uint32_t pages = FindList(screen, menu::kPage);
    if (pages == 0)
        return answer;
    Store32(screen + 6792, CallMethod(ctx, base, pages, kFirstLine));
    return Load32(screen + 6792);
})

// Makes a picture or a text part for the report.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824D7500, report_page_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == menu::kMapImage)
    {
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 1112u);
        if (memory == 0)
            return 0;
        return Call(ctx, base, picture_widget_create_2, memory);
    }
    const uint32_t memory2 = Call(ctx, base, menu_memory_allocate, 288u);
    if (memory2 != 0)
        return Call(ctx, base, text_widget_create, memory2);
    return 0;
})

// Keeps the report up to date: the list with players or the one with teams, the texts, the signs and the pictures of the page that is
// seen.
//   In:  r3 screen: the page
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824D7588, report_page_update, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    constexpr uint32_t kIsClosing = 188, kHasLitLine = 60, kNextGameIsSure = 5;
    const auto Show = [&](uint32_t widget, bool isOn) { Call(ctx, base, widget_set_visible, widget, isOn ? 1u : 0u); };
    // (a page that closes stays as it is)
    if (True(CallMethod(ctx, base, screen, kIsClosing, second)))
        return Call(ctx, base, screen_update_and_check_user, screen, second);
    const uint32_t name = Call(ctx, base, report_page_get_name, screen);
    const uint32_t whatFor = Load32(screen + 6796);
    if (whatFor == kNothing)
        CallMethod(ctx, base, screen, kPageClose, 0u, 1u);
    else if (whatFor == kGameAgainstOthers)
    {
        const uint32_t results = Call(ctx, base, match_statistics_get);
        const uint32_t players = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kPlayerList);
        const uint32_t teams = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kTeamsList);
        const uint32_t columns = FindList(screen, menu::kPageColumns);
        const uint32_t figure = Call(ctx, base, widget_find_child, screen, widgets::kModel, menu::kPlayerModel);
        if (results == 0)
            CallMethod(ctx, base, screen, kPageClose, 0u, 1u);
        else if (players != 0 && teams != 0 && columns != 0)
        {
            // Teams or players: only one of the lists can be seen, and that one gets the lit line. The teams only have a line on the first page
            const bool showsTeams = Load8(results + 96) != 0 && name == menu::kPageResults;
            Show(players, !showsTeams);
            Show(teams, showsTeams);
            const uint32_t shown = showsTeams ? teams : players;
            if (!True(CallMethod(ctx, base, shown, kHasLitLine)))
            {
                const uint32_t lines = Call(ctx, base, list_widget_get_data, shown);
                const uint32_t first = lines == 0 ? kNone : CallMethod(ctx, base, lines, kFirstLine);
                Call(ctx, base, list_go_to_data_line, screen, shown, first, 0u, 0u);
            }
            // Who has won: the best player, or the best team
            if (const uint32_t summary = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kGameSummary); summary != 0)
            {
                const uint32_t bestPlayer = Call(ctx, base, widget_find_child, summary, widgets::kText, menu::kMvp);
                const uint32_t victor = Call(ctx, base, widget_find_child, summary, widgets::kText, menu::kVictor);
                Show(summary, name == menu::kPageResults);
                Show(bestPlayer, showsTeams);
                Show(victor, !showsTeams);
            }
            Call(ctx, base, screen_change_shown_part, screen, 0u, name);
        }
        // The figure shows the best player. (Without results nothing is read: the page is closing)
        const uint32_t playerLines = FindList(screen, menu::kPlayerList), shownPlayer = Load32(screen + 6800);
        const uint32_t best = playerLines == 0 ? kNone : Signed16(Call(ctx, base, result_list_get_best_player, playerLines, kNone));
        const uint32_t player = results + best * kPlayerSize;
        if (figure != 0 && results != 0 && best != kNone && best != shownPlayer && Load8(player + 1072) != 0)
        {
            const uint32_t team = Load8(results + 96) != 0 ? Load32(player + 1320) : kNone;
            Call(ctx, base, player_figure_set_look, figure, player + 1120, team);
            Store32(screen + 6800, best);
        }
        // While players are searched for, the time until the next game is shown
        uint32_t hasNextGame = 0;
        if (True(Call(ctx, base, life_cycle_is_matchmaking)))
        {
            const uint32_t description = frame.Address(0);
            Call(ctx, base, session_describe_state, description);
            Call(ctx, base, memory_copy, kSearchDescription, description, 248u);
            if (Load32(description) == kNextGameIsSure)
                hasNextGame = Load8(description + 80);
        }
        if (const uint32_t time = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kTimerNextMatch); time != 0)
            Call(ctx, base, widget_set_visible, time, hasNextGame);
        // What the buttons do: the film can be kept only once
        const bool isFilmKept = (Load32(kSavedFilmSettings) & 1) != 0;
        Call(ctx, base, screen_change_shown_part, screen, 1u, isFilmKept ? menu::kButtonKeyPgcrUserSavedFilm : menu::kButtonKeyDefault);
    }
    else if (whatFor == kMission)
    {
        Show(Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kPlayerList), true);
        Call(ctx, base, screen_change_shown_part, screen, 0u, name);
        // On the first page: the pictures of the difficulty and of the level
        const bool isFirst = name == menu::kCampaignResults;
        const uint32_t summary = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kGameSummary);
        if (summary != 0)
            Show(summary, isFirst);
        if (summary != 0 && isFirst)
        {
            if (const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kDifficultyImage); picture != 0)
                Store32(picture + 204, IsCampaign(ctx) ? SignedShort(TlsSlot(ctx, kGame) + 332) : 1);
            if (const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kMapImage); picture != 0)
                Call(ctx, base, picture_widget_choose_file, picture, 0u, Load32(TlsSlot(ctx, kGame) + 48), 1u);
        }
    }
    return Call(ctx, base, screen_update_and_check_user, screen, second);
})

// Keeps the columns of both lists in the report up to date.
//   In:  r3 screen: the page
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824D7B28, report_page_refresh, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, widget_refresh_inside, screen, second);
    const uint32_t players = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kPlayerList);
    const uint32_t teams = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kTeamsList);
    // Only one of them can be seen, but both are prepared
    if (players != 0)
        Call(ctx, base, report_page_show_columns, screen, players);
    if (teams != 0)
        Call(ctx, base, report_page_show_columns, screen, teams);
    return ctx.r3.u32;
})

// Shows in each line of a list the columns that belong to the page that is seen, and gives them the color of the player or of the team.
//   In:  r3 screen: the page
//        r4 list: the list on the screen
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D7BA0, report_page_show_columns, {
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t partName = frame.Address(0), columnPage = frame.Address(4), color = frame.Address(8);
    const uint32_t columns = FindList(screen, menu::kPageColumns);
    const uint32_t lines = Call(ctx, base, list_widget_get_data, list);
    const uint32_t page = Call(ctx, base, report_page_get_name, screen);
    bool hasTeams = false;
    if (Load32(screen + 6796) == kGameAgainstOthers)
    {
        const uint32_t results = Call(ctx, base, match_statistics_get);
        hasTeams = results != 0 && Load8(results + 96) != 0;
    }
    if (lines == 0 || columns == 0)
        return ctx.r3.u32;
    // Each line on the screen {.., +28 its first part}, and each part of it {.., +40 the next one, .., +64 its name}
    uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine);
    while (line != 0)
    {
        for (uint32_t part = Call(ctx, base, triple_value_get, line + 28); part != 0; part = Call(ctx, base, triple_value_get, part + 40))
        {
            // Is there a column for this part that belongs to the page, or to all pages?
            bool isShown = false, isColored = false;
            for (uint32_t column = CallMethod(ctx, base, columns, kFirstLine); column != kNone; column = CallMethod(ctx, base, columns, kNextLine,
                column))
            {
                Store32(partName, kNone);
                if (!True(CallMethod(ctx, base, columns, kGetName, column, menu::kWidgetName, partName)) || Load32(partName) != Load32(part + 64))
                    continue;
                Store32(columnPage, kNone);
                Store32(color, kNone);
                if (!True(CallMethod(ctx, base, columns, kGetName, column, menu::kPage, columnPage)))
                    continue;
                if (Load32(columnPage) == page || Load32(columnPage) == kEveryPage)
                    isShown = true;
                if (True(CallMethod(ctx, base, columns, kGetNumber, column, menu::kColors, color)) && Load32(color) != 0)
                    isColored = true;
            }
            Call(ctx, base, widget_set_visible, part, isShown ? 1u : 0u);
            // Its color is that of the line's team or player
            if (isShown && isColored)
            {
                Store32(color, kNone);
                const uint32_t row = CallMethod(ctx, base, line, kGetChosenLine);
                if (True(CallMethod(ctx, base, lines, kGetNumber, row, hasTeams ? menu::kTeamColor : menu::kBaseColor, color)))
                    Call(ctx, base, widget_color_apply, part, Load32(color), hasTeams ? 1u : 0u);
            }
        }
        // The next line, as long as there is something in it
        line = Call(ctx, base, widget_find_child_by_type_second_list, line, widgets::kLine);
        if (line != 0 && CallMethod(ctx, base, line, kGetChosenLine, 5u) == kNone)
            line = 0;
    }
    return ctx.r3.u32;
})

// Closes the report; after a mission with points it ends the page for them too.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824D7EE8, report_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Its bits: 2 the mission has points, 8 the page with them is open
    constexpr uint32_t kHasPoints = 2, kIsOpen = 8;
    const uint32_t points = TlsSlot(ctx, tls::kCampaignScore);
    const uint32_t bits = points != 0 ? Load32(points + 9260) : 0;
    if ((bits & kHasPoints) != 0 && (bits & kIsOpen) != 0)
        Call(ctx, base, campaign_metagame_close_page);
    // Now the report itself
    return Call(ctx, base, screen_close_and_free, screen);
})

// Takes the pages from the list that don't fit the kind of game: each kind has one page of its own, a mission has others.
//   In:  r3 screen: the page
//        r4 results: the results of the game {.., +112 the kind of game}, or 0
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D7F58, report_page_choose_pages, {
    const uint32_t screen = ctx.r3.u32, results = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    constexpr uint32_t kUsualKind = 2;  // Slayer
    // The pages that every game has, those of a mission, and those of the kinds of games {kind, page}
    constexpr uint32_t kGamePages[] = {menu::kPageResults, menu::kPageCarnage, menu::kPageKillbreakdown, menu::kPageFieldstats};
    constexpr uint32_t kMissionPages[] = {
        menu::kCampaignResults, menu::kCampaignCarnage, menu::kCampaignEnemies, menu::kCampaignVehicles, menu::kCampaignFieldStats};
    constexpr uint32_t kKindPages[][2] = {{1, menu::kPageObjectivesCtf}, {2, menu::kPageObjectivesSlayer}, {3, menu::kPageObjectivesOddball},
        {4, menu::kPageObjectivesKoth}, {6, menu::kPageObjectivesVip}, {8, menu::kPageObjectivesTerritories}, {9, menu::kPageObjectivesAssault},
        {10, menu::kPageObjectivesInfection}, {7, menu::kPageObjectivesJuggernaut}};
    const uint32_t pages = FindList(screen, menu::kPage);
    if (pages == 0)
        return ctx.r3.u32;
    const uint32_t whatFor = Load32(screen + 6796);
    // The original has these tables on its stack
    uint32_t to = frame.Address(0);
    for (const uint32_t page : kGamePages)
        Store32(std::exchange(to, to + 4), page);
    for (const uint32_t page : kMissionPages)
        Store32(std::exchange(to, to + 4), page);
    to = frame.Address(48);
    for (const auto& [kind, page] : kKindPages)
    {
        Store32(to, kind);
        Store32(to + 4, page);
        to += 8;
    }
    // A page that was left out can come back only with kShowAll
    const auto LeaveOut = [&](uint32_t page) { CallMethod(ctx, base, pages, kLeaveOut, names::kName, page); };
    if (whatFor == kGameAgainstOthers)
    {
        const uint32_t gameKind = results != 0 ? Load32(results + 112) : kUsualKind;
        CallMethod(ctx, base, pages, kShowAll, results);
        for (const auto& [kind, page] : kKindPages)
            if (kind != gameKind)
                LeaveOut(page);
        for (const uint32_t page : kMissionPages)
            LeaveOut(page);
    }
    else if (whatFor == kMission)
    {
        for (const auto& [kind, page] : kKindPages)
            LeaveOut(page);
        for (const uint32_t page : kGamePages)
            LeaveOut(page);
    }
    return ctx.r3.u32;
})

// A button was pressed in the report: two of them turn the pages; after a mission two others close the page with the points or do nothing.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D8220, report_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t pages = FindList(screen, menu::kPage);
    const uint32_t shown = screen + 6792;
    bool isUsed = false;
    if (pages != 0 && Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
        switch (Load32(event + menu_events::kButton))
        {
        case menu_events::kB:
            // (somebody who plays at another console can't close it)
            if (IsCampaign(ctx) && Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
            {
                Call(ctx, base, campaign_metagame_close_page);
                isUsed = true;
            }
            break;
        case menu_events::kLeftBumper:
        {
            // The next page; after the last one the first one
            const uint32_t next = CallMethod(ctx, base, pages, kNextLine, Load32(shown));
            Store32(shown, next == kNone ? CallMethod(ctx, base, pages, kFirstLine) : CallMethod(ctx, base, pages, kNextLine, Load32(shown)));
            isUsed = true;
            break;
        }
        case menu_events::kRightBumper:
        {
            // The page before; before the first one the last one, for which all are gone through
            const uint32_t page = Load32(shown);
            if (page != CallMethod(ctx, base, pages, kFirstLine))
                Store32(shown, CallMethod(ctx, base, pages, kLineBefore, page));
            else if (CallMethod(ctx, base, pages, kNextLine, page) != kNone)
                do
                    Store32(shown, CallMethod(ctx, base, pages, kNextLine, Load32(shown)));
                while (CallMethod(ctx, base, pages, kNextLine, Load32(shown)) != kNone);
            isUsed = true;
            break;
        }
        case menu_events::kStart: isUsed = IsCampaign(ctx); break;
        default: break;
        }
    return isUsed ? 1 : Call(ctx, base, screen_press_button, screen, event);
})

// A player in the report was pressed: opens the page with that player.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines {.., +268 the player of each line, .., +332 how many}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D8460, report_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kLastPlayer = 3, kUserSounds = 364;
    if (Load32(screen + 6796) == kMission)
    {
        // After a mission: the console's own page about the player
        if (listName != menu::kPlayerList)
            return 0;
        const uint32_t players = FindList(screen, menu::kPlayerList), points = MissionPoints(ctx);
        if (players == 0 || points == 0)
            return 0;
        const uint32_t row = CallMethod(ctx, base, listPart, kGetChosenLine);
        if (row > kLastPlayer)
            return 0;
        const uint32_t player = Load32(players + 268 + row * 4);
        if (player > kLastPlayer)
            return 0;
        // Which of the 16 players of the game is that? {.., +14 (8 bytes) who, .., +88 (8 bytes) the user's number in the network}
        constexpr uint32_t kGamePlayers = 0xE590, kGamePlayerSize = 296, kMostPlayers = 16;
        const uint32_t options = TlsSlot(ctx, kGame) + 16;
        for (uint32_t i = 0; i < kMostPlayers; ++i)
        {
            const uint32_t other = options + kGamePlayers + i * kGamePlayerSize;
            if (Load64(other + 14) != Load64(points + 104 + player * 1008))
                continue;
            Call(ctx, base, user_show_page_about_player, Load32(event + menu_events::kController), h3::native::Whole{Load64(other + 88)});
            return 1;
        }
        return 0;
    }
    // After a game against each other: the page of the game about the player. If there is nothing to show, there is only a sound
    const auto NothingHere = [&] {
        Call(ctx, base, menu_play_sound, 0u, Load32(screen + kUserSounds));
        return 0;
    };
    if (listName != menu::kPlayerList && listName != menu::kTeamsList)
        return NothingHere();
    const uint32_t user = Load32(event + menu_events::kController);
    const uint32_t results = Call(ctx, base, match_statistics_get);
    if (results == 0)
        return NothingHere();
    const uint32_t ownPlayer = Call(ctx, base, lobby_find_player_of_user, user);
    const uint32_t self = ownPlayer != kNone ? Call(ctx, base, lobby_get_player_entry, ownPlayer) : 0;
    uint32_t player = kNone;
    if (listName == menu::kPlayerList)
    {
        const uint32_t row = CallMethod(ctx, base, listPart, kGetChosenLine);
        if (int32_t(row) >= 0 && int32_t(row) < int32_t(Load32(data + 332)))
            player = Load32(data + 268 + row * 4);
    }
    else if (data != 0)
    {
        // For a team: its best player
        const uint32_t team = frame.Address(0);
        const uint32_t row = CallMethod(ctx, base, listPart, kGetChosenLine);
        if (True(CallMethod(ctx, base, data, kGetNumber, row, menu::kTeamColor, team)))
            if (const uint32_t players = FindList(screen, menu::kPlayerList); players != 0)
                player = Call(ctx, base, result_list_get_best_player, players, Load32(team));
    }
    if (self == 0 || int16_t(player) == -1)
        return NothingHere();
    // (without memory nothing happens)
    const uint32_t other = results + 1074 + Signed16(player) * kPlayerSize;
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 360u);
    if (memory == 0)
        return 0;
    const uint32_t screenName = Load32(screen + 64), controller = Load32(event + menu_events::kController);
    const uint32_t window = Call(ctx, base, screen_get_window, screen);
    const uint32_t message = Call(ctx, base, player_page_message_new, memory, menu::kCarnageReportPlayerDetails, controller, window, screenName,
        self, other);
    if (message == 0)
        return 0;
    // The new page belongs to this one, and closes with it
    Store32(message + 48, Load32(screen + 200));
    Call(ctx, base, menu_message_post, message);
    return 1;
})

// Gives the name of the page of the report that is seen.
//   In:  r3 screen: the page
//   Out: r3 = the name, or -1
// (name unconfirmed)
H3_REPLACE_INT(824D87E8, report_page_get_name, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t name = frame.Address(0);
    const uint32_t pages = FindList(screen, menu::kPage);
    if (pages == 0 || !True(CallMethod(ctx, base, pages, kGetName, Load32(screen + 6792), names::kName, name)))
        return kNone;
    return Load32(name);
})

// Writes the name of the page of the report that is seen.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D8898, report_page_fill_page_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2112);
    // The page's own texts have the same names as its parts
    const uint32_t functions = Load32(screen), title = frame.Address(0);
    Store16(title, 0);
    const uint32_t name = Call(ctx, base, report_page_get_name, screen);
    if (!True(CallIndirect(ctx, base, Load32(functions + kPageGetText), screen, name, title)))
        return 0;
    return HandOver(ctx, base, text, title, size, 1024);
})

// Writes which kind of game it was.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there are results
// (name unconfirmed)
H3_REPLACE_INT(824D89D8, report_page_fill_game_kind, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2720);
    // (without results there is nothing to say)
    const uint32_t results = LastResults();
    if (results == 0)
        return 0;
    // Make the usual rules for this kind of game {kind, the rules: {functions, ..}}, only to ask them for their name
    const uint32_t rules = frame.Address(0), itsName = frame.Address(624);
    Store32(rules, 0);
    Call(ctx, base, memory_fill, rules + 4, 0u, 608u);
    Call(ctx, base, memory_fill, rules + 4, 0u, 608u);
    const uint32_t gameKind = Load32(results + 112);
    Store16(itsName, 0);
    Call(ctx, base, game_rules_make_default, rules, gameKind);
    Call(ctx, base, game_kind_get_text, CallMethod(ctx, base, rules + 4, 0), itsName);
    return HandOver(ctx, base, text, itsName, size, 1024);
})

// Writes on which map the game was.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824D8AC0, report_page_fill_map, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 896);
    const uint32_t results = LastResults();
    if (results == 0)
        return 0;
    // The game's list of levels knows its name {.., +8 the name, ..}
    const uint32_t level = frame.Address(0);
    if (!True(Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(results + 788), level)))
        return 0;
    Call(ctx, base, ustrncpy, text, level + 8, size);
    return 1;
})

// Writes the name of a player of the last game.
//   In:  r3 screen: the page {.., +6800 which player}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D8B78, report_page_fill_player, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    if (LastResults() == 0)
        return 0;
    const uint32_t player = Load32(screen + 6800);
    // (somebody must have played there)
    if (player == kNone || Load8(kStatisticsPlayers + player * kPlayerSize) == 0)
        return 0;
    Call(ctx, base, ustrncpy, text, kResultsNames + player * kPlayerSize, size);
    return 1;
})

// Writes the line that reminds of keeping the film of the game, or says that it is kept.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: only handed on
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D8C10, report_page_fill_view, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 2080);
    // The user can press a button to keep the film
    const bool isKept = (Load32(kSavedFilmSettings) & 1) != 0;
    const uint32_t line = frame.Address(0);
    // The page knows the text by its name
    Store16(line, 0);
    CallMethod(ctx, base, screen, kPageGetText, isKept ? menu::kFilmReminderSaved : menu::kFilmReminder, line, fourth, fifth, sixth, seventh, 0u);
    return HandOver(ctx, base, text, line, size, 1024);
})

// Writes the name of the mission.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it was a mission
// (name unconfirmed)
H3_REPLACE_INT(824D8CA8, report_page_fill_mission, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 896);
    Store16(text, 0);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return 0;
    const uint32_t result = Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(TlsSlot(ctx, kGame) + 48), frame.Address(0));
    if (True(result))
        Call(ctx, base, ustrncpy, text, frame.Address(8), size);
    return 1;
})

// Writes the difficulty of the mission.
//   In:  r4 textHandle: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it was a mission
// (name unconfirmed)
H3_REPLACE_INT(824D8D38, report_page_fill_difficulty, {
    const uint32_t textHandle = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    constexpr uint32_t kNames[] = {names::kEasy, names::kNormal, names::kHeroic, names::kLegendary};
    if (!IsCampaign(ctx))
        return 0;
    const uint32_t difficulty = SignedShort(TlsSlot(ctx, kGame) + 332);
    // (there are only four)
    if (difficulty >= std::size(kNames))
        return 0;
    const uint32_t itsText = frame.Address(0);
    // Its text in the language of the console
    Store16(itsText, 0);
    if (!True(Call(ctx, base, string_id_get_text, kNames[difficulty], itsText)))
        return 0;
    return HandOver(ctx, base, textHandle, itsText, size, 1024);
})

// Writes how long the mission has taken, in minutes and seconds.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it was a mission
// (name unconfirmed)
H3_REPLACE_INT(824D8E00, report_page_fill_time, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    constexpr uint32_t kTimeFormat = 0x8205548C;  // "%2i:%02i"
    if (!IsCampaign(ctx))
        return 0;
    // The time is counted in ticks
    const uint32_t ticks = Load32(Load8(kCampaignHasPoints) != 0 ? kCampaignTotalPoints : 0);
    const uint32_t itsText = frame.Address(16);
    Store16(itsText, 0);
    const uint32_t ticksNow = int32_t(ticks) <= 0 ? 0 : ticks;
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksNow))));
    const double secondsInTick = Real(TlsSlot(ctx, kGameTime) + 8);
    const int32_t seconds = int32_t(ToWhole(Single(secondsInTick * ToReal(ticksNow))));
    Store32(frame.Address(0), uint32_t(seconds));
    // Minutes and seconds
    Call(ctx, base, wide_text_print_256, itsText, kTimeFormat, uint32_t(seconds / 60), uint32_t(seconds % 60));
    return HandOver(ctx, base, text, itsText, size, 256);
})

// Writes how many of the skulls were on in the mission.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it was a mission
// (name unconfirmed)
H3_REPLACE_INT(824D8F08, report_page_fill_skull_count, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    constexpr uint32_t kSkulls = 9;
    if (!IsCampaign(ctx))
        return 0;
    // One bit for each skull
    const uint32_t skulls = Load32(TlsSlot(ctx, kGame) + 340);
    const uint32_t itsText = frame.Address(0);
    Store16(itsText, 0);
    const uint32_t count = uint32_t(std::popcount(skulls & ((1u << kSkulls) - 1)));
    Call(ctx, base, wide_text_print_256, itsText, kWideNumberFormat, count);
    return HandOver(ctx, base, text, itsText, size, 256);
})

// Writes a number that the points are multiplied with. For 0 and 1 it is a line, small ones are written with a fraction.
//   In:  r3 screen: the page
//        r5 text: where to write
//        r6 size: how many letters fit
//        f1 multiplier: the number
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(824D8FB0, report_page_write_multiplier, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r5.u32, size = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2096);
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0
    constexpr uint32_t kWholeFormat = 0x820554A0, kSmallFormat = 0x820554A8, kFormat = 0x820554B4;  // "%ix", "%.2gx", "%.3gx"
    const double multiplier = ctx.f1.f64;
    const double one = Real(kOne), nearly = Real(kSmallDifference);
    const uint32_t itsText = frame.Address(16);
    Store16(itsText, 0);
    // 0 and 1 mean that there is no factor
    if (std::fabs(Single(multiplier - one)) < nearly || std::fabs(multiplier) < nearly)
        CallMethod(ctx, base, screen, kPageGetText, menu::kPgcrNoMultiplier, itsText, size, 0u, 0u, 0u, 0u);
    else if (multiplier < Real(kHundred))
        // With three digits, or two if it is smaller than 1
        Call(ctx, base, wide_text_print_1024, itsText, multiplier < one ? kSmallFormat : kFormat,
            h3::native::Whole{std::bit_cast<uint64_t>(multiplier)});
    else
    {
        const uint32_t whole = ToWhole(multiplier);
        Store32(frame.Address(0), whole);
        Call(ctx, base, wide_text_print_1024, itsText, kWholeFormat, whole);
    }
    HandOver(ctx, base, text, itsText, size, 1024);
    return text;
})

// Gives the number that the difficulty and the skulls multiply the points of the mission with.
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_DOUBLE(824D9188, mission_get_multiplier, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    enum Difficulty : uint32_t { kEasy = 0, kNormal = 1, kLegendary = 3 };
    Call(ctx, base, campaign_metagame_get_skull_bonus);
    const double skullBonus = ctx.f1.f64;
    // Without a bonus the skulls change nothing
    const double skullFactor = std::fabs(skullBonus) < Real(kSmallDifference) ? Real(kOne) : skullBonus;
    const uint32_t difficulty = IsCampaign(ctx) ? SignedShort(TlsSlot(ctx, kGame) + 332) : kNormal;
    if (difficulty > kLegendary)
        return Real(kZero);
    if (difficulty == kNormal)
        return skullFactor;
    // An easy mission has a factor below 1, so both are multiplied; for the harder ones they are added up
    Call(ctx, base, campaign_metagame_get_difficulty_multiplier);
    const double difficultyFactor = ctx.f1.f64;
    return difficulty == kEasy ? Single(difficultyFactor * skullFactor) : Single(difficultyFactor + skullBonus);
})

// Writes the number that the time multiplies the points of the mission with.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it was a mission
// (name unconfirmed)
H3_REPLACE_INT(824D92C8, report_page_fill_time_multiplier, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return 0;
    const uint32_t points = TlsSlot(ctx, tls::kCampaignScore) != 0
        && (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 2) != 0 ? TlsSlot(ctx, tls::kCampaignScore) : 0;
    ctx.f1.f64 = Real(points + 9264);
    Call(ctx, base, report_page_write_multiplier, screen, 0u, text, size);
    return 1;
})

// Writes the points of the whole mission.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it was a mission
// (name unconfirmed)
H3_REPLACE_INT(824D93D8, report_page_fill_points, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    if (!IsCampaign(ctx))
        return 0;
    const uint32_t itsText = frame.Address(16);
    Store16(itsText, 0);
    // (without points the original reads from address 0 + 9268)
    const uint32_t whole = ToWhole(Real(MissionPoints(ctx) + 9268));
    Store32(frame.Address(0), whole);
    Call(ctx, base, wide_text_print_256, itsText, kWideNumberFormat, whole);
    return HandOver(ctx, base, text, itsText, size, 256);
})

// Writes how far the search for other players is.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9498, search_page_fill_skill_minimum, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, search_page_get_text, 0u, screen, text, size);
})

// Writes how good the players are that are searched for: two numbers, such as "10-20".
//   In:  r3 screen: the page {.., +6792 the state, .., +6884 the first number, +6888 the second one}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D94B0, search_page_fill_skill_range, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    const uint32_t range = frame.Address(0);
    Store16(range, 0);
    if (HasSkillRange(screen))
        Call(ctx, base, wide_text_print_1024, range, kRangeFormat, Load32(screen + 6884), Load32(screen + 6888));
    // (nothing is written if nobody is searched for)
    if (int32_t(Call(ctx, base, wide_text_get_length, range)) <= 0)
        return 0;
    return HandOver(ctx, base, text, range, size, 1024);
})

// Writes how good the players are that are searched for: two numbers, or only one if they are the same.
//   In:  r3 screen: the page {.., +6792 the state, .., +6884 the first number, +6888 the second one}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9568, search_page_fill_skill_dynamic, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    const uint32_t range = frame.Address(0);
    Store16(range, 0);
    if (HasSkillRange(screen))
    {
        // Two numbers only if they differ
        const uint32_t to = Load32(screen + 6888), from = Load32(screen + 6884);
        if (from == to)
            Call(ctx, base, wide_text_print_1024, range, kNumberFormat, from);
        else
            Call(ctx, base, wide_text_print_1024, range, kRangeFormat, from, to);
    }
    // (nothing is written if nobody is searched for)
    if (int32_t(Call(ctx, base, wide_text_get_length, range)) <= 0)
        return 0;
    return HandOver(ctx, base, text, range, size, 1024);
})
