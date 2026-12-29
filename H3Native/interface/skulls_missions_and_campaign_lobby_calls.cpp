// Functions for the pages where one chooses the difficulty, the skulls and the mission, for the campaign's lobby, and for the lobby
// where players from the internet are found.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_pages = h3::native::menu_pages;
namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8219FAA0, shared_state_get_last_network_kind);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E5330, level_picture_get);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E7B48, controller_update_files_of_player);
H3_GAME_FUNCTION(821E9D80, controller_get_storage);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246D680, lobby_stop_countdown);
H3_GAME_FUNCTION(8246D740, lobby_get_difficulty);
H3_GAME_FUNCTION(8246DA20, lobby_get_start_place);
H3_GAME_FUNCTION(8246DAD8, life_cycle_game_is_running);
H3_GAME_FUNCTION(824791E0, lobby_get_only_user);
H3_GAME_FUNCTION(82479300, lobby_set_network_kind);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486A98, screen_show_help_from_list);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82491EB0, picture_widget_create_2);
H3_GAME_FUNCTION(82495168, match_lobby_get_choice_number);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(824955B0, match_statistics_update_2);
H3_GAME_FUNCTION(824A1F10, lobby_choose_thing);
H3_GAME_FUNCTION(824C1FE0, gold_skull_list_fill);
H3_GAME_FUNCTION(824C2278, silver_skull_list_fill);
H3_GAME_FUNCTION(824C2A30, screen_ask_about_save);
H3_GAME_FUNCTION(824C2DC0, skull_page_go_to);
H3_GAME_FUNCTION(824C3660, difficulty_page_take_choice);
H3_GAME_FUNCTION(824C3998, start_place_list_fill);
H3_GAME_FUNCTION(824C4690, mission_page_choose);
H3_GAME_FUNCTION(824C6080, matchmaking_lobby_get_limits);
H3_GAME_FUNCTION(824E2788, menu_list_count);
H3_GAME_FUNCTION(824E2830, menu_list_get_line);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2F58, list_widget_open_inner_list);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824EB6C0, difficulty_list_construct);
H3_GAME_FUNCTION(824F03F0, map_list_construct);
H3_GAME_FUNCTION(824F0A18, lobby_make_fill_ins);
H3_GAME_FUNCTION(824F1F60, lobby_handle_event);
H3_GAME_FUNCTION(824F2520, lobby_press_line);
H3_GAME_FUNCTION(824F2988, lobby_handle_leave_answer);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    constexpr uint32_t kSilverSkullDescriptions = 0x82024644;  // the names of the texts that describe the silver skulls
    constexpr uint32_t kSilverSkullNames = 0x82024658;  // the names of the texts with the names of the silver skulls
    constexpr uint32_t kLevelFunctions = 0x82056C64;  // the functions of the description of a level
}

// Always gives the same number.
//   Out: r3 = 0x102AE
// (name unconfirmed)
H3_REPLACE_INT(824C4B78, get_fixed_number_c4b78, {
    return menu::kHeaderCampaign;
})

// Always gives the same number.
//   Out: r3 = 0x102A9
// (name unconfirmed)
H3_REPLACE_INT(824C4B88, get_fixed_number_c4b88, {
    return menu::kTitleCampaign;
})

// Always gives the same number.
//   Out: r3 = 0x102AF
// (name unconfirmed)
H3_REPLACE_INT(824C56D8, get_fixed_number_c56d8, {
    return menu::kHeaderMatchmaking;
})

// Always gives the same number.
//   Out: r3 = 0x102AA
// (name unconfirmed)
H3_REPLACE_INT(824C56E8, get_fixed_number_c56e8, {
    return menu::kTitleMatchmaking;
})

// Always gives the same number.
//   Out: r3 = 0x102B8
// (name unconfirmed)
H3_REPLACE_INT(824C56F8, get_fixed_number_c56f8, {
    return menu::kStartMatchmaking;
})

// Gives the names of the texts for a silver skull: how it is, its name and its description. For one that isn't found yet they are
// others.
//   In:  r3 list: the list {.., +272 how each skull is}
//        r4 line: which skull, 0 to 3
//        r5 column: which column
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824C23B0, silver_skull_list_get_text_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    const uint32_t nextLine = line + 1;
    if (nextLine > 4)
        return 0;
    // +272: 4 bytes for each skull: 0 locked, 1 on, 2 off
    const uint32_t state = Load32(((line + 68) << 2) + list);
    // Which column? The three names follow each other: how it is (0), its name (1), its description (2)
    // Two columns: the name of the skull, and the text about it.
    if (column != menu::kSkullStatus)
    {
        if (column != menu::kSkullDescription)
        {
            if (column != menu::kSkullName)
                return 1;
            if (state == 0)
            {
                Store32(nameAt, menu::kSkullsLockedTitle);
                return 1;
            }
            Store32(nameAt, Load32(kSilverSkullDescriptions + (nextLine << 2)));
            return 1;
        }
        if (state == 0)
        {
            Store32(nameAt, menu::kSkullsLocked);
            return 1;
        }
        Store32(nameAt, Load32(kSilverSkullNames + (nextLine << 2)));
        return 1;
    }
    // The column "how it is"
    if (state >= 1)
    {
        if (state != 1)
        {
            if (state >= 3)
                return 1;
            Store32(nameAt, menu::kStatusOff);
            return 1;
        }
        Store32(nameAt, menu::kStatusOn);
        return 1;
    }
    Store32(nameAt, menu::kSkullsLockedTitle);
    return 1;
})

