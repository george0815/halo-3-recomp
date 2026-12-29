// Functions for more pages: the last of the player's settings, a picture on the whole screen, questions to the player, a new rank, and
// the skulls.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "interface/list_columns.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(82221D70, picture_list_open);
H3_GAME_FUNCTION(82221EC0, picture_list_close);
H3_GAME_FUNCTION(82222338, picture_list_begin_loading);
H3_GAME_FUNCTION(82222A98, picture_list_update);
H3_GAME_FUNCTION(82222C78, picture_list_show_loaded);
H3_GAME_FUNCTION(8246BD20, session_find_local_player);
H3_GAME_FUNCTION(8246C9D0, network_session_get_player);
H3_GAME_FUNCTION(8247E4F8, user_settings_note_change);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484158, rank_get_full_text);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82486BA0, screen_show_text_from_list);
H3_GAME_FUNCTION(82486CA0, screen_get_constant);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82492460, picture_widget_load_from_memory);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82494920, player_message_remove);
H3_GAME_FUNCTION(824C0540, online_picture_page_continue);
H3_GAME_FUNCTION(824C0E18, alert_find_message);
H3_GAME_FUNCTION(824C1458, question_page_send_answer);
H3_GAME_FUNCTION(824C1770, rank_page_show_player);
H3_GAME_FUNCTION(824C1C80, experience_page_show_player);
H3_GAME_FUNCTION(824C1DC0, widget_show_rank);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2DE8, list_widget_choose_by_number);
H3_GAME_FUNCTION(824E8E40, main_page_handle_event);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::menu_lists::AddColumns;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how the number is written
    constexpr uint32_t kGoldSkullDescriptions = 0x820245FC;  // the names of the texts that describe the gold skulls
    constexpr uint32_t kGoldSkullNames = 0x82024620;  // the names of the texts with the names of the gold skulls
    constexpr uint32_t kFirstSwitches = 0x83140304;  // a yes or no of each user
    constexpr uint32_t kSecondSwitches = 0x83140305;  // another one
    constexpr uint32_t kThirdSwitches = 0x83140306;  // another one
}

// Always gives the same number.
//   Out: r3 = 5120
// (name unconfirmed)
H3_REPLACE_INT(824C0E90, get_fixed_number_c0e90, {
    return 5120;
})

// Gives how many answers the list of a question has.
//   In:  r3 record: the list
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824C0E98, answer_list_get_count, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 284);
})

// Writes the description of the lit setting, or of the lit choice if one of the two lists is open.
//   In:  r3 screenHandle: the page {.., +216 the lit line, .., +220 nothing can be lit}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BF0E8, display_page_fill_description, {
    constexpr uint32_t kGetName = 52, kHasLight = 60;  // methods of a list's lines, and of a list on the screen
    constexpr uint32_t kReadText = 124;                // of a screen
    constexpr uint32_t kMostLetters = 1024;
    const uint32_t page = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2128);
    // Writes the description of one line of a list, if it has any
    const auto Describe = [&](uint32_t lines, uint32_t line) -> uint32_t {
        const uint32_t nameAt = frame.Address(0), letters = frame.Address(16);
        if (!True(CallMethod(ctx, base, lines, kGetName, line, names::kDescription, nameAt)) || Load32(nameAt) == kNone)
            return 0;
        Store16(letters, 0);
        if (!True(CallMethod(ctx, base, page, kReadText, Load32(nameAt), letters)))
            return 0;
        Call(ctx, base, ustrncpy, text, letters, size > kMostLetters ? kMostLetters : size);
        return 1;
    };
    // Which list is in use?
    const uint32_t litPart = Load8(page + 220) == 0 ? Load32(page + 216) : 0;
    const uint32_t litList = litPart != 0 ? Call(ctx, base, widget_find_own_list, litPart) : 0;
    // The list of settings on the left side of the page
    const uint32_t settings = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kSidebar);
    const uint32_t settingLines = settings != 0 ? Call(ctx, base, list_widget_get_data, settings) : 0;
    if (litList == settings && settingLines != 0)
        return Describe(settingLines, Call(ctx, base, menu_list_get_data_line, settings));

    // Or the user chooses from one of the two lists for a setting
    const uint32_t subtitles = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kDisplaySubtitles);
    const uint32_t brightness = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kDisplayBrightness);
    for (const uint32_t list : {subtitles, brightness})
        if (list != 0 && True(CallMethod(ctx, base, list, kHasLight)))
        {
            const uint32_t lines = Call(ctx, base, list_widget_get_data, list);
            const uint32_t line = Call(ctx, base, menu_list_get_data_line, list);
            return lines != 0 && line != kNone ? Describe(lines, line) : 0;
        }
    return 0;
})

// Gives the names of the texts that say how three of the player's settings are now, each yes or no.
//   In:  r3 list: the list {.., +8 the designers' list, +12 the player's settings, +16 the screen}
//        r4 line: which line
//        r5 column: which column; 266 and 670 are what this list adds
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BF2D8, switch_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    // These two columns say how the setting is now. All others come from the designers' list
    if (line != kNone && (column == 266 || column == names::kDescription))
    {
        const uint32_t source = Load32(list + 8);
        Store32(frame.Address(0), kNone);
        const uint32_t hasName = CallMethod(ctx, base, source, 52, line, names::kName, frame.Address(0));
        if (!True(hasName))
            return 1;
        const uint32_t screen = Load32(list + 16);
        const uint32_t listCount = Load32(screen + 532);
        if (int32_t(listCount) <= 0)
            return 1;
        uint32_t at = screen + 404;
        uint32_t index = 0;
        uint32_t self = list;
        uint32_t setting = Load32(frame.Address(0));
        uint32_t count = listCount;
        // Each setting has a list with its choices: look for it
        while (true)
        {
            // +404 the lists of the screen, +4 of a list its name
            if (Load32(Load32(at) + 4) != setting)
            {
                const uint32_t nextIndex = index + 1;
                if (int32_t(nextIndex) >= int32_t(count))
                    break;
                at = at + 4;
                index = nextIndex;
                continue;
            }
            const uint32_t choices = Load32(((index + 101) << 2) + screen);
            if (choices == 0)
                return 1;
            uint32_t now = 0;
            // How it is now
            // The three switches stand in the user's settings at +276, +277 and +278
            switch (setting)
            {
            case menu::kFilmAutosaveCampaign:
                now = uint32_t(Load8(Load32(self + 12) + 276));
                break;
            case menu::kFilmAutosaveEditor:
                now = uint32_t(Load8(Load32(self + 12) + 278));
                break;
            case menu::kFilmAutosaveMultiplayer:
                now = uint32_t(Load8(Load32(self + 12) + 277));
                break;
            default:
                now = kNone;
                break;
            }
            const uint32_t firstLine = CallMethod(ctx, base, choices, 24);
            if (firstLine == kNone)
                return 1;
            // Look for the choice that counts now
            for (uint32_t choice = firstLine; choice != kNone; choice = CallMethod(ctx, base, choices, 28, choice))
            {
                const uint32_t functions = Load32(choices);
                Store32(frame.Address(4), kNone);
                const uint32_t hasValue = CallIndirect(ctx, base, Load32(functions + 44), choices, choice, names::kValue,
                    frame.Address(4));
                if (!True(hasValue) || Load32(frame.Address(4)) != now)
                    continue;
                Store32(frame.Address(8), kNone);
                // Its text, long or short
                const uint32_t columnB = column != names::kValue ? names::kDescription : names::kName;
                const uint32_t hasText = CallMethod(ctx, base, choices, 52, choice, columnB, frame.Address(8));
                if (True(hasText))
                    Store32(numberAt, Load32(frame.Address(8)));
                return 1;
            }
            return 1;
        }
        return 1;
    }
    const uint32_t sourceB = Load32(list + 8);
    return CallMethod(ctx, base, sourceB, 52, line, column, numberAt);
})

// Makes the piece of text that the page with three settings fills in.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BF4D8, switch_page_make_fill_in, {
    constexpr uint32_t kFilmAutosaveSettingDescriptionWord = 0x82052F78, kDisplayPageGetHelpText = 0x824BF920;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    // Take memory for it; without memory it is left out
    return AddFillIn(ctx, base, screen, kFilmAutosaveSettingDescriptionWord, kDisplayPageGetHelpText);
})

// Makes the list with three settings for the user.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824BF560, switch_page_make_list, {
    constexpr uint32_t kSwitchListFunctions = 0x82053090, kSwitchListBegin = 0x820530FC;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, screen_make_lists, screen);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // Only for one of the console's four users who is there
    if (firstController > 3)
        return firstController;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    Store32(frame.Address(0), kNone);
    const uint32_t childByKey = Call(ctx, base, ui_find_child_by_key, screen, menu::kSidebarItems, frame.Address(0));
    if (childByKey == 0)
        return 0;
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 20u);
    if (list == 0)
        return 0;
    Store32(list + 8, childByKey);
    Store32(list + 16, screen);
    Store32(list, kSwitchListFunctions);
    Store32(list + 4, 0);
    Store32(list + 12, userOffset + kUserSettingsKept);
    const uint32_t isReady = CallIndirect(ctx, base, Load32(kSwitchListBegin), list);
    // It is ready: enter it in the page
    return KeepList(ctx, base, screen, list, isReady);
})

// The A button was pressed on a choice for one of the three settings: it counts from now on.
//   In:  r3 screen: the page {.., +216 the lit line, .., +220 nothing can be lit}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 0 = the A button}
//   Out: r3 = 1 if it was used
H3_REPLACE_INT(824BF678, switch_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    constexpr uint32_t kUserBytes = 2512;
    GuestFrame frame(ctx, base, 96);
    // The lit line and its list
    const uint32_t lit = Load8(screen + 220) == 0 ? Load32(screen + 216) : 0, line = lit != 0 && Load32(lit + 8) == widgets::kLine ? lit : 0;
    const uint32_t list = line != 0 ? Call(ctx, base, widget_find_own_list, line) : 0,
                   data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    const bool isPressed =
        Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kA;
    const uint32_t controller = Load32(event + menu_events::kController), user = controller * kUserBytes;
    // Is the user still there?
    if (controller <= 3 && True(Call(ctx, base, user_is_present, kConsoleUsers + user)) && list != 0 && data != 0 && isPressed)
    {
        // Which choice it is: 0 off, all others on
        Store32(frame.Address(0), kNone);
        const uint32_t readNumber = Load32(Load32(data) + 44), dataLine = Call(ctx, base, menu_list_get_data_line, list);
        if (True(CallIndirect(ctx, base, readNumber, data, dataLine, names::kValue, frame.Address(0))))
        {
            // Set it, and note whether that is a change
            const auto Set = [&](uint32_t switches) {
                const uint32_t isOn = Load32(frame.Address(0)) != 0 ? 1 : 0;
                Call(ctx, base, user_settings_note_change, user + kUserSettingsKept, Load8(switches + user) != isOn ? 1u : 0u);
                Store8(switches + user, isOn);
            };
            switch (Load32(list + 64))
            {
            case menu::kFilmAutosaveCampaign:
                Set(kFirstSwitches);
                break;
            case menu::kFilmAutosaveMultiplayer:
                Set(kSecondSwitches);
                break;
            case menu::kFilmAutosaveEditor:
                Set(kThirdSwitches);
                break;
            }
            // The line shows it
            CallMethod(ctx, base, line, 108);
            return 1;
        }
    }
    return Call(ctx, base, main_page_handle_event, screen, event);
})