// Makes the two lists of the page with the skulls: gold and silver.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824C2560, skull_page_make_lists, {
    constexpr uint32_t kGoldListFunctions = 0x820537F0, kSilverListFunctions = 0x82053860;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // The list with the gold skulls.
    const uint32_t goldList = Call(ctx, base, menu_memory_allocate, 304u);
    if (goldList != 0)
    {
        Store32(goldList + 4, 0);
        Store32(goldList + 264, 0);
        // Which functions belong to it: the C++ way to make an object
        Store32(goldList, kGoldListFunctions);
        Call(ctx, base, gold_skull_list_fill, goldList);
        // Give the list its name; the page keeps up to so many lists (+404)
        const uint32_t isGoldOpen = CallMethod(ctx, base, goldList, 4, menu::kPrimarySkulls);
        KeepList(ctx, base, screen, goldList, isGoldOpen);
    }
    // The list with the silver skulls.
    const uint32_t silverList = Call(ctx, base, menu_memory_allocate, 288u);
    uint32_t answer = silverList;
    if (silverList == 0)
        return answer;
    Store32(silverList + 4, 0);
    Store32(silverList + 264, 0);
    // (The same again)
    Store32(silverList, kSilverListFunctions);
    Call(ctx, base, silver_skull_list_fill, silverList);
    const uint32_t isSilverOpen = CallMethod(ctx, base, silverList, 4, menu::kSecondarySkulls);
    return KeepList(ctx, base, screen, silverList, isSilverOpen);
})

// The answer to a question that the page with the skulls asked.
//   In:  r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C2998, skull_page_handle_answer, {
    const uint32_t answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // "The saved game will be deleted": with a yes the player's files are written again
    if (Load32(answerHandle + 28) == questions::kCampaignChangingSettingWillDeleteSavedGame)
    {
        if (Load32(answerHandle + 24) == 0)
        {
            Call(ctx, base, controller_update_files_of_player, Load32(answerHandle + 16));
        }
        return 1;
    }
    // "Choose where to save first": with a yes the console asks for a place
    if (Load32(answerHandle + 28) != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    if (Load32(answerHandle + 24) == 0)
        Call(ctx, base, user_begin_sign_in_check, Load32(answerHandle + 16));
    return 1;
})

// Asks the player a question about the saved game, if somebody plays alone and has a place to store it.
//   In:  r3 screen: the page
//        r4 the user
//   Out: r3 = 1 if it asks
// (name unconfirmed)
H3_REPLACE_INT(824C2A30, screen_ask_about_save, {
    const uint32_t screen = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Only somebody who has a place to store can lose a saved game, and only a game alone is saved
    if (Call(ctx, base, controller_get_storage, user, 0u) == kNone || Call(ctx, base, session_get_player_count) != 1)
        return 0;
    menu_pages::AskQuestion(ctx, base, screen, user, questions::kCampaignChangingSettingWillDeleteSavedGame, true);
    return 1;
})

// Goes to one of the three lists on the page with the skulls, and shows the texts that belong to it.
//   In:  r3 screen: the page
//        r4 part: 1 = difficulty, 2 = gold skulls, 3 = silver skulls
//        r5 line: which line of it
// (name unconfirmed)
H3_REPLACE_INT(824C2DC0, skull_page_go_to, {
    const uint32_t screen = ctx.r3.u32, part = ctx.r4.u32, line = ctx.r5.u32;
    GuestFrame frame(ctx, base, 160);
    enum { kDifficulty = 1, kGold = 2, kSilver = 3 };
    const auto Find = [&](uint32_t kind, uint32_t name) { return Call(ctx, base, widget_find_child, screen, kind, name); };
    // Find all parts of the page
    const uint32_t difficultyList = Find(widgets::kList, menu::kCampaignSettings);
    const uint32_t goldList = Find(widgets::kList, menu::kPrimarySkulls), silverList = Find(widgets::kList, menu::kSecondarySkulls);
    const uint32_t goldTitle = Find(widgets::kText, menu::kPrimaryStatus), goldName = Find(widgets::kText, menu::kPrimarySkullDescription);
    const uint32_t goldText = Find(widgets::kText, menu::kPrimarySkullName), goldPicture = Find(widgets::kPicture, menu::kPrimarySkulls);
    const uint32_t silverTitle = Find(widgets::kText, menu::kSecondaryStatus), silverName = Find(widgets::kText, menu::kSecondarySkullDescription);
    const uint32_t silverText = Find(widgets::kText, menu::kSecondarySkullName), silverPicture = Find(widgets::kPicture, menu::kSecondarySkulls);
    const uint32_t skullFrame = Find(widgets::kPicture, menu::kMainSkull);
    const uint32_t difficultyTitle = Find(widgets::kText, menu::kScoringDescription), difficultyText = Find(widgets::kText, menu::kScoringName);
    // Go to the list
    if (const uint32_t list = part == kDifficulty ? difficultyList : part == kGold ? goldList : part == kSilver ? silverList : 0; list != 0)
        Call(ctx, base, list_go_to_data_line, screen, list, Signed16(line), 0u, 0u);
    // Each list has its own texts and its own picture; the frame around the picture is there for both kinds of skulls
    const auto Show = [&](uint32_t widget, bool isSeen) {
        if (widget != 0)
            Call(ctx, base, widget_set_visible, widget, isSeen ? 1u : 0u);
    };
    const bool isGold = part == kGold, isSilver = part == kSilver;
    for (uint32_t widget : { goldTitle, goldName, goldText, goldPicture })
        Show(widget, isGold);
    for (uint32_t widget : { silverTitle, silverName, silverText, silverPicture })
        Show(widget, isSilver);
    Show(skullFrame, isGold || isSilver);
    Show(difficultyTitle, !isGold && !isSilver);
    Show(difficultyText, !isGold && !isSilver);
    return 0;
})

// The stick or a button was used on the page with the skulls: goes from one of the three lists to the next one, or starts with A.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 controller, .., +24 1, 3 = up and down, 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C30C0, skull_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kHasLight = 60, kLitLine = 296, kInRow = 5, kMostGoldSkulls = 9;
    constexpr uint32_t kDifficulties = 1, kGoldSkulls = 2, kSilverSkulls = 3;
    // The page has three lists below each other; the skulls stand in rows of five
    const uint32_t difficultyList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kCampaignSettings);
    const uint32_t goldList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kPrimarySkulls);
    const uint32_t silverList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSecondarySkulls);
    const uint32_t otherList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSpinner);
    const auto Count = [&](uint32_t list) { return int32_t(Call(ctx, base, menu_list_count, list, 0u)); };
    const auto IsIn = [&](uint32_t list) { return True(CallMethod(ctx, base, list, kHasLight)); };
    const auto GoTo = [&](uint32_t which, uint32_t line) {
        Call(ctx, base, skull_page_go_to, screen, which, Signed16(line));
        return 1;
    };
    // (While the player changes a value with left and right, the stick belongs to that)
    switch (otherList == 0 ? Load32(event + menu_events::kInput) : 0)
    {
    case menu_events::kUp:
        if (goldList == 0)
            break;
        if (difficultyList != 0 && Count(difficultyList) > 0 && IsIn(goldList))
        {
            // From the first row of gold skulls up: the last difficulty
            if (int32_t(Load32(goldList + kLitLine)) < int32_t(kInRow))
                return GoTo(kDifficulties, Call(ctx, base, menu_list_get_line, difficultyList) - 1);
            break;
        }
        // From the silver skulls up: the gold skull above it, in the second row, which is shorter
        if (Count(goldList) > int32_t(kInRow) && silverList != 0 && IsIn(silverList))
        {
            const uint32_t line = Load32(silverList + kLitLine), lineAbove = line + kInRow;
            return GoTo(kGoldSkulls, int32_t(lineAbove) >= int32_t(kMostGoldSkulls) ? line : lineAbove);
        }
        break;
    case menu_events::kDown:
        if (goldList == 0)
            break;
        if (difficultyList != 0 && Count(goldList) > 0 && IsIn(difficultyList))
        {
            // From the last difficulty down: the first gold skull
            const uint32_t line = Load32(difficultyList + kLitLine);
            if (line == Call(ctx, base, menu_list_get_line, difficultyList) - 1)
                return GoTo(kGoldSkulls, 0);
            break;
        }
        // From the second row of gold skulls down: the silver skull below it, in the same column
        if (silverList != 0 && Count(silverList) > 0 && IsIn(goldList))
        {
            const uint32_t line = Load32(goldList + kLitLine);
            if (int32_t(line) >= int32_t(kInRow))
                return GoTo(kSilverSkulls, line % kInRow);
        }
        break;
    case menu_events::kButtonPressed:
        // A on a difficulty: there may be a question first
        if (IsIn(difficultyList) && Load32(event + menu_events::kButton) == menu_events::kA &&
            True(Call(ctx, base, screen_ask_about_save, screen, Load32(event + menu_events::kController))))
            return 0;
        break;
    }
    // Anything else is done as on every page
    return Call(ctx, base, screen_press_button, screen, event);
})

// Opens the page with the difficulties, with the one from before lit.
//   In:  r3 screen: the page {.., +252 which list, +256 which line is lit first, .., +6804 the difficulty}
// (name unconfirmed)
H3_REPLACE_INT(824C3388, difficulty_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, screen_open, screen);
    Store32(screen + 256, Load32(screen + 6804));
    Store32(screen + 252, names::kDifficulty);
    return result;
})

// Keeps the page with the difficulties up to date: the description and the picture of the lit one.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C33C8, difficulty_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    constexpr uint32_t kGetNumber = 44, kMostLines = 670;  // (the first one: a function of the list)
    GuestFrame frame(ctx, base, 64);
    // First what every page does
    Call(ctx, base, screen_update_and_check_user, screen, time);
    const uint32_t difficulties = menu_pages::FindList(screen, names::kDifficulty);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kDifficulty);
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kDifficultyImage);
    // The help text of the lit line
    const uint32_t listForHelp = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kDifficulty);
    uint32_t last = listForHelp;
    if (listForHelp != 0)
    {
        const uint32_t helpName = Load32(listForHelp + 284);
        last = Call(ctx, base, screen_show_help_from_list, screen, 0u, helpName, Call(ctx, base, menu_list_get_data_line, listForHelp), kMostLines);
    }
    if (difficulties == 0 || picture == 0)
        return last;
    // Which picture belongs to the lit line {.., +204 which one it shows}?
    const uint32_t numberAt = frame.Address(0);
    Store32(numberAt, kNone);
    const uint32_t hasPicture = CallMethod(ctx, base, difficulties, kGetNumber, Call(ctx, base, menu_list_get_data_line, list), menu::kImageIndex,
        numberAt);
    if (True(hasPicture))
        Store32(picture + 204, Load32(numberAt));
    return hasPicture;
})

// Makes the list with the difficulties.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824C34F0, difficulty_page_make_list, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 1912u);
    if (memory == 0)
        return 0;
    const uint32_t list = Call(ctx, base, difficulty_list_construct, memory);
    if (list == 0)
        return 0;
    // Give the list its name; the page keeps it with its other lists (+404)
    const uint32_t isOpen = CallMethod(ctx, base, list, 4, names::kDifficulty);
    return KeepList(ctx, base, screen, list, isOpen);
})

// The answer to a question that the page with the difficulties asked.
//   In:  r3 screen: the page
//        r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C35B0, difficulty_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // "The saved game will be deleted": with a yes the difficulty is taken
    if (Load32(answerHandle + 28) == questions::kCampaignChangingSettingWillDeleteSavedGame)
    {
        if (Load32(answerHandle + 24) == 0)
        {
            Call(ctx, base, controller_update_files_of_player, Load32(answerHandle + 16));
            Call(ctx, base, difficulty_page_take_choice, screen, Load32(answerHandle + 16));
        }
        return 1;
    }
    // "Choose where to save first": with a yes the console asks for a place
    if (Load32(answerHandle + 28) != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    if (Load32(answerHandle + 24) == 0)
        Call(ctx, base, user_begin_sign_in_check, Load32(answerHandle + 16));
    return 1;
})