// Lights the choice in a list that fits the setting as it is now.
//   In:  r3 screen: the page
//        r4 list: the list on the screen
// (name unconfirmed)
H3_REPLACE_INT(824BF888, switch_page_light_choice, {
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Only for one of the console's four users who is there
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    uint32_t lastResult = 0;
    if (firstController > 3)
        return firstController;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    const uint32_t setting = Load32(list + 64);
    // Each of the three settings has a list with its choices: light the one that counts now
    if (setting == menu::kFilmAutosaveCampaign)
    {
        // Yes or no, 1 or 0
        const uint32_t choice = Load8(kFirstSwitches + userOffset);
        lastResult = isPresent;
        if (choice != kNone)
            return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, choice, 0u);
    }
    else if (setting == menu::kFilmAutosaveMultiplayer)
    {
        const uint32_t choice = Load8(kSecondSwitches + userOffset);
        lastResult = isPresent;
        if (choice != kNone)
            return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, choice, 0u);
    }
    else
    {
        lastResult = isPresent;
        // The third setting, else the second
        if (setting == menu::kFilmAutosaveEditor)
        {
            // 0xFFFFFFFF would mean that nothing is chosen. (A byte can never be that, so a choice is always lit)
            const uint32_t choice = Load8(kThirdSwitches + userOffset);
            if (choice != kNone)
                return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, choice, 0u);
        }
    }
    return lastResult;
})

// Writes the name of the picture.
//   In:  r3 screen: the page
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824BFB60, picture_page_fill_name, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    CallMethod(ctx, base, screen, 200);
    return 1;
})

// Writes the description of the picture.
//   In:  r3 screen: the page
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824BFB90, picture_page_fill_description, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    CallMethod(ctx, base, screen, 204);
    return 1;
})

// Writes which picture it is, counted from 1.
//   In:  r3 screen: the page {.., +6796 which one}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824BFBC0, picture_page_fill_number, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Only the number is used; the other arguments are what the original left in the registers
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, Load32(screen + 6796) + 1);
    return 1;
})

// Writes how many pictures there are.
//   In:  r3 screen: the page {.., +6792 the user's screenshots}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824BFC00, picture_page_fill_count, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t screenshots = Load32(screen + 6792);
    // +36008 how many. The arguments behind it are what the original left in the registers
    if (screenshots != 0)
    {
        Call(ctx, base, wide_text_print, text, size, kNumberFormat, Load32(screenshots + 36008));
        return 1;
    }
    // They aren't known yet
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, 0u);
    return 1;
})

// Makes the four pieces of text that the page with one large screenshot fills in: name, description, its number and how many there are;
// and asks for the user's screenshots.
//   In:  r3 screen: the page {.., +6792 the user's screenshots}
// (name unconfirmed)
H3_REPLACE_INT(824BFC58, picture_page_make_fill_ins, {
    constexpr uint32_t kScreenshotTitleWord = 0x82051AD0, kScreenshotDescriptionWord = 0x82051AF4, kPageIndexWord = 0x82053100,
        kPageCountWord = 0x82053118, kPicturePageFillName = 0x824BFB60, kPicturePageFillDescription = 0x824BFB90, kPicturePageFillNumber = 0x824BFBC0,
        kPicturePageFillCount = 0x824BFC00;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Take memory for it; without memory it is left out
    AddFillIn(ctx, base, screen, kScreenshotTitleWord, kPicturePageFillName);
    AddFillIn(ctx, base, screen, kScreenshotDescriptionWord, kPicturePageFillDescription);
    // Which one it is, and how many there are
    AddFillIn(ctx, base, screen, kPageIndexWord, kPicturePageFillNumber);
    AddFillIn(ctx, base, screen, kPageCountWord, kPicturePageFillCount);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // Whose pictures: those of the user who opened the page
    const uint32_t screenshots = Call(ctx, base, picture_list_open, firstController);
    Store32(screen + 6792, screenshots);
    return screenshots;
})

// Closes the page with one large screenshot.
//   In:  r3 screen: the page {.., +6792 the user's screenshots}
// (name unconfirmed)
H3_REPLACE_INT(824BFDD0, picture_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, screen_close_and_free, screen);
    if (Load32(screen + 6792) == 0)
        return result;
    return Call(ctx, base, picture_list_close);
})

// Keeps the page with one large screenshot up to date: loads the picture and shows it. Without any left it closes.
//   In:  r3 screen: the page {.., +6792 the user's screenshots, +6796 which one, +6800 which one is seen}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824BFE10, picture_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kScreenshotsPreview);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    Call(ctx, base, picture_list_update, Load32(screen + 6792));
    // A text while it is loading: the list itself, or the picture (+300)
    const bool isWaiting = Load32(Load32(screen + 6792) + 36012) != 0 || (picture != 0 && Load32(picture + 300) != kNone);
    if (const uint32_t waitText = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kInProgress); waitText != 0)
        Call(ctx, base, widget_set_visible, waitText, isWaiting ? 1u : 0u);
    // The user's screenshots {.., +36008 how many, +36012 0 when the list is complete, .., +36056 which one is loaded, +36060 (byte) one is}.
    // Is there one with the wanted number? If not, take the last one
    const uint32_t screenshots = Load32(screen + 6792);
    const uint32_t wanted = Load32(screen + 6796), count = screenshots != 0 ? Load32(screenshots + 36008) : 0;
    if (int32_t(wanted) < 0 || int32_t(wanted) >= int32_t(count))
    {
        if (Load32(screenshots + 36012) == 0)
            Store32(screen + 6796, int32_t(count) > 0 ? count - 1 : kNone);
        Store32(screen + 6800, kNone);
    }
    // None is left: close the page
    const uint32_t index = Load32(screen + 6796);
    if (index == kNone)
        return CallMethod(ctx, base, screen, 192, 0u, 1u);
    // It is seen already
    if (index == Load32(screen + 6800) || picture == 0)
        return screenshots;
    // Load it
    if (Load8(screenshots + 36060) == 0 || Load32(screenshots + 36056) != index)
    {
        Call(ctx, base, picture_list_begin_loading, screenshots, index);
        Call(ctx, base, memory_fill, picture + 596, 0u, 256u);
        return picture + 596;
    }
    // It is loaded: show it
    if (const uint32_t isShown = Call(ctx, base, picture_list_show_loaded, screenshots, picture, 1u, 1u); True(isShown))
    {
        Store32(screen + 6800, Load32(screen + 6796));
        return isShown;
    }
    // It is damaged: say so and close
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
    Call(ctx, base, player_message_show, kPlayerMessages, alerts::kContentItemCorrupt, 0u, 0u, controller, 0u, 1u);
    const uint32_t left = CallMethod(ctx, base, screen, 192, 0u, 1u);
    Store32(screen + 6796, kNone);
    return left;
})