// A difficulty was chosen: goes on with it, or asks a question about the saved game first.
//   In:  r3 screen: the page
//        r4 event: what happened {.., +16 the user, ..}
//        r5 listName: the list's name
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C3870, difficulty_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    if (listName != names::kDifficulty)
        return 0;
    // Somebody who plays alone and has a place to store would lose the saved game: ask first. Otherwise the choice counts at once
    if (Call(ctx, base, controller_get_storage, Load32(event + 16), 0u) != kNone
        && Call(ctx, base, session_get_player_count) == 1)
        menu_pages::AskQuestion(
            ctx, base, screen, Load32(event + 16), questions::kCampaignChangingSettingWillDeleteSavedGame, true);
    else
        Call(ctx, base, difficulty_page_take_choice, screen, Load32(event + 16));
    return 1;
})

// How many places there are to start a mission from.
//   In:  r3 list: the list {.., +1548 how many}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824C3968, start_place_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return SignedShort(list + 1548);
})

// The list with the places to start a mission from begins, empty.
//   In:  r3 list: the list {.., +1548 how many, +1550 one bit for each that can be used}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824C3978, start_place_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    Store32(list + 4, name);
    Store16(list + 1548, 0);
    Store16(list + 1550, 1);
    return 1;
})

// Fills the list with the places to start a mission from; those that no user of this console has reached yet can't be used.
//   In:  r3 list: the list {.., +268 the names, 32 letters each, .., +524 the descriptions, 128 letters each, .., +1548 how many, +1550
//          one bit for each that can be used}
//        r4 campaign: which campaign
//        r5 level: which mission
//   Out: r3 = how many can be used
// (name unconfirmed)
H3_REPLACE_INT(824C3998, start_place_list_fill, {
    const uint32_t list = ctx.r3.u32, campaign = ctx.r4.u32, level = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1376);
    constexpr uint32_t kUserSize = 2512, kMostMissions = 32, kMostPlaces = 4;
    // The list: names of 32 letters, descriptions of 128 letters, how many places, and a bit for each that can be used
    constexpr uint32_t kNames = 268, kTexts = 524, kCount = 1548, kUsable = 1550, kNameLetters = 32, kTextLetters = 128;
    const uint32_t description = frame.Address(0);  // of the level: {.., +2 (2 bytes) how many places, .., +8 their names, +264 their texts}
    if (!True(Call(ctx, base, level_picture_get, level, description)))
        return 0;
    const uint32_t mission = Call(ctx, base, campaign_get_index_of_level, campaign, level);
    if (level == kNone)
        return 0;
    // Copy the name and the description of each place. The last letter is always kept for the 0 that ends a text
    const auto CopyText = [&](uint32_t to, uint32_t from, uint32_t letters) {
        for (uint32_t i = 0; i < letters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (letters - 1) * 2, 0);
    };
    Store16(list + kUsable, 0);
    Store16(list + kCount, Load16(description + 2));
    for (uint32_t i = 0; int32_t(i) < Short(list + kCount); ++i)
    {
        CopyText(list + kNames + i * kNameLetters * 2, description + 8 + i * kNameLetters * 2, kNameLetters);
        CopyText(list + kTexts + i * kTextLetters * 2, description + 264 + i * kTextLetters * 2, kTextLetters);
    }
    // The user's settings have 4 bits for each mission, one for each place that they have reached
    const auto HasReached = [&](uint32_t user, uint32_t place) {
        if (int16_t(mission) < 0 || int16_t(mission) >= int16_t(kMostMissions) || place >= kMostPlaces)
            return false;
        const uint32_t bit = uint32_t(int32_t(int16_t(mission))) * kMostPlaces + place;
        return (Load32(kUserSettingsKept + user * kUserSize + 160 + (bit >> 5) * 4) & ShiftBit(bit & 31)) != 0;
    };
    // A place can be used if any user who plays here has reached it: those who are signed in, or play without an account. The first place
    // can always be used
    uint32_t usable = 0;
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        const uint32_t userAt = kConsoleUsers + user * kUserSize;
        if (!True(Call(ctx, base, user_is_signed_in, userAt)) && (Load16(userAt) & 4) == 0)
            continue;
        for (uint32_t place = 0; int32_t(place) < Short(list + kCount); ++place)
        {
            if ((Load16(list + kUsable) & ShiftBit(place)) != 0 || !(place == 0 || HasReached(user, place)))
                continue;
            Store16(list + kUsable, Load16(list + kUsable) | ShiftBit(place));
            ++usable;
        }
    }
    return usable;
})

// Tells which columns the list with the places to start from has: only kInsertionPoint.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824C3BE8, start_place_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    Store32(columns, menu::kInsertionPoint);
    Store32(countAt, Load32(countAt) + 1);
    return ctx.r3.u32;
})

// Gives the name or the description of a place to start from; one that can't be used has another text.
//   In:  r3 list: the list {.., +268 the names, .., +524 the descriptions, .., +1548 how many, +1550 one bit for each that can be used,
//          +1552 the texts}
//        r4 line: which line
//        r5 column: which column
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824C3C10, start_place_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(line) < 0 || int32_t(line) >= Short(list + 1548))
        return 0;
    // Which column? The two names follow each other: the name (0) and the description (1)
    if (column != menu::kInsertionPoint)
    {
        if (column != menu::kInsertionPointDescription)
            return 0;
        // It can be used: its own text; otherwise "locked"
        if ((SignedShort(list + 1550) & ShiftBit(line)) != 0)
        {
            Call(ctx, base, wchar_string_copy_1024, textAt, (line << 8) + list + 524);
            return 1;
        }
        Call(ctx, base, text_list_read, Load32(list + 1552), menu::kInsertionPointDescriptionLocked, textAt);
        return 1;
    }
    if ((SignedShort(list + 1550) & ShiftBit(line)) != 0)
    {
        Call(ctx, base, wchar_string_copy_1024, textAt, (line << 6) + list + 268);
        return 1;
    }
    const uint32_t result = Call(ctx, base, text_list_read, Load32(list + 1552), menu::kInsertionPointLocked, textAt);
    if (True(result))
        return 1;
    return 0;
})

// Opens the page with the missions, with the chosen one lit.
//   In:  r3 screen: the page {.., +6796 the campaign, +6800 the mission}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C3D48, mission_page_open, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kGetFirst = 24, kGetNext = 28, kGetMission = 68;  // functions of the list of missions
    GuestFrame frame(ctx, base, 48);
    // First what every page does
    Call(ctx, base, screen_open_with_script, screen);
    // The list on the screen shows the lines of the list in memory
    const uint32_t missions = menu_pages::FindList(screen, names::kLevel), list = Call(ctx, base, widget_find_child, screen, widgets::kList,
        names::kLevel);
    if (list == 0 || missions == 0)
        return list;
    uint32_t line = CallMethod(ctx, base, missions, kGetFirst);
    while (line != kNone)
    {
        // {.., +8 0 = it can be chosen, .., +400 the campaign, +404 the mission}
        const uint32_t mission = CallMethod(ctx, base, missions, kGetMission, line);
        if (mission != 0 && Load32(mission + 8) == 0 && Load32(mission + 400) == Load32(screen + 6796)
            && Load32(mission + 404) == Load32(screen + 6800))
            return Call(ctx, base, list_go_to_data_line, screen, list, line, 0u, 0u);
        line = CallMethod(ctx, base, missions, kGetNext, line);
    }
    return line;
})

// Makes a picture or a text part for the page with the missions.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824C3E80, mission_page_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == menu::kLevelImage)
    {
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 1112u);
        if (memory == 0)
            return 0;
        return Call(ctx, base, picture_widget_create_2, memory);
    }
    // Take memory for it; without memory it is left out
    const uint32_t memory2 = Call(ctx, base, menu_memory_allocate, 288u);
    if (memory2 != 0)
        return Call(ctx, base, text_widget_create, memory2);
    return 0;
})

// Makes the lists for the page with the missions: the missions, and the places to start from.
//   In:  r3 screen: the page {.., +320 its texts, .., +404 its lists, .., +532 how many, .., +6796 the campaign}
// (name unconfirmed)
H3_REPLACE_INT(824C4460, mission_page_make_lists, {
    constexpr uint32_t kPlaceListFunctions = 0x82053A60, kPlaceListOpen = 0x82053A64;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // The list with the missions.
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 0x8118u);
    if (memory != 0)
    {
        const uint32_t missionList = Call(ctx, base, map_list_construct, memory);
        if (missionList != 0)
        {
            const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
            // Fill it with the missions of the campaign, for the one who opened the page
            const uint32_t isMissionsOpen = CallMethod(ctx, base, missionList, 112, firstController, names::kLevel, Load32(screen + 6796));
            KeepList(ctx, base, screen, missionList, isMissionsOpen);
        }
    }
    // The list with the places where a mission can begin.
    const uint32_t placeList = Call(ctx, base, menu_memory_allocate, 1556u);
    if (placeList == 0)
        return 0;
    Store32(placeList + 1552, Load32(screen + 320));
    // Only the first place can be used until the player has chosen a mission
    Store16(placeList + 1550, 1);
    Store32(placeList, kPlaceListFunctions);
    Store32(placeList + 4, 0);
    Store32(placeList + 264, 0);
    Store16(placeList + 1548, 0);
    const uint32_t isPlacesOpen = CallIndirect(ctx, base, Load32(kPlaceListOpen), placeList, menu::kInsertionPoint);
    return KeepList(ctx, base, screen, placeList, isPlacesOpen);
})

// The answer to a question that the page with the missions asked.
//   In:  r3 screen: the page
//        r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C45E0, mission_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // "The saved game will be deleted": with a yes the mission is taken
    if (Load32(answerHandle + 28) == questions::kCampaignChangingSettingWillDeleteSavedGame)
    {
        if (Load32(answerHandle + 24) == 0)
        {
            Call(ctx, base, controller_update_files_of_player, Load32(answerHandle + 16));
            Call(ctx, base, mission_page_choose, screen, Load32(answerHandle + 16));
        }
        return 1;
    }
    // "Choose where to save first": with a yes the console asks for a place
    if (Load32(answerHandle + 28) != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    if (Load32(answerHandle + 24) == 0)
        Call(ctx, base, user_begin_sign_in_check, Load32(answerHandle + 16));
    return 1;
})