// A button was pressed on the page with one large screenshot: B closes it, X opens what can be done with it, two others go to the next
// and the one before.
//   In:  r3 screen: the page {.., +6792 the user's screenshots, +6796 which one}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C0030, picture_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    constexpr uint32_t kOptionsFunctions = 0x82051C64;
    GuestFrame frame(ctx, base, 64);
    // What this page doesn't use, does what it does on all pages
    if (Load32(event + menu_events::kInput) != menu_events::kButtonPressed)
        return Call(ctx, base, screen_press_button, screen, event);
    // Goes some pictures on, and at the end of the list to its other end. (+36008 of the list is how many there are)
    const auto Move = [&](uint32_t step) {
        const uint32_t screenshots = Load32(screen + 6792), count = screenshots != 0 ? Load32(screenshots + 36008) : 0;
        if (int32_t(count) <= 0)
            return;
        const uint32_t index = Load32(screen + 6796) + step;
        const bool isInList = int32_t(index) >= 0 && int32_t(index) < int32_t(count);
        Store32(screen + 6796, isInList ? index : step == 1 ? 0 : count - 1);
    };
    switch (Load32(event + menu_events::kButton))
    {
    // Function 48 closes the page
    case menu_events::kB:
        CallMethod(ctx, base, screen, 192, 1u, 1u);
        return 1;
    case menu_events::kX:
    {
        // Take memory for the message that opens the page with the options; without memory it is left out
        const uint32_t wanted = Load32(screen + 6796), options = Call(ctx, base, menu_memory_allocate, 64u);
        if (options == 0)
            return 1;
        const uint32_t pageName = Load32(screen + 64), controller = Load32(event + menu_events::kController),
                       window = Call(ctx, base, screen_get_window, screen);
        Call(ctx, base, screen_request_construct, options, menu::kStartMenuHqScreenshotsItemOptions, controller, window, pageName);
        // 64 bytes {the functions, .., +48 where the light goes back to, .., +60 which picture}
        Store32(options, kOptionsFunctions);
        Store32(options + 48, Load32(screen + 200));
        Store32(options + 60, wanted);
        Call(ctx, base, menu_message_post, options);
        return 1;
    }
    case menu_events::kLeftBumper:
        Move(1);
        return 1;
    case menu_events::kRightBumper:
        Move(kNone);
        return 1;
    default:
        return Call(ctx, base, screen_press_button, screen, event);
    }
})

// Copies the name of the picture.
//   In:  r3 screen: the page {.., +6792 the user's screenshots, +6796 which one}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 and r7: only handed on
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(824C01D0, picture_page_copy_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t index = Load32(screen + 6796);
    if (int32_t(index) < 0)
        return text;
    const uint32_t screenshots = Load32(screen + 6792);
    const uint32_t count = Load32(screenshots + 36008);
    // 720 bytes for each picture; from +8 on its description, an object with functions
    if (int32_t(index) >= int32_t(count) || int32_t(index) >= int32_t(count))
        return text;
    const uint32_t offset = index * 720;
    const uint32_t entryPlace = offset + screenshots;
    const uint32_t description = entryPlace + 8;
    if (description != 0)
    {
        // Function 3 gives the name
        const uint32_t name = CallIndirect(ctx, base, Load32(Load32(entryPlace + 8) + 12), description, text, size, fourth, fifth, count,
            count);
        Call(ctx, base, ustrncpy, text, name, size);
    }
    return text;
})

// Copies the description of the picture.
//   In:  r3 screen: the page {.., +6792 the user's screenshots, +6796 which one}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 and r7: only handed on
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(824C0270, picture_page_copy_description, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t index = Load32(screen + 6796);
    if (int32_t(index) < 0)
        return text;
    const uint32_t screenshots = Load32(screen + 6792);
    const uint32_t count = Load32(screenshots + 36008);
    // 720 bytes for each picture; from +8 on its description, an object with functions
    if (int32_t(index) >= int32_t(count) || int32_t(index) >= int32_t(count))
        return text;
    const uint32_t offset = index * 720;
    const uint32_t entryPlace = offset + screenshots;
    const uint32_t description = entryPlace + 8;
    if (description != 0)
    {
        // Function 5 gives the text
        const uint32_t text_ = CallIndirect(ctx, base, Load32(Load32(entryPlace + 8) + 20), description, text, size, fourth, fifth, count,
            count);
        Call(ctx, base, ustrncpy, text, text_, size);
    }
    return text;
})

// Makes the two pieces of text that the page with a picture from the internet fills in: name and description.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824C0380, online_picture_page_make_fill_ins, {
    constexpr uint32_t kScreenshotTitleWord = 0x82051AD0, kScreenshotDescriptionWord = 0x82051AF4, kPicturePageFillName = 0x824BFB60,
        kPicturePageFillDescription = 0x824BFB90;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Take memory for it; without memory it is left out
    AddFillIn(ctx, base, screen, kScreenshotTitleWord, kPicturePageFillName);
    return AddFillIn(ctx, base, screen, kScreenshotDescriptionWord, kPicturePageFillDescription);
})

// Keeps the page with a picture from the internet up to date: a text is seen until the picture is there.
//   In:  r3 screen: the page {.., +7112 how far it is, 3 = done}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824C0468, online_picture_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kScreenshotsPreview);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    Call(ctx, base, online_picture_page_continue, screen);
    // Done, and the picture has nothing more to wait for?
    const bool isThere = Load32(screen + 7112) == 3 && (picture == 0 || Load32(picture + 300) == kNone);
    const uint32_t waitText = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kInProgress);
    if (waitText == 0)
        return 0;
    return Call(ctx, base, widget_set_visible, waitText, isThere ? 0u : 1u);
})

// Copies the name of the picture.
//   In:  r3 screen: the page {.., +6872 the name}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(824C0500, online_picture_page_copy_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    Call(ctx, base, ustrncpy, text, screen + 6872, size);
    return text;
})

// Copies the description of the picture.
//   In:  r3 screen: the page {.., +6904 the description}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(824C0510, online_picture_page_copy_description, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, utf8_string_to_wide, screen + 6904, text, size);
    return text;
})