// Takes the lit mission and the lit place to start from: goes on to the difficulties, or back to the lobby.
//   In:  r3 screen: the page {.., +200 its number, .., +6792 what for: 0 = a new game, 1 = the lobby}
//        r4 the user
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C4690, mission_page_choose, {
    const uint32_t screen = ctx.r3.u32, user = ctx.r4.u32;
    constexpr uint32_t kDifficultyMessageFunctions = 0x82050CB0, kUserBytes = 2512, kMessageBytes = 76;
    constexpr uint32_t kGetMission = 68, kClose = 192;  // the first one is a function of the list, the other one of the page
    constexpr uint32_t kNewGame = 0, kLobby = 1;
    GuestFrame frame(ctx, base, 480);
    const uint32_t missions = menu_pages::FindList(screen, names::kLevel);
    const uint32_t missionList = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kLevel);
    const uint32_t placeList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kInsertionPoint);
    if (missions == 0 || missionList == 0)
        return placeList;
    const uint32_t mission = CallMethod(ctx, base, missions, kGetMission, Call(ctx, base, menu_list_get_data_line, missionList));
    if (mission == 0)
        return 0;
    // Copy the mission {its functions, .., +8 to +22, +24 texts, 376 bytes, +400 the campaign, +404 the mission, +408 (byte) it is still
    // locked, +410 (2 bytes) the place to start from}
    const uint32_t chosen = frame.Address(0);
    Store32(chosen, kLevelFunctions);
    Copy(chosen + 8, mission + 8, 12);
    for (uint32_t at = 20; at < 23; ++at)
        Store8(chosen + at, Load8(mission + at));
    uint32_t last = Call(ctx, base, memory_copy, chosen + 24, mission + 24, 376u);
    Store32(chosen + 400, Load32(mission + 400));
    Store32(chosen + 404, Load32(mission + 404));
    Store8(chosen + 408, Load8(mission + 408));
    // The place to start from is the lit line of the other list
    if (placeList != 0)
        last = Call(ctx, base, menu_list_get_data_line, placeList);
    Store16(chosen + 410, placeList != 0 ? last : 0);
    if (const uint32_t whatFor = Load32(screen + 6792); whatFor == kNewGame)
    {
        // Go on to the page with the difficulties. Tell it what has been chosen so far, and which difficulty the user had last time
        const uint32_t message = Call(ctx, base, menu_memory_allocate, kMessageBytes);
        if (message == 0)
            return 0;
        const uint32_t difficulty = Load32(kUserDifficulty + user * kUserBytes), above = Load32(screen + 64);
        Call(ctx, base, screen_request_construct, message, menu::kCampaignSelectDifficulty, user, Call(ctx, base, screen_get_window, screen), above);
        Store32(message + 64, Load32(chosen + 400));
        Store32(message + 68, Load32(chosen + 404));
        Store32(message + 72, difficulty);
        Store32(message + 60, 1);
        Store32(message, kDifficultyMessageFunctions);
        Store32(message + 48, Load32(screen + 200));
        return Call(ctx, base, menu_message_post, message);
    }
    else if (whatFor == kLobby)
    {
        // Give the choice to the lobby, and close this page
        Call(ctx, base, lobby_choose_thing, kLobbyChoices, user, chosen, 0u, kNone);
        return CallMethod(ctx, base, screen, kClose, 0u, 1u);
    }
    return last;
})

// A line of the page with the missions was pressed: a mission may have places to start from; then one of them is chosen next.
//   In:  r3 screen: the page {.., +6792 what for: 0 = a new game, 1 = the lobby}
//        r4 event: what happened
//        r5 listName: the list's name: kLevel for the missions, kInsertionPoint for the places
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C48E0, mission_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    constexpr uint32_t kGetLine = 20, kGetMission = 68;  // functions of a list on the screen, and of the list of missions
    constexpr uint32_t kForLobby = 1;
    GuestFrame frame(ctx, base, 80);
    const auto Choose = [&] { Call(ctx, base, mission_page_choose, screen, Load32(event + menu_events::kController)); };
    if (listName == names::kLevel)
    {
        // Which mission is it {.., +400 the campaign, +404 the level}? And how many places does it have?
        const uint32_t missions = menu_pages::FindList(screen, names::kLevel), places = menu_pages::FindList(screen, menu::kInsertionPoint);
        const uint32_t line = CallMethod(ctx, base, listPart, kGetLine, event, listName, listPart, data, 0u, Load32(screen + 532));
        const uint32_t mission = CallMethod(ctx, base, missions, kGetMission, line), level = Load32(mission + 404);
        if (level == kNone)
            return 0;
        const uint32_t placeCount = Call(ctx, base, start_place_list_fill, places, Load32(mission + 400), level);
        // Without places there is nothing to choose: go on at once. Else open the list with them
        if (int16_t(placeCount) <= 0)
            Choose();
        else if (const uint32_t list = Call(ctx, base, widget_find_own_list, listPart);
                 True(Call(ctx, base, list_widget_open_inner_list, list, menu::kInsertionPoint, menu::kInsertionPoint, 0u)))
            Call(ctx, base, list_go_to_data_line, screen, Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kInsertionPoint), 0u, 0u,
                0u);
        return 0;
    }
    if (listName != menu::kInsertionPoint)
        return 0;
    // A saved game can be lost in the lobby, when nobody else is there. Then ask first
    const bool isAlone = Load32(screen + 6792) == kForLobby && Call(ctx, base, session_get_player_count) == 1;
    const uint32_t controller = Load32(event + menu_events::kController);
    if (isAlone && Call(ctx, base, controller_get_storage, controller, 0u) != kNone)
        menu_pages::AskQuestion(ctx, base, screen, controller, questions::kCampaignChangingSettingWillDeleteSavedGame, true);
    else
        Choose();
    return 1;
})

// Gives the name of the lobby's title.
//   In:  r4 isHost: 1 for the one who leads the lobby
//   Out: r3 = the text's name
// (name unconfirmed)
H3_REPLACE_INT(824C4B58, campaign_lobby_get_title, {
    const uint32_t isHost = ctx.r4.u32;
    if (True(isHost))
        return menu::kOptionsLeaderCampaign;
    return menu::kOptionsMemberCampaign;
})

// Hands the page with the difficulties what the message says.
//   In:  r3 message: the message {.., +60 what for, +64 the mission, +68 the difficulty}
//        r4 screen: the page {.., +6792, +6796, +6800}
// (name unconfirmed)
H3_REPLACE_INT(824C4B98, difficulty_message_fill_page, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    // The page was opened by this message: from now on it knows for what, which campaign and which mission
    const uint32_t campaign = Load32(message + 64);
    const uint32_t whatFor = Load32(message + 60);
    Store32(screen + 6800, Load32(message + 68));
    Store32(screen + 6796, campaign);
    Store32(screen + 6792, whatFor);
    return ctx.r3.u32;
})

// Makes the three pieces of text that the campaign's lobby fills in: the mission, the difficulty and the place to start from.
//   In:  r3 screen: the page {.., +252 which list, +256 which line is lit first}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824C4C10, campaign_lobby_make_fill_ins, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kMissionTextName = 0x82053AD0, kDifficultyTextName = 0x82053AFC, kStartPlaceTextName = 0x82053B34;
    constexpr uint32_t kFillMission = 0x824C54E0, kFillDifficulty = 0x824C5588, kFillStartPlace = 0x824C5618;  // functions
    constexpr uint32_t kStartGame = 4;  // which line of the list
    GuestFrame frame(ctx, base, 32);
    // First the ones that every lobby has
    Call(ctx, base, lobby_make_fill_ins, screen);
    Store32(screen + 256, kStartGame);
    Store32(screen + 252, menu::kLobbyList);
    menu_pages::AddFillIn(ctx, base, screen, kMissionTextName, kFillMission);
    menu_pages::AddFillIn(ctx, base, screen, kDifficultyTextName, kFillDifficulty);
    return menu_pages::AddFillIn(ctx, base, screen, kStartPlaceTextName, kFillStartPlace);
})

// Gives the name of the text that explains how to start.
//   In:  r3 screen: the page {.., +6800 how many players}
//   Out: r3 = the text's name
// (name unconfirmed)
H3_REPLACE_INT(824C5068, campaign_lobby_get_start_text, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Somebody who plays alone and has a place to store can go on with a saved game
    const uint32_t controller = Call(ctx, base, lobby_get_only_user);
    uint32_t hasStorage = 0;
    if (controller <= 3 && Load32(screen + 6800) == 1)
    {
        const uint32_t storage = Call(ctx, base, controller_get_storage, controller, 0u);
        if (storage != kNone)
            hasStorage = 1;
    }
    if (True(hasStorage))
        return menu::kStartCampaignResume;
    // Everybody else begins anew
    return menu::kStartCampaignNew;
})

// A line of the campaign's lobby was pressed: opens the page for the mission or for the difficulty.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C50E8, campaign_lobby_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    constexpr uint32_t kDifficultyMessageFunctions = 0x82050CB0, kMissionMessageFunctions = 0x82053C54;
    constexpr uint32_t kGetLine = 20, kGetValue = 52;            // functions of a list on the screen, and of its data
    constexpr uint32_t kForLobbyLevel = 1, kForLobbyDifficulty = 2;  // what a page is opened for
    constexpr uint32_t kUsualCampaign = 1, kUsualLevel = 3005;
    GuestFrame frame(ctx, base, 112);
    // What does the chosen line stand for? Only two lines are special here; the others are as in every lobby
    const uint32_t chosen = frame.Address(0), campaign = frame.Address(4), level = frame.Address(8);
    uint32_t target = kNone;
    if (listName == menu::kLobbyList)
    {
        Store32(chosen, kNone);
        if (True(CallMethod(ctx, base, data, kGetValue, CallMethod(ctx, base, listPart, kGetLine), menu::kTarget, chosen)))
            target = Load32(chosen);
    }
    if (target != names::kLevel && target != names::kDifficulty)
        return Call(ctx, base, lobby_press_line, screen, event, listName, listPart, data);

    // Opens a page over this one. Without memory for it nothing happens
    const auto Begin = [&](uint32_t message, uint32_t page) {
        const uint32_t above = Load32(screen + 64), controller = Load32(event + menu_events::kController), window = Call(ctx, base,
            screen_get_window, screen);
        Call(ctx, base, screen_request_construct, message, page, controller, window, above);
    };
    const auto Finish = [&](uint32_t message, uint32_t functions) {
        Store32(message, functions);
        Store32(message + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, message);
    };
    if (target == names::kDifficulty)
    {
        if (const uint32_t message = Call(ctx, base, menu_memory_allocate, 76u); message != 0)
        {
            const uint32_t difficulty = Call(ctx, base, lobby_get_difficulty);
            Begin(message, menu::kCampaignSelectDifficulty);
            Store32(message + 60, kForLobbyDifficulty);
            Store32(message + 64, 1);
            Store32(message + 68, kNone);
            Store32(message + 72, difficulty);
            Finish(message, kDifficultyMessageFunctions);
        }
        return 1;
    }
    // The mission that is chosen now. (If the lobby knows none yet: the first one of campaign 1)
    Store32(level, kUsualLevel);
    Store32(campaign, kUsualCampaign);
    Call(ctx, base, network_session_get_map_ids, campaign, level);
    if (const uint32_t message = Call(ctx, base, menu_memory_allocate, 72u); message != 0)
    {
        Begin(message, menu::kCampaignSelectLevel);
        Store32(message + 60, kForLobbyLevel);
        Store32(message + 64, Load32(campaign));
        Store32(message + 68, Load32(level));
        Finish(message, kMissionMessageFunctions);
    }
    return 1;
})

// X was pressed in the campaign's lobby: the one who leads it can change its kind; while it counts down, it stops.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C52C8, campaign_lobby_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isRunning = Call(ctx, base, life_cycle_game_is_running);
    // X was pressed
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kX)
    {
        if (True(isRunning))
        {
            Call(ctx, base, lobby_stop_countdown, Load32(event + menu_events::kController));
            return 1;
        }
        // Only the one who leads the lobby may open the page with the settings
        const uint32_t isHost = Call(ctx, base, network_session_is_host);
        if (!True(isHost))
            return 1;
        // Take memory for it; without memory it is left out
        const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u);
        if (message == 0)
            return 1;
        const uint32_t above = Load32(screen + 64);
        const uint32_t controller = Load32(event + menu_events::kController);
        const uint32_t window = Call(ctx, base, screen_get_window, screen);
        Call(ctx, base, screen_request_construct, message, menu::kCampaignSettings, controller, window, above);
        Store32(message + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, message);
        return 1;
    }
    return Call(ctx, base, lobby_handle_event, screen, event);
})

// Writes the name of the chosen mission.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824C54E0, campaign_lobby_fill_mission, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2960);
    // Nothing, if there is no mission
    Store16(frame.Address(880), 0);
    const uint32_t mapIds = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
    if (True(mapIds))
    {
        // Look for the mission in the table of all levels; +8 of its entry is the name
        const uint32_t result = Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(frame.Address(0)), frame.Address(16));
        if (True(result))
            Call(ctx, base, wchar_string_copy_1024, frame.Address(880), frame.Address(24));
    }
    // Not more letters than there are
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(880), mostLetters);
    return 1;
})