// Shows a picture that has come from the internet.
//   In:  r3 screen: the page
//        r4 data: the file: {.., +12 how long the picture is, +16 the picture}
//        r5 size: how large the file is
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824C08D0, online_picture_page_show, {
    const uint32_t screen = ctx.r3.u32, data = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // 16 bytes come before the picture
    if (data == 0 || size < 16)
        return 0;
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kScreenshotsPreview);
    if (picture == 0)
        return 0;
    const uint32_t pictureSize = Load32(data + 12);
    const uint32_t bytes = data + 16;
    // Is it there as a whole?
    if (int32_t(pictureSize) <= int32_t(data - bytes + size))
        return Call(ctx, base, picture_widget_load_from_memory, picture, 1u, bytes, pictureSize, 1u);
    return 0;
})

// A button was pressed while a message is on the screen: takes it away, if the player may do that.
//   In:  r3 screen: the page {.., +6796, +6820 which message}
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C0D20, alert_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t isUsed = 0;
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
    {
        const uint32_t button = Load32(event + menu_events::kButton);
        // 0 the A button, 1 B, 12 the one that opens the menu
        if (button < menu_events::kX || button == menu_events::kStart)
        {
            const uint32_t message = Call(ctx, base, alert_find_message, screen);
            if (message != 0)
            {
                // Some messages can't be taken away
                const uint32_t mustStay = Load8(message + 1);
                if (mustStay == 0)
                {
                    const uint32_t whoSentIt = screen + 7336;
                    const uint32_t length = Call(ctx, base, ustrnlen_256, whoSentIt);
                    // A message can belong to a name (+7336)
                    const uint32_t sender = int32_t(length) <= 0 ? 0 : whoSentIt;
                    Call(ctx, base, player_message_remove, kPlayerMessages, Load32(screen + 6796), Load32(screen + 6820), sender);
                    CallMethod(ctx, base, screen, 192, 1u, 1u);
                }
                isUsed = Load32(event + menu_events::kButton) == menu_events::kStart && mustStay == 0 ? 0u : 1u;
            }
        }
    }
    if (!True(isUsed))
        return Call(ctx, base, screen_press_button, screen, event);
    return isUsed;
})

// Gives the name of the text for an answer.
//   In:  r3 list: the list {.., +268 the answers, .., +284 how many}
//        r4 line: which line
//        r5 column: which column; only 668
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824C0EA0, answer_list_get_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 284)))
        return 0;
    if (column != names::kName)
        return 0;
    // Each answer is the name of a text
    Store32(nameAt, Load32(((line + 67) << 2) + list));
    return 1;
})

// Opens the page with a question to the player.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824C0F98, question_page_open, {
    const uint32_t screen = ctx.r3.u32;
    return Call(ctx, base, screen_open_with_script, screen);
})

// Makes the list with the answers to a question.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many, .., +6816 the answers, .., +6832 how many}
// (name unconfirmed)
H3_REPLACE_INT(824C0FA0, question_page_make_list, {
    constexpr uint32_t kAnswerListFunctions = 0x82053460;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 288u);
    if (list == 0)
        return 0;
    const uint32_t answerCount = Load32(screen + 6832);
    Store32(list + 284, answerCount);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list, kAnswerListFunctions);
    if (int32_t(answerCount) > 0)
    {
        // Copy the answers
        for (uint32_t i = 0; i < answerCount; ++i)
            Store32(list + 268 + i * 4, Load32(screen + 6816 + i * 4));
    }
    const uint32_t isReady = CallMethod(ctx, base, list, 4, menu::kDialogItems);
    // Function 1 enters it with its name. Then it belongs to the page
    return KeepList(ctx, base, screen, list, isReady);
})

// Closes the page with a question. If the player gave no answer, the answer that is meant for this is given.
//   In:  r3 screen: the page {.., +6836 what B means: 0, 1 nothing, 2.. an answer, .., +6841 it is answered}
// (name unconfirmed)
H3_REPLACE_INT(824C10A8, question_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(screen + 6841) == 0)
    {
        const uint32_t whatBMeans = Load32(screen + 6836);
        // 2 to 5 mean the first to the fourth answer
        if (whatBMeans != 0 && whatBMeans != 1)
        {
            // Counted from 0
            uint32_t answerNumber = 0;
            // Nobody has pressed anything; who opened the page counts as the one who answers
            switch (whatBMeans)
            {
            case 2:
                break;
            case 3:
                answerNumber = 1;
                break;
            case 4:
                answerNumber = 2;
                break;
            default:
                answerNumber = 3;
                break;
            }
            const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
            Call(ctx, base, question_page_send_answer, screen, firstController, answerNumber);
        }
    }
    return Call(ctx, base, screen_close_and_free, screen);
})

// Keeps the page with a question up to date: its title, its text, and the help text.
//   In:  r3 screen: the page {.., +228 the help text, .., +6800 the title, +6804 the text, .., +6812 the name of the help text}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824C1160, question_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t helpText = Load32(screen + 228);
    Call(ctx, base, widget_give_to_child, screen, names::kTitle, Load32(screen + 6800));
    Call(ctx, base, widget_give_to_child, screen, menu::kMessage, Load32(screen + 6804));
    if (helpText != 0)
    {
        const uint32_t helpName = Load32(screen + 6812);
        // Another help text than the one that is shown
        if (Load32(helpText + 64) != helpName)
            Call(ctx, base, screen_change_shown_part, screen, 1u, helpName);
    }
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// B was pressed on the page with a question: closes it, if that is allowed.
//   In:  r3 screen: the page {.., +6836 what B means, 1 = nothing}
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C11D0, question_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kB)
    {
        // 1 means that one has to choose an answer. The button counts as used all the same
        if (Load32(screen + 6836) != 1)
            CallMethod(ctx, base, screen, 192, 1u, 1u);
        return 1;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// An answer was chosen: sends it to whoever has asked, and closes the page.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C1268, question_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Only the list with the answers
    if (listName != menu::kDialogItems)
        return 0;
    const uint32_t controller = Load32(event + 16);
    const uint32_t answerNumber = CallMethod(ctx, base, listPart, 20);
    Call(ctx, base, question_page_send_answer, screen, controller, answerNumber);
    // Function 48 closes the page
    CallMethod(ctx, base, screen, 192, 0u, 1u);
    return 1;
})