// Writes the name of the place that the mission starts from.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824C5618, campaign_lobby_fill_start_place, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1360);
    // Which mission is chosen?
    const uint32_t mapIds = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
    if (!True(mapIds))
        return 0;
    // The place that is chosen, and the names of all places of the mission (64 bytes each)
    const uint32_t startPlace = Call(ctx, base, lobby_get_start_place);
    const uint32_t isFound = Call(ctx, base, level_picture_get, Load32(frame.Address(0)), frame.Address(16));
    if (True(isFound) && int16_t(startPlace) >= 0 && int16_t(startPlace) < Short(frame.Address(18)))
    {
        Call(ctx, base, ustrncpy, text, (Signed16(startPlace) << 6) + frame.Address(24), size);
        return 1;
    }
    return 0;
})

// Gives the name of the lobby's title.
//   In:  r4 isHost: 1 for the one who leads the lobby
//   Out: r3 = the text's name
// (name unconfirmed)
H3_REPLACE_INT(824C56B8, matchmaking_lobby_get_title, {
    const uint32_t isHost = ctx.r4.u32;
    if (True(isHost))
        return menu::kOptionsLeaderMatchmaking;
    return menu::kOptionsMemberMatchmaking;
})

// Makes the three pieces of text that the lobby for players from the internet fills in.
//   In:  r3 screen: the page {.., +252 which list, +256 which line is lit first}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824C5778, matchmaking_lobby_make_fill_ins, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kGameListTextName = 0x82053C64, kFirstLimitTextName = 0x82053C98, kSecondLimitTextName = 0x82053CE8;
    constexpr uint32_t kFillGameList = 0x824C6170, kGetFirstLimitText = 0x824C6280, kGetSecondLimitText = 0x824C6308;  // functions
    constexpr uint32_t kFourthLine = 3;
    GuestFrame frame(ctx, base, 32);
    // First the ones that every lobby has
    Call(ctx, base, lobby_make_fill_ins, screen);
    Store32(screen + 256, kFourthLine);
    Store32(screen + 252, menu::kLobbyList);
    menu_pages::AddFillIn(ctx, base, screen, kGameListTextName, kFillGameList);
    menu_pages::AddFillIn(ctx, base, screen, kFirstLimitTextName, kGetFirstLimitText);
    return menu_pages::AddFillIn(ctx, base, screen, kSecondLimitTextName, kGetSecondLimitText);
})

// Shows how many people play now: the name of the chosen list of games alone or with its number, and the number of all.
//   In:  r3 screen: the page {.., +6800 what the players may do}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C5A18, matchmaking_lobby_update_limits, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kPublicLobby = 2, kPlayers = 0x1C16C, kPlayersOfList = 0x1C170;
    GuestFrame frame(ctx, base, 144);
    // Is a list of games chosen? Only the lobby for players from the internet has one
    const bool hasGameList = Call(ctx, base, match_lobby_get_choice_number) == kPublicLobby
        && True(Call(ctx, base, session_find_game_list, Call(ctx, base, session_get_game_list_number), frame.Address(0)));
    // How many people play now, altogether and in this list; 0 or less if that isn't known
    Call(ctx, base, match_statistics_update_2, screen + 6800, screen + kPlayers, screen + kPlayersOfList);
    const uint32_t numbers = Call(ctx, base, matchmaking_lobby_get_limits, screen);
    const bool isAllKnown = numbers != 0 && int32_t(Load32(numbers)) > 0, isListKnown = numbers != 0 && int32_t(Load32(numbers + 4)) > 0;
    const auto Show = [&](uint32_t name, bool isVisible) {
        const uint32_t text = Call(ctx, base, widget_find_child, screen, widgets::kText, name);
        return text != 0 ? Call(ctx, base, widget_set_visible, text, isVisible ? 1u : 0u) : 0;
    };
    Show(menu::kHopperName, hasGameList && !isListKnown);
    Show(menu::kHopperPopulation, hasGameList && isListKnown);
    return Show(menu::kTotalPopulation, isAllKnown);
})

// The answer to a question that the lobby for players from the internet asked.
//   In:  r3 screen: the page
//        r4 answerHandle: the answer: {.., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C5D48, matchmaking_lobby_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // "Play over the internet from now on?"
    if (Load32(answerHandle + 28) == questions::kMatchmakingLobbySwitchToLive)
    {
        if (Load32(answerHandle + 24) == 0)
        {
            const uint32_t lastNumber = Call(ctx, base, shared_state_get_last_network_kind);
            // With a yes: over the internet, as the last time
            Call(ctx, base, lobby_set_network_kind, lastNumber);
        }
        return 1;
    }
    return Call(ctx, base, lobby_handle_leave_answer, screen, answerHandle);
})

// X was pressed in the lobby for players from the internet: opens another page; while it counts down, it stops.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C5DC8, matchmaking_lobby_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isRunning = Call(ctx, base, life_cycle_game_is_running);
    // X was pressed
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kX)
    {
        if (True(isRunning))
        {
            Call(ctx, base, lobby_stop_countdown, Load32(event + menu_events::kController));
            return 1;
        }
        // Take memory for it; without memory it is left out
        // Open the page with the special settings for this kind of lobby
        const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u);
        if (message == 0)
            return 1;
        const uint32_t above = Load32(screen + 64);
        const uint32_t controller = Load32(event + menu_events::kController);
        const uint32_t window = Call(ctx, base, screen_get_window, screen);
        Call(ctx, base, screen_request_construct, message, menu::kPregameAdvancedOptionsMatchmaking, controller, window, above);
        Store32(message + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, message);
        return 1;
    }
    return Call(ctx, base, lobby_handle_event, screen, event);
})