// Looks up a question among those that the designers have written, and takes its texts and its answers.
//   In:  r3 screen: the page {.., +6792 which question, .., +6800 the title, +6804 the text, .., +6812 help text, +6816 the answers, ..,
//          +6832 how many, +6836 what B means}
//        r4 question: the question's name
// (name unconfirmed)
H3_REPLACE_INT(824C1308, question_page_load, {
    const uint32_t screen = ctx.r3.u32, question = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t menuDefinitions = Call(ctx, base, user_interface_shared_globals_get);
    Store32(screen + 6792, question);
    if (menuDefinitions == 0)
        return 0;
    // 40 bytes for each question {+0 its name, +4 marks, +8 the title, +12 the text, +16 four answers, +32 the help text, +36 which answer is lit
    // first, +38 what B means}
    const uint32_t questionCount = Load32(menuDefinitions + 152), questionList = Load32(menuDefinitions + 156);
    for (uint32_t i = 0; int32_t(i) < int32_t(questionCount); ++i)
    {
        const uint32_t entry = questionList + i * 40;
        if (Load32(entry) != question)
            continue;
        const uint32_t helpName = Load32(entry + 32);
        Store32(screen + 6800, Load32(entry + 8));
        Store32(screen + 6804, Load32(entry + 12));
        Store16(screen + 6808, Load16(entry + 4));
        Store32(screen + 6812, helpName == 0 ? menu::kDefaultButtonKey : helpName);
        // Each answer goes behind those that are there. The first one always counts, the others only if they have a text
        for (uint32_t place = 16; place < 32; place += 4)
        {
            const uint32_t text = Load32(entry + place);
            if (place != 16 && text == 0)
                continue;
            Store32(screen + 6816 + Load32(screen + 6832) * 4, text);
            Store32(screen + 6832, Load32(screen + 6832) + 1);
        }
        // What B means, and which answer is lit first
        Store32(screen + 6836, SignedShort(entry + 38));
        Store32(screen + 252, menu::kDialogItems);
        Store32(screen + 256, SignedShort(entry + 36));
        break;
    }
    return menuDefinitions;
})

// Sends the answer to the page that has asked, once only.
//   In:  r3 screen: the page {.., +6792 which question, +6796 who has asked, .., +6840 nobody waits for it, +6841 it is answered, ..,
//          +6844 a number from the one who asks}
//        r4 controller: who has answered
//        r5 answerNumber: which answer, from 0 on
// (name unconfirmed)
H3_REPLACE_INT(824C1458, question_page_send_answer, {
    constexpr uint32_t kAnswerFunctions = 0x8204E480;
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32, answerNumber = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t lastResult = screen;
    if (Load8(screen + 6840) == 0)
    {
        // Take memory for it; without memory it is left out
        const uint32_t message = Call(ctx, base, menu_memory_allocate, 36u);
        lastResult = message;
        if (message != 0)
        {
            const uint32_t question = Load32(screen + 6792);
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            const uint32_t asker = Load32(screen + 6796);
            Store32(message, kAnswerFunctions);
            // Is a game going on, and which tick is it?
            const uint32_t isRunning = TlsSlot(ctx, kGameTime) == 0 || Load8(TlsSlot(ctx, kGameTime)) == 0 ? 0u : 1u;
            const uint32_t now = True(isRunning) ? Load32(TlsSlot(ctx, kGameTime) + 12) : 0;
            // A message of kind 6 (an answer) {+4 when, +8 kind, +12 for whom, +16 controller, +20 window, +24 the answer, +28 the
            // question, +32 the number that the one who asked has given}
            Store32(message + 4, now);
            Store32(message + 12, asker);
            Store32(message + 16, controller);
            Store32(message + 20, window);
            Store32(message + 24, answerNumber);
            Store32(message + 28, question);
            Store32(message + 8, 6);
            Store32(message, kAnswerFunctions);
            Store32(message + 32, Load32(screen + 6844));
            const uint32_t isSent = Call(ctx, base, menu_message_post, message);
            Store8(screen + 6841, 1);
            return isSent;
        }
    }
    return lastResult;
})

// Keeps a page up to date that shows a title and a text.
//   In:  r3 screen: the page {.., +6792 the title, +6796 the text}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824C1548, two_text_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    Call(ctx, base, widget_give_to_child, screen, names::kTitle, Load32(screen + 6792));
    return Call(ctx, base, widget_give_to_child, screen, menu::kMessage, Load32(screen + 6796));
})

// Keeps a page with a notice up to date: its picture, title and text come from a list, and it can be closed only after some time.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many, .., +6792 which notice, +6796 when it can be closed}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824C1598, notice_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    const uint32_t listCount = Load32(screen + 532);
    if (int32_t(listCount) > 0)
    {
        uint32_t at = screen + 404;
        uint32_t index = 0;
        uint32_t count = listCount;
        // The list with the notices
        while (true)
        {
            // +404 the lists of the screen, +4 of a list its name
            if (Load32(Load32(at) + 4) != menu::kSpartanMilestoneItems)
            {
                const uint32_t nextIndex = index + 1;
                if (int32_t(nextIndex) >= int32_t(count))
                    break;
                at = at + 4;
                index = nextIndex;
                continue;
            }
            const uint32_t list = Load32(((index + 101) << 2) + screen);
            if (list == 0)
                break;
            const uint32_t firstLine = CallMethod(ctx, base, list, 24);
            if (firstLine == kNone)
                break;
            // The line for this one
            for (uint32_t line = firstLine; line != kNone; line = CallMethod(ctx, base, list, 28, line))
            {
                const uint32_t hasNumber = CallMethod(ctx, base, list, 44, line, names::kValue, frame.Address(0));
                // Each notice has a number (kValue); function 7 of the list gives the next line
                if (!True(hasNumber) || Load32(frame.Address(0)) != Load32(screen + 6792))
                    continue;
                if (line == kNone)
                    break;
                // Its picture
                const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, names::kImage);
                if (picture != 0)
                {
                    const uint32_t hasPicture = CallMethod(ctx, base, list, 44, line, 1013u, frame.Address(0));
                    if (True(hasPicture))
                    {
                        Call(ctx, base, widget_set_visible, picture, 1u);
                        Store32(picture + 204, Load32(frame.Address(0)));
                    }
                    else
                        Call(ctx, base, widget_set_visible, picture, 0u);
                }
                // Its title and its text
                Call(ctx, base, screen_show_text_from_list, screen, names::kTitle, menu::kSpartanMilestoneItems, line, 669u);
                Call(ctx, base, screen_show_text_from_list, screen, names::kDescription, menu::kSpartanMilestoneItems, line, 670u);
                break;
            }
            break;
        }
    }
    Call(ctx, base, rank_page_show_player, screen);
    // The help text says whether it can be closed now
    const uint32_t now = Call(ctx, base, system_milliseconds);
    if (now <= Load32(screen + 6796))
        return Call(ctx, base, screen_change_shown_part, screen, 1u, menu::kButtonKeyWait);
    return Call(ctx, base, screen_change_shown_part, screen, 1u, menu::kButtonKeyAOk);
})

// A was pressed on the page with a notice: closes it if enough time has gone by.
//   In:  r3 screen: the page {.., +6796 when it can be closed}
//        r4 event: what happened: {.., +24 13 = pressed, +28 0 = the A button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C1A60, notice_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kA)
    {
        const uint32_t now = Call(ctx, base, system_milliseconds);
        // Nobody shall press a notice away before it could be read
        if (now > Load32(screen + 6796))
        {
            CallMethod(ctx, base, screen, 192, 0u, 1u);
            return 1;
        }
    }
    // Everything else is handled as on every page
    return Call(ctx, base, screen_press_button, screen, event);
})

// Opens the page that shows a new rank, with a sound.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824C1AF0, rank_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    return Call(ctx, base, menu_play_sound, 18u, Load32(screen + 364));
})

// Keeps the page with a new rank up to date: the old rank and the new one. It closes by itself after a while.
//   In:  r3 screen: the page {.., +204 when it was opened, .., +6792 the old rank, +6796 its grade, +6800 the new rank, +6804 its grade}
//        r4 now: the time
// (name unconfirmed)
H3_REPLACE_INT(824C1B28, rank_page_update, {
    const uint32_t screen = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, screen_update_and_check_user, screen, now);
    // The designers say how long
    const uint32_t howLong = Call(ctx, base, screen_get_constant, screen, menu::kSpartanRankDisplayTime);
    const uint32_t oldRank = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kSpartanOldRankGroup);
    const uint32_t newRank = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kSpartanNewRankGroup);
    Store8(screen + 249, 0);
    const uint32_t isPlayerShown = Call(ctx, base, experience_page_show_player, screen);
    uint32_t lastResult = isPlayerShown;
    if (oldRank != 0)
        lastResult = Call(ctx, base, widget_show_rank, oldRank, Load32(screen + 6792), Load32(screen + 6796));
    if (newRank != 0)
        lastResult = Call(ctx, base, widget_show_rank, newRank, Load32(screen + 6800), Load32(screen + 6804));
    // It is still to be seen
    if ((now - Load32(screen + 204)) <= howLong)
        return lastResult;
    return CallMethod(ctx, base, screen, 192, 0u, 1u);
})

// Gives a part of the page the color of the player's armor.
//   In:  r3 widget: the part
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824C1BF8, rank_page_color_player, {
    const uint32_t widget = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, widget_refresh_inside, widget, second);
    const uint32_t controller = Call(ctx, base, widget_get_controller, widget);
    if (controller == kNone)
        return controller;
    // Nobody has it, or everybody
    if (controller == 255)
        return controller;
    const uint32_t localPlayer = Call(ctx, base, session_find_local_player, controller);
    if (localPlayer == kNone)
        return localPlayer;
    const uint32_t player = Call(ctx, base, network_session_get_player, localPlayer);
    if (player == 0)
        return 0;
    // +33 of a player in the session: the color of the armor
    const uint32_t color = Load8(player + 33);
    const uint32_t picture = Call(ctx, base, widget_find_child, widget, widgets::kPicture, menu::kBaseColor);
    return Call(ctx, base, widget_color_apply, picture, Signed8(color), 0u);
})

// Shows a rank: its picture and its name.
//   In:  r3 widget: the part
//        r4 the rank, 0 to 13
//        r5 grade: the grade in it, 0 to 3
// (name unconfirmed)
H3_REPLACE_INT(824C1DC0, widget_show_rank, {
    const uint32_t widget = ctx.r3.u32, rank = ctx.r4.u32, grade = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2096);
    const uint32_t picture = Call(ctx, base, widget_find_child, widget, widgets::kPicture, names::kImage);
    if (picture != 0)
    {
        // The picture that belongs to rank and grade.
        // 14 ranks with 4 grades each; -1 in the table: this one doesn't exist
        if (rank <= 13 && grade <= 3)
        {
            const uint32_t pictureNumber = Load32(kRankTable + (((rank << 2) + grade) << 2));
            if (pictureNumber == kNone)
                Call(ctx, base, widget_set_visible, picture, 0u);
            else
            {
                Call(ctx, base, widget_set_visible, picture, 1u);
                Store32(picture + 204, pictureNumber);
            }
        }
        else
            Call(ctx, base, widget_set_visible, picture, 0u);
    }
    const uint32_t nameText = Call(ctx, base, widget_find_child, widget, widgets::kText, names::kTitle);
    uint32_t lastResult = nameText;
    // The name of the rank below the picture.
    if (nameText == 0)
        return lastResult;
    Store16(frame.Address(0), 0);
    const uint32_t fullText = Call(ctx, base, rank_get_full_text, rank, grade, 0u, frame.Address(0));
    if (True(fullText))
    {
        Call(ctx, base, widget_set_visible, nameText, 1u);
        // Function 35 of a text gives it new letters
        return CallMethod(ctx, base, nameText, 140, frame.Address(0));
    }
    return Call(ctx, base, widget_set_visible, nameText, 0u);
})

// Tells which gold skulls the users of this console have found, all taken together.
//   Out: r3 = one bit for each
// (name unconfirmed)
H3_REPLACE_INT(824C1EC0, users_get_gold_skulls, {
    GuestFrame frame(ctx, base, 48);
    uint32_t skulls = 0;
    uint32_t user = 0;
    do
    {
        // 2512 bytes for each of the four users; bit 4 of the first word: they play as a guest, without a profile of their own
        const uint32_t userOffset = user * 2512;
        const uint32_t consoleUser = userOffset + kConsoleUsers;
        const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, consoleUser);
        const uint32_t canCount = True(isSignedIn) || ((uint32_t(Load16(kConsoleUsers + userOffset)) >> 2) & 1) != 0 ? 1u : 0u;
        // Everybody who is here counts
        const uint32_t skullsNow = True(canCount) ? Load32(kUserGoldSkulls + userOffset) | skulls : skulls;
        const uint32_t nextUser = NextUser(user);
        skulls = skullsNow;
        user = nextUser;
    } while (user != kNone);
    return skulls;
})

// Tells which silver skulls the users of this console have found, all taken together.
//   Out: r3 = one bit for each
// (name unconfirmed)
H3_REPLACE_INT(824C1F50, users_get_silver_skulls, {
    GuestFrame frame(ctx, base, 48);
    uint32_t skulls = 0;
    uint32_t user = 0;
    do
    {
        // 2512 bytes for each of the four users; bit 4 of the first word: they play as a guest, without a profile of their own
        const uint32_t userOffset = user * 2512;
        const uint32_t consoleUser = userOffset + kConsoleUsers;
        const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, consoleUser);
        const uint32_t canCount = True(isSignedIn) || ((uint32_t(Load16(kConsoleUsers + userOffset)) >> 2) & 1) != 0 ? 1u : 0u;
        // Everybody who is here counts
        const uint32_t skullsNow = True(canCount) ? Load32(kUserSilverSkulls + userOffset) | skulls : skulls;
        const uint32_t nextUser = NextUser(user);
        skulls = skullsNow;
        user = nextUser;
    } while (user != kNone);
    return skulls;
})

// The list of the gold skulls begins.
//   In:  r3 the list
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824C2070, gold_skull_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    Store32(list + 4, name);
    return 1;
})

// Tells which columns the list of the gold skulls has: five of them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824C2080, gold_skull_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // Each column goes behind the last one: its picture, how it is as a number, how it is as a text, the description and the
    // name
    Store32(countAt, 0);
    AddColumns(columns, countAt, { menu::kPrimarySkullImage });
    // The count is written after each one
    AddColumns(columns, countAt, { menu::kPrimarySkullState, menu::kSkullStatus });
    // These two are names of texts
    AddColumns(columns, countAt, { menu::kSkullDescription, menu::kSkullName });
    return ctx.r3.u32;
})

// Looks up a number of a gold skull: its picture, or how it is: 0 not found, 1 on, 2 off.
//   In:  r3 list: the list {.., +268 how each skull is}
//        r4 line: which skull, 0 to 8
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824C2118, gold_skull_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    if (column != menu::kPrimarySkullImage)
    {
        // Column 1 is how it is
        if (column != menu::kPrimarySkullState)
            return 0;
        if (line > 8)
            return 0;
        Store32(numberAt, Load32(((line + 67) << 2) + list));
        return 1;
    }
    if (line > 8)
        return 0;
    // Column 0 is the picture: 0 for one that isn't found, so that nobody sees which one is missing
    if (Load32(((line + 67) << 2) + list) == 0)
    {
        Store32(numberAt, 0);
        return 1;
    }
    Store32(numberAt, line + 1);
    return 1;
})

// Gives the names of the texts for a gold skull: how it is, its name and its description. For one that isn't found yet they are others.
//   In:  r3 list: the list {.., +268 how each skull is}
//        r4 line: which skull, 0 to 8
//        r5 column: which column
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824C2190, gold_skull_list_get_text_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (line > 8)
        return 0;
    const uint32_t state = Load32(((line + 67) << 2) + list);
    // Three columns: how it is (0), the name of the skull (1), and the text about it (2)
    if (column != menu::kSkullStatus)
    {
        if (column != menu::kSkullDescription)
        {
            if (column != menu::kSkullName)
                return 1;
            // Not found: only that it is locked. Else the tables have the names of the texts
            if (state == 0)
            {
                Store32(nameAt, menu::kSkullsLockedTitle);
                return 1;
            }
            Store32(nameAt, Load32(kGoldSkullDescriptions + (line << 2)));
            return 1;
        }
        if (state == 0)
        {
            Store32(nameAt, menu::kSkullsLocked);
            return 1;
        }
        Store32(nameAt, Load32(kGoldSkullNames + (line << 2)));
        return 1;
    }
    // 1 is on, 2 is off
    if (state >= 1)
    {
        if (state != 1)
        {
            // Other numbers have no text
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

// Tells which columns the list of the silver skulls has: two of them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824C2308, silver_skull_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // Its picture, and how it is
    Store32(countAt, 0);
    AddColumns(columns, countAt, { menu::kSecondarySkullImage, menu::kSecondarySkullState });
    return ctx.r3.u32;
})

// Looks up a number of a silver skull: its picture, or how it is: 0 not found, 1 on, 2 off.
//   In:  r3 list: the list {.., +272 how each skull is}
//        r4 line: which skull, 0 to 3
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824C2348, silver_skull_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    if (column == menu::kSecondarySkullImage)
    {
        const uint32_t nextLine = line + 1;
        if (nextLine <= 4)
        {
            // The picture is 0 for one that isn't found
            if (Load32(((line + 68) << 2) + list) == 0)
            {
                Store32(numberAt, 0);
                return 1;
            }
            // Else the pictures are counted from 1
            Store32(numberAt, nextLine);
            return 1;
        }
    }
    else
    {
        // Lines 0 to 3
        const uint32_t nextLine = line + 1;
        if (column == menu::kSecondarySkullState && nextLine <= 4)
        {
            Store32(numberAt, Load32(((line + 68) << 2) + list));
            return 1;
        }
    }
    return 0;
})
