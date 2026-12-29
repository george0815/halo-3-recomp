// Functions for the pages with the pictures that a player took in the game (screenshots), and for the page with the files that are being
// fetched from the internet.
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
#include "types/variables_network.h"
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
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E92B0, stored_file_head_get_text);
H3_GAME_FUNCTION(821E9350, stored_file_get_number_for_text);
H3_GAME_FUNCTION(821EBA98, text_widen_1024);
H3_GAME_FUNCTION(82221D70, picture_list_open);
H3_GAME_FUNCTION(82221EC0, picture_list_close);
H3_GAME_FUNCTION(82222338, picture_list_begin_loading);
H3_GAME_FUNCTION(82222A98, picture_list_update);
H3_GAME_FUNCTION(82222C78, picture_list_show_loaded);
H3_GAME_FUNCTION(823BB638, file_share_get_slot);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484370, size_get_text);
H3_GAME_FUNCTION(82484520, part_get_percent_text);
H3_GAME_FUNCTION(824845F0, time_get_date_text);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(824860A0, screen_handle_event);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248ADE8, text_widget_new);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C178, widget_find_before_and_ask);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(82491EB0, picture_widget_create_2);
H3_GAME_FUNCTION(82491F68, picture_widget_drop);
H3_GAME_FUNCTION(82492550, picture_widget_show_same);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824B6C60, screenshot_page_update_lines);
H3_GAME_FUNCTION(824B6D80, screenshot_page_update_small_pictures);
H3_GAME_FUNCTION(824B7040, screenshot_line_show_loaded);
H3_GAME_FUNCTION(824B7140, screenshot_line_take_over);
H3_GAME_FUNCTION(824B7280, screenshot_line_clear);
H3_GAME_FUNCTION(824B7348, screenshot_page_show_large);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2EB8, menu_list_get_entry);
H3_GAME_FUNCTION(824E32E0, list_widget_find_line);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824E8828, main_page_update);
H3_GAME_FUNCTION(824E89B8, main_page_go_back);
H3_GAME_FUNCTION(824E8C08, main_page_press_line);
H3_GAME_FUNCTION(824E8E40, main_page_handle_event);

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

    // Places in the game's memory
}

// How many lines the list of the files that are on their way has.
//   In:  r3 record: the list {.., +5008 how many}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824B81D8, transfer_list_get_count, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 5008);
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(824B83CC, do_nothing_83cc, {
    return ctx.r3.u32;
})

// Writes when the screenshot in the lit line was taken.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B5D48, screenshot_page_fill_date, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2128);
    Store16(frame.Address(0), 0);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScreenshotsList);
    if (list == 0)
        return 0;
    // Which line has the light
    const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
    const uint32_t line = Call(ctx, base, list_widget_find_line, list, dataLine);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    if (data == 0 || line == 0)
        return 0;
    // Function 5 of the line: which line of the data it shows. Function 12 of the data gives a text
    const uint32_t functions = Load32(data);
    const uint32_t dataLineAgain = CallMethod(ctx, base, line, 20);
    const uint32_t hasDate = CallIndirect(ctx, base, Load32(functions + 48), data, dataLineAgain, menu::kDate, frame.Address(0));
    if (!True(hasDate))
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes how large the screenshot in the lit line is.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B5E30, screenshot_page_fill_size, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2128);
    Store16(frame.Address(0), 0);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScreenshotsList);
    if (list == 0)
        return 0;
    // Which line has the light
    const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
    const uint32_t line = Call(ctx, base, list_widget_find_line, list, dataLine);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    if (data == 0 || line == 0)
        return 0;
    // Function 5 of the line: which line of the data it shows. Function 12 of the data gives a text
    const uint32_t functions = Load32(data);
    const uint32_t dataLineAgain = CallMethod(ctx, base, line, 20);
    const uint32_t hasSize = CallIndirect(ctx, base, Load32(functions + 48), data, dataLineAgain, menu::kSize, frame.Address(0));
    if (!True(hasSize))
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// How many lines the list of screenshots has.
//   In:  r3 list: the list {.., +272 the user's screenshots}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824B5F18, screenshot_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    const uint32_t screenshots = Load32(list + 272);
    if (screenshots == 0)
        return 0;
    return Load32(screenshots + 36008);
})

// The list of screenshots begins: looks for all that a user has.
//   In:  r3 list: the list {.., +268 the user, +272 the user's screenshots}
//        r4 name: its name
//   Out: r3 = 1 if there is something to look through
// (name unconfirmed)
H3_REPLACE_INT(824B5F38, screenshot_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t user = Load32(list + 268);
    Store32(list + 4, name);
    const uint32_t screenshots = Call(ctx, base, picture_list_open, user);
    // Without a controller or a disk there is nothing to look through
    Store32(list + 272, screenshots);
    if (screenshots == 0)
        return 0;
    return 1;
})

// The list of screenshots ends and lets go of them.
//   In:  r3 list: the list {.., +272 the user's screenshots}
// (name unconfirmed)
H3_REPLACE_INT(824B5F90, screenshot_list_end, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(list + 272) == 0)
        return list;
    const uint32_t result = Call(ctx, base, picture_list_close);
    Store32(list + 272, 0);
    return result;
})

// Gives the data of a screenshot.
//   In:  r3 list: the list {.., +272 the user's screenshots}
//        r4 line: which line
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824B5FD0, screenshot_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    const uint32_t screenshots = Load32(list + 272);
    if (screenshots == 0)
        return 0;
    if (int32_t(line) < 0)
        return 0;
    const uint32_t count = Load32(screenshots + 36008);
    if (int32_t(line) >= int32_t(count))
        return 0;
    // 720 bytes for each picture, and 8 before the first one
    return line * 720 + screenshots + 8;
})

// Tells which columns the list of screenshots has: six of them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824B6018, screenshot_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // The name, the description, which one it is, who took it, when, and how large it is
    Store32(countAt, 0);
    AddColumns(columns, countAt, {names::kName, names::kDescription, menu::kImageIndex, menu::kAuthor, menu::kDate, menu::kSize});
    return 4;
})

// Looks up a number of a screenshot: the number of its line, or whether it is damaged.
//   In:  r3 list: the list {.., +272 the user's screenshots}
//        r4 line: which line
//        r5 column: which column
//        r6 numberAt: where to put it
//        r7 and r8: only handed on
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B60C0, screenshot_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(numberAt, kNone);
    const uint32_t screenshots = Load32(list + 272);
    if (screenshots == 0)
        return 0;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(screenshots + 36008)))
        return 0;
    const uint32_t count = Load32(screenshots + 36008);
    // 720 bytes for each picture, and 8 before the first one
    const uint32_t screenshot = int32_t(line) < int32_t(count) ? line * 720 + screenshots + 8 : 0;
    if (column != menu::kCorruptFile)
    {
        if (column != menu::kImageIndex)
            return 0;
        // Which one it is, counted from 1
        Store32(numberAt, line + 1);
        return 1;
    }
    // Function 8 of a picture: is its file damaged?
    const uint32_t isDamaged = CallMethod(ctx, base, screenshot, 32, line, column, numberAt, fifth, sixth, count);
    Store32(numberAt, (uint32_t(uint8_t(isDamaged)) != 0 ? 1u : 0u));
    return 1;
})

// Looks up a text of a screenshot: name, description, place, date or size.
//   In:  r3 list: the list {.., +272 the user's screenshots}
//        r4 line: which line
//        r5 column: which column
//        r6 textAt: where to put it
//        r7 and r8: only handed on
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B61A8, screenshot_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t screenshots = Load32(list + 272);
    if (screenshots == 0)
        return 0;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(screenshots + 36008)))
        return 0;
    // 720 bytes for each picture, an object with functions: 3 gives its name, 5 its description {.., +676 who took it, .., +696
    // the date, +704 its size}
    if (int32_t(column) <= int32_t(menu::kAuthor))
    {
        if (column != menu::kAuthor)
        {
            // The description
            if (column != names::kTitle)
            {
                if (column != names::kDescription)
                    return 0;
                const uint32_t screenshotA = int32_t(line) < int32_t(Load32(screenshots + 36008)) ? line * 720 + screenshots + 8 : 0;
                const uint32_t description = CallMethod(ctx, base, screenshotA, 20, line, column, textAt, fifth, sixth, menu::kAuthor);
                Call(ctx, base, wchar_string_copy_1024, textAt, description);
                return 1;
            }
            const uint32_t screenshotB = int32_t(line) < int32_t(Load32(screenshots + 36008)) ? line * 720 + screenshots + 8 : 0;
            const uint32_t name = CallMethod(ctx, base, screenshotB, 12, line, column, textAt, fifth, sixth, menu::kAuthor);
            Call(ctx, base, wchar_string_copy_1024, textAt, name);
            return 1;
        }
        const uint32_t screenshotC = int32_t(line) < int32_t(Load32(screenshots + 36008)) ? line * 720 + screenshots + 8 : 0;
        // Who took it
        Call(ctx, base, text_widen_1024, textAt, screenshotC + 676);
        return 1;
    }
    // The date and the size
    if (column != menu::kDate)
    {
        if (column != menu::kSize)
            return 0;
        const uint32_t screenshotD = int32_t(line) < int32_t(Load32(screenshots + 36008)) ? line * 720 + screenshots + 8 : 0;
        return Call(ctx, base, size_get_text, h3::native::Whole{Load64(screenshotD + 704)}, textAt);
    }
    const uint32_t screenshotE = int32_t(line) < int32_t(Load32(screenshots + 36008)) ? line * 720 + screenshots + 8 : 0;
    return Call(ctx, base, time_get_date_text, h3::native::Whole{Load64(screenshotE + 696)}, textAt);
})

// Makes the five pieces of text that the page with screenshots fills in: name, description, who took it, date and size.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
// (name unconfirmed)
H3_REPLACE_INT(824B6380, screenshot_page_make_fill_ins, {
    constexpr uint32_t kScreenshotTitleWord = 0x82051AD0, kScreenshotDescriptionWord = 0x82051AF4, kScreenshotAuthorWord = 0x82051B24,
        kScreenshotDateWord = 0x82051B4C,
        kScreenshotSizeWord = 0x82051B70, kRecordPageFillTitle = 0x824B5A98, kRecordPageFillText = 0x824B5B80, kRecordPageFillSecondText = 0x824B5C60,
        kScreenshotPageFillDate = 0x824B5D48, kScreenshotPageFillSize = 0x824B5E30;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t screenshots = Call(ctx, base, picture_list_open, firstController);
    Store32(screen + 6924, screenshots);
    // Take memory for it; without memory it is left out
    AddFillIn(ctx, base, screen, kScreenshotTitleWord, kRecordPageFillTitle);
    // The description
    AddFillIn(ctx, base, screen, kScreenshotDescriptionWord, kRecordPageFillText);
    // Who took it
    AddFillIn(ctx, base, screen, kScreenshotAuthorWord, kRecordPageFillSecondText);
    // The date
    AddFillIn(ctx, base, screen, kScreenshotDateWord, kScreenshotPageFillDate);
    // The size
    return AddFillIn(ctx, base, screen, kScreenshotSizeWord, kScreenshotPageFillSize);
})

// Makes the list of the user's screenshots.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824B6558, screenshot_page_make_list, {
    constexpr uint32_t kScreenshotListFunctions = 0x82051C78, kScreenshotListBegin = 0x82051C7C;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 276u);
    if (list == 0)
        return 0;
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    Store32(list + 268, firstController);
    Store32(list, kScreenshotListFunctions);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list + 272, 0);
    const uint32_t isReady = CallIndirect(ctx, base, Load32(kScreenshotListBegin), list, menu::kScreenshotsList);
    // It is ready: enter it in the page
    return KeepList(ctx, base, screen, list, isReady);
})

// Closes the page with screenshots.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
// (name unconfirmed)
H3_REPLACE_INT(824B6640, screenshot_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isClosed = Call(ctx, base, screen_close_and_free, screen);
    if (Load32(screen + 6924) == 0)
        return isClosed;
    // Several pages can use the pictures; this one doesn't need them any more
    const uint32_t areGone = Call(ctx, base, picture_list_close);
    Store32(screen + 6924, 0);
    return areGone;
})

// Makes a text part for the page with screenshots; two parts show pictures.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824B6688, screenshot_page_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t partName = Load32(definition + 4);
    if (partName != 1013 && partName != menu::kScreenshotsPreview)
        return Call(ctx, base, text_widget_new);
    // Take memory for it; without memory it is left out
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 1112u);
    if (memory != 0)
        return Call(ctx, base, picture_widget_create_2, memory);
    return 0;
})

// A line of the list of screenshots was pressed: shows the picture on the whole screen.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B6708, screenshot_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    constexpr uint32_t kViewerRequestFunctions = 0x82050A8C;
    GuestFrame frame(ctx, base, 80);
    const auto NotForThisPage = [&] { return Call(ctx, base, main_page_press_line, screen, event, listName, listPart, data); };
    if (listName != menu::kScreenshotsList)
        return NotForThisPage();
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScreenshotsList);
    if (list == 0 || Call(ctx, base, list_widget_get_data, list) == 0)
        return NotForThisPage();
    // +36012 of the screenshots: 0 nothing goes on, 1 it looks for them, 2 it loads one
    const uint32_t screenshots = Load32(screen + 6924);
    if (screenshots == 0 || Load32(screenshots + 36012) > 2)
        return NotForThisPage();
    const bool isIdle = Load32(screenshots + 36012) == 0;
    const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
    if (Call(ctx, base, list_widget_find_line, list, dataLine) == 0)
        return NotForThisPage();
    // Which screenshot it is: 720 bytes for each, behind a head of 8 {.., +712 its small picture}
    const uint32_t index = CallMethod(ctx, base, listPart, 20), shots = Load32(screen + 6924);
    const uint32_t screenshot = int32_t(index) >= 0 && int32_t(index) < int32_t(Load32(shots + 36008)) ? shots + 8 + index * 720 : 0;
    // It is damaged, or nothing goes on and it still has no small picture: say so
    if (True(CallMethod(ctx, base, screenshot, 32)) || (Load32(screenshot + 712) == kNone && isIdle))
    {
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kContentItemCorrupt, 0u, 0u, Load32(event + 16), 0u, 1u);
        return 1;
    }
    // It wasn't loaded yet: only a sound
    if (Load32(screenshot + 712) == kNone)
    {
        Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
        return 1;
    }
    // It can be seen already: open the page that shows it alone. Without memory for that nothing happens
    const uint32_t request = Call(ctx, base, menu_memory_allocate, 64u);
    if (request != 0)
    {
        const uint32_t ownName = Load32(screen + 64), user = Load32(event + 16), window = Call(ctx, base, screen_get_window, screen);
        Call(ctx, base, screen_request_construct, request, menu::kScreenshotsViewer, user, window, ownName);
        Store32(request + 60, index);
        Store32(request, kViewerRequestFunctions);
        Store32(request + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, request);
    }
    return 1;
})

// A button was pressed on the page with screenshots: X opens what can be done with one, B goes back.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B6908, screenshot_page_handle_event, {
    constexpr uint32_t kOptionsRequestFunctions = 0x82051C64;
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScreenshotsList);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
    {
        const uint32_t button = Load32(event + menu_events::kButton);
        // 1 is B, 2 is X; all others are for the usual part
        if (button != menu_events::kB)
        {
            if (button != menu_events::kX)
                return Call(ctx, base, main_page_handle_event, screen, event);
            const uint32_t screenshots = Load32(screen + 6924);
            // Not while it is still looking for them
            if (screenshots == 0)
                return Call(ctx, base, main_page_handle_event, screen, event);
            if (Load32(screenshots + 36012) == 1)
                return Call(ctx, base, main_page_handle_event, screen, event);
            // Which screenshot it is
            const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
            const uint32_t line = Call(ctx, base, list_widget_find_line, list, dataLine);
            if (line == 0)
                return 1;
            const uint32_t index = CallMethod(ctx, base, line, 20);
            if (int32_t(index) >= int32_t(Load32(Load32(screen + 6924) + 36008)))
                return 1;
            // Open the menu for it
            const uint32_t request = Call(ctx, base, menu_memory_allocate, 64u);
            if (request == 0)
                return 1;
            const uint32_t above = Load32(screen + 64);
            const uint32_t user = Load32(event + menu_events::kController);
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            Call(ctx, base, screen_request_construct, request, menu::kStartMenuHqScreenshotsItemOptions, user, window, above);
            Store32(request + 60, index);
            Store32(request, kOptionsRequestFunctions);
            Store32(request + 48, Load32(screen + 200));
            Call(ctx, base, menu_message_post, request);
            return 1;
        }
        // B: go back
        Call(ctx, base, main_page_go_back, screen);
        return 1;
    }
    return Call(ctx, base, main_page_handle_event, screen, event);
})

// Keeps the page with screenshots up to date: the large picture, and the texts that say whether there are any.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
//        r4 time
// (name unconfirmed)
H3_REPLACE_INT(824B6A58, screenshot_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    constexpr uint32_t kScreenshots = 6924, kCount = 36008, kState = 36012, kIsSearching = 1;
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, main_page_update, screen, time);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScreenshotsList);
    const uint32_t largePicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kScreenshotsPreview);
    const uint32_t line = Call(ctx, base, list_widget_find_line, list, Call(ctx, base, menu_list_get_data_line, list));
    const uint32_t infoGroup = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kScreenshotsMetadata);
    const uint32_t helpGroup = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kScreenshotsHelp);
    // Does it still look for them? Has it found some?
    const uint32_t screenshots = Load32(screen + kScreenshots);
    const bool isSearching = screenshots != 0 && Load32(screenshots + kState) == kIsSearching;
    const bool hasSome = screenshots != 0 && int32_t(Load32(screenshots + kCount)) > 0;
    uint32_t last = Call(ctx, base, screenshot_page_update_lines, screen);
    const auto Show = [&](uint32_t part, bool isShown) {
        if (part != 0)
            last = Call(ctx, base, widget_set_visible, part, isShown ? 1u : 0u);
    };
    // The large picture shows the lit one
    if (largePicture != 0)
        last = Call(ctx, base, screenshot_page_show_large, screen, list, largePicture);
    if (isSearching)
    {
        Show(infoGroup, false);
        Show(helpGroup, !hasSome);
    }
    else if (const uint32_t now = Load32(screen + kScreenshots); line != 0 && now != 0)
    {
        // The line at the bottom says what the buttons do; there is more to do with a screenshot than with an empty line
        const uint32_t count = Load32(now + kCount);
        const bool isScreenshot = int32_t(CallMethod(ctx, base, line, 20)) < int32_t(count);
        last = Call(ctx, base, screen_change_shown_part, screen, 1u, isScreenshot ? menu::kButtonKeyASelectBDoneXOptions : menu::kButtonKeyDefault);
    }
    // Facts about the picture, or the text that there are none
    Show(infoGroup, !isSearching && hasSome);
    Show(helpGroup, !isSearching && !hasSome);
    return last;
})

// Goes on with loading the small pictures of the screenshots, and marks the damaged ones.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
// (name unconfirmed)
H3_REPLACE_INT(824B6C60, screenshot_page_update_lines, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kScreenshots = 6924, kGetDataLine = 20, kGetNumber = 44;  // the last two: functions of a line, of the list's data
    GuestFrame frame(ctx, base, 64);
    if (Load32(screen + kScreenshots) == 0)
        return screen;
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScreenshotsList), data = list != 0
        ? Call(ctx, base, list_widget_get_data, list) : 0;
    // Go on with looking for them, and with loading one
    Call(ctx, base, picture_list_update, Load32(screen + kScreenshots));
    const uint32_t answer = Call(ctx, base, screenshot_page_update_small_pictures, screen);
    if (list == 0 || data == 0)
        return answer;
    // Each line that can be seen: a sign for a damaged file
    const uint32_t isDamaged = frame.Address(0);
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0; line = Call(ctx, base, widget_get_next_line,
        line, 1u))
        if (True(CallMethod(ctx, base, data, kGetNumber, CallMethod(ctx, base, line, kGetDataLine), menu::kCorruptFile, isDamaged)))
            ShowPart(ctx, base, line, widgets::kPicture, menu::kCorruptFile, Load32(isDamaged) != 0 ? 1u : 0u);
    return 0;
})

// Gives each line that can be seen its small picture. One that another line already shows is passed on, the next one is loaded from the
// disk. It begins at the end from which new lines come into view.
//   In:  r3 page: the page {.., +6920 the first line that can be seen, +6924 the user's screenshots {.., +8 for each 720 bytes {.., +21 it is
//        damaged, .., +712 the line that shows it}, .., +36008 how many, .., +36056 the loaded one, +36060 one is loaded}}
// (name unconfirmed)
H3_REPLACE_INT(824B6D80, screenshot_page_update_small_pictures, {
    constexpr uint32_t kPictureBytes = 720;
    const uint32_t page = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const auto Pictures = [page] { return Load32(page + 6924); };
    const auto PictureCount = [&] { return int32_t(Load32(Pictures() + 36008)); };
    // The place of a picture, or 0 if there is none with this number
    const auto Picture = [&](uint32_t number) {
        return int32_t(number) >= 0 && int32_t(number) < PictureCount() ? Pictures() + 8 + number * kPictureBytes : 0;
    };
    // No other page lies above the list
    const uint32_t pageAbove = Call(ctx, base, widget_find_child_by_type, page, widgets::kScreen);
    if (pageAbove != 0 || Pictures() == 0)
        return pageAbove;
    const uint32_t list = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kScreenshotsList);
    if (list == 0)
        return 0;
    // Down: begin with the first line, up: with the last one
    const uint32_t firstLine = Load32(list + 304);
    const bool goesDown = int32_t(Load32(page + 6920)) <= int32_t(firstLine);
    Store32(page + 6920, firstLine);
    uint32_t line = 0;
    if (goesDown)
        line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine);
    else
        for (uint32_t part = Call(ctx, base, triple_value_get, list + 28); part != 0; part = Call(ctx, base, triple_value_get, part + 40))
            if (Load32(part + 8) == widgets::kLine)
                line = part;

    for (; line != 0; line = Call(ctx, base, goesDown ? widget_get_next_line : widget_find_before_and_ask, line, 0u))
    {
        const uint32_t number = CallMethod(ctx, base, line, 20);
        const uint32_t picture = Picture(number);
        // Which line shows this picture until now?
        const uint32_t shownBy = picture != 0 ? Load32(picture + 712) : kNone;
        uint32_t otherLine = 0;
        if (shownBy != kNone)
            if (const uint32_t place = Call(ctx, base, menu_list_get_entry, list, shownBy); place != kNone)
                otherLine = Call(ctx, base, list_widget_find_line, list, place);
        if (line == otherLine)
            continue;
        // (Method 32 of a picture: is it damaged?)
        if (picture == 0 || True(CallMethod(ctx, base, picture, 32)))
            Call(ctx, base, screenshot_line_clear, page, line);
        else if (otherLine != 0)
            Call(ctx, base, screenshot_line_take_over, page, otherLine, line);
        else if ((Load8(Pictures() + 36060) != 0 ? Load32(Pictures() + 36056) : kNone) == number)
        {
            // It is loaded. If it can't be shown, it counts as damaged from now on
            if (!True(Call(ctx, base, screenshot_line_show_loaded, page, line)))
                Store8(picture + 21, 1);
        }
        else
        {
            Call(ctx, base, screenshot_line_clear, page, line);
            Call(ctx, base, picture_list_begin_loading, Pictures(), number);
        }
    }
    // Pictures whose line isn't seen any more are shown by nobody
    for (uint32_t i = 0; int32_t(i) < PictureCount(); ++i)
    {
        const uint32_t picture = Picture(i);
        if (Call(ctx, base, list_widget_find_line, list, i) == 0 && picture != 0)
            Store32(picture + 712, kNone);
    }
    return ctx.r3.u32;
})

// Shows the picture that was just loaded in a line of the list of screenshots.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
//        r4 line: the line's part
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824B7040, screenshot_line_show_loaded, {
    const uint32_t screen = ctx.r3.u32, line = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t picture = Call(ctx, base, widget_find_child, line, widgets::kPicture, names::kImage);
    if (picture == 0 || Load32(screen + 6924) == 0)
        return 0;
    const uint32_t videoMode = Call(ctx, base, video_mode_get);
    // Two ways to show it, by what the video mode says at +12
    const uint32_t isShown = Call(ctx, base, picture_list_show_loaded, Load32(screen + 6924), picture, 0u,
        ((Load32(videoMode + 12) != 0 ? 1u : 0u) == 0 ? 1u : 0u) + 1);
    if (!True(isShown))
        return 0;
    const uint32_t index = CallMethod(ctx, base, line, 20);
    const uint32_t screenshots = Load32(screen + 6924);
    const uint32_t screenshot = int32_t(index) >= 0
        && int32_t(index) < int32_t(Load32(screenshots + 36008)) ? index * 720 + screenshots + 8 : 0;
    // Function 32 of the line: its number on the screen. The picture notes who shows it
    const uint32_t lineNumber = CallMethod(ctx, base, line, 128);
    Store32(screenshot + 712, lineNumber);
    return 1;
})

// A line of the list of screenshots takes the picture from another line, because the list has moved.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
//        r4 from: the other line's part
//        r5 to: the line's part
// (name unconfirmed)
H3_REPLACE_INT(824B7140, screenshot_line_take_over, {
    const uint32_t screen = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    // Without a picture on both sides there is nothing to take over
    const uint32_t oldPicture = Call(ctx, base, widget_find_child, from, widgets::kPicture, names::kImage);
    const uint32_t newPicture = Call(ctx, base, widget_find_child, to, widgets::kPicture, names::kImage);
    if (oldPicture == 0)
        return newPicture;
    if (newPicture == 0)
        return 0;
    if (Load32(screen + 6924) == 0)
        return newPicture;
    // Without loading it again
    Call(ctx, base, picture_widget_show_same, newPicture, oldPicture);
    // The user's screenshots: 720 bytes each, +36008 how many. +720 of each says which line shows it: function 32 of a line gives its number.
    // What this line has shown isn't seen any more
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Load32(screen + 6924) + 36008)); ++i)
    {
        const uint32_t shownAt = Load32(screen + 6924) + i * 720 + 720, shownBy = Load32(shownAt);
        if (shownBy == CallMethod(ctx, base, to, 128))
            Store32(shownAt, kNone);
    }
    // Remember where the picture is now
    const uint32_t index = CallMethod(ctx, base, to, 20), screenshots = Load32(screen + 6924);
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(screenshots + 36008)))
        return index;
    const uint32_t newNumber = CallMethod(ctx, base, to, 128);
    Store32(screenshots + index * 720 + 720, newNumber);
    return newNumber;
})

// A line of the list of screenshots shows no picture any more.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
//        r4 line: the line's part
// (name unconfirmed)
H3_REPLACE_INT(824B7280, screenshot_line_clear, {
    const uint32_t screen = ctx.r3.u32, line = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t picture = Call(ctx, base, widget_find_child, line, widgets::kPicture, names::kImage);
    if (picture == 0 || Load32(screen + 6924) == 0)
        return picture;
    Call(ctx, base, picture_widget_drop, picture);
    // The user's screenshots: 720 bytes each, +36008 how many. +720 of each says which line shows it. The one that was in this line is shown by
    // nobody now
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Load32(screen + 6924) + 36008)); ++i)
    {
        const uint32_t shownAt = Load32(screen + 6924) + i * 720 + 720, shownBy = Load32(shownAt);
        if (shownBy == CallMethod(ctx, base, line, 128))
            Store32(shownAt, kNone);
    }
    return ctx.r3.u32;
})

// Shows the picture of the lit line in the large picture of the page.
//   In:  r3 screen: the page {.., +6924 the user's screenshots}
//        r4 list: the list on the screen
//        r5 the large picture
// (name unconfirmed)
H3_REPLACE_INT(824B7348, screenshot_page_show_large, {
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32, largePicture = ctx.r5.u32;
    // the last four: in the user's screenshots
    constexpr uint32_t kScreenshots = 6924, kEntries = 8, kEntrySize = 720, kShownBy = 712, kCount = 36008;
    constexpr uint32_t kShow = 32, kGetNumber = 128;  // functions of a part, of a line
    GuestFrame frame(ctx, base, 64);
    // The small picture of the lit line
    const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list), line = dataLine != kNone ? Call(ctx, base, list_widget_find_line, list,
        dataLine) : 0;
    const uint32_t smallPicture = line != 0 ? Call(ctx, base, widget_find_child, line, widgets::kPicture, names::kImage) : 0;
    // Only if the small one is loaded, and for this line. Otherwise the large one is empty
    const uint32_t screenshots = Load32(screen + kScreenshots);
    bool isShown = false;
    if (smallPicture != 0 && screenshots != 0 && int32_t(dataLine) >= 0 && int32_t(dataLine) < int32_t(Load32(screenshots + kCount)))
        isShown = Load32(screenshots + kEntries + dataLine * kEntrySize + kShownBy) == CallMethod(ctx, base, line, kGetNumber);
    if (isShown)
        Call(ctx, base, picture_widget_show_same, largePicture, smallPicture);
    else
        Call(ctx, base, picture_widget_drop, largePicture);
    return CallMethod(ctx, base, largePicture, kShow, isShown ? 1u : 0u);
})

// The page with what can be done with a screenshot begins.
//   In:  r3 screen: the page {.., +7092 the user's screenshots}
// (name unconfirmed)
H3_REPLACE_INT(824B7458, screenshot_menu_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t result = Call(ctx, base, picture_list_open, firstController);
    Store32(screen + 7092, result);
    return result;
})

// The page with what can be done with a screenshot ends.
//   In:  r3 screen: the page {.., +7092 the user's screenshots}
// (name unconfirmed)
H3_REPLACE_INT(824B7498, screenshot_menu_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, screen_close_and_free, screen);
    if (Load32(screen + 7092) == 0)
        return result;
    return Call(ctx, base, picture_list_close);
})

// Makes a text part for the page with one screenshot; one part shows the picture.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824B74D8, screenshot_menu_page_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == menu::kScreenshotsPreview)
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

// A line of the page with one screenshot was pressed: change its name, put it on the internet or delete it.
//   In:  r3 screen: the page {.., +6792 controller, .., +7088 what goes on}
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B7DD0, screenshot_menu_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t isUsed = 0;
    if (listName == menu::kScreenshotsOption)
    {
        const uint32_t functions = Load32(data);
        const uint32_t dataLine = CallMethod(ctx, base, listPart, 20);
        const uint32_t hasName = CallIndirect(ctx, base, Load32(functions + 52), data, dataLine, names::kName, frame.Address(0));
        // Function 13 of the data gives the name of a text; each line has its own
        if (True(hasName))
        {
            const uint32_t line = Load32(frame.Address(0));
            switch (line)
            {
            case menu::kCancel:
                // "Cancel": function 48 closes the page
                CallMethod(ctx, base, screen, 192, 0u, 1u);
                break;
            case menu::kDelete:
            {
                // Delete it
                const uint32_t controller = Load32(event + 16);
                Store32(screen + 7088, 1);
                Store32(screen + 6792, controller);
                isUsed = 1;
                break;
            }
            case menu::kEditTitle:
            {
                const uint32_t controllerB = Load32(event + 16);
                // Another name
                Store32(screen + 7088, 4);
                Store32(screen + 6792, controllerB);
                isUsed = 1;
                break;
            }
            case menu::kEditDescription:
            {
                // The page goes on step by step (+7088): 1 ask whether to delete, 2 delete, 4 another name, 7 another description
                const uint32_t controllerC = Load32(event + 16);
                Store32(screen + 7088, 7);
                Store32(screen + 6792, controllerC);
                isUsed = 1;
                break;
            }
            }
        }
    }
    return True(isUsed) ? isUsed : 0;
})

// A button was pressed on the page with one screenshot: B goes back, but not while something goes on.
//   In:  r3 screen: the page {.., +7088 what goes on}
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B7EE8, screenshot_menu_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(screen + 7088) != 0)
        return 0;
    // 13: a button was pressed, 1: the B button
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kB)
    {
        CallMethod(ctx, base, screen, 192, 1u, 1u);
        return 1;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// The answer to the question whether to delete the screenshot.
//   In:  r3 screen: the page {.., +7088 what goes on}
//        r4 answerHandle: the answer: {.., +24 0 = yes, 1 = no, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B7F80, screenshot_menu_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answerHandle = ctx.r4.u32;
    if (Load32(answerHandle + 28) == questions::kConfirmSavedGameDelete)
    {
        const uint32_t answerNumber = Load32(answerHandle + 24);
        // "No": nothing goes on any more
        if (answerNumber >= 1)
        {
            if (answerNumber != 1)
                return 1;
            Store32(screen + 7088, 0);
            return 1;
        }
        // "Yes": the page deletes it in its next turn
        Store32(screen + 7088, 2);
        return 1;
    }
    return Call(ctx, base, screen_handle_event, screen, answerHandle);
})

// Copies the name of the screenshot into the page.
//   In:  r3 screen: the page {.., +6800 the name, 16 letters, .., +7092 the user's screenshots, +7096 which one}
//        r4 to r8: only handed on
// (name unconfirmed)
H3_REPLACE_INT(824B7FD8, screenshot_menu_page_copy_name, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    GuestFrame frame(ctx, base, 16);
    // Is there such a picture? 720 bytes for each, behind a head of 8
    const uint32_t index = Load32(screen + 7096), screenshots = Load32(screen + 7092), count = int32_t(index) >= 0 ? Load32(screenshots + 36008) : 0;
    const uint32_t screenshot = screenshots + 8 + index * 720;
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(count) || screenshot == 0)
    {
        Store16(screen + 6800, 0);
        return screen;
    }
    // Function 3 gives the name
    const uint32_t name = CallIndirect(ctx, base, Load32(Load32(screenshot) + 12), screenshot, second, third, fourth, fifth, sixth, count);
    CopyText(screen + 6800, name, 16);
    return name;
})

// Copies the description of the screenshot into the page.
//   In:  r3 screen: the page {.., +6832 the description, 128 letters, .., +7092 the user's screenshots, +7096 which one}
//        r4 to r8: only handed on
// (name unconfirmed)
H3_REPLACE_INT(824B80D8, screenshot_menu_page_copy_description, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    GuestFrame frame(ctx, base, 16);
    // Is there such a picture? 720 bytes for each, behind a head of 8
    const uint32_t index = Load32(screen + 7096), screenshots = Load32(screen + 7092), count = int32_t(index) >= 0 ? Load32(screenshots + 36008) : 0;
    const uint32_t screenshot = screenshots + 8 + index * 720;
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(count) || screenshot == 0)
    {
        Store16(screen + 6832, 0);
        return screen;
    }
    // Function 5 gives the description
    const uint32_t description = CallIndirect(ctx, base, Load32(Load32(screenshot) + 20), screenshot, second, third, fourth, fifth, sixth, count);
    CopyText(screen + 6832, description, 128);
    return description;
})

// Fills the list of the files that are being sent to the internet or fetched from it.
//   In:  r3 list: the list {.., +272 296 bytes for each line, .., +5008 how many}
// (name unconfirmed)
H3_REPLACE_INT(824B81E0, transfer_list_fill, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(list + 5008, 0);
    // None is on its way
    if (int32_t(Load32(kFileTransferCount)) <= 0)
        return list;
    // One after the other; a place that isn't used gives no line
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(kFileTransferCount)); ++index)
    {
        const uint32_t slot = Call(ctx, base, file_share_get_slot, kFileTransferList, index, Load32(list + 5008) * 296 + list + 272);
        if (True(slot))
            Store32(list + 5008, Load32(list + 5008) + 1);
    }
    return ctx.r3.u32;
})

// Tells which columns the list of the files that are on their way has: nine of them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824B8258, transfer_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // Each column goes behind the last one, and the count is written after each: the name, the description
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kName, names::kDescription });
    // How far it has come, and what happens with it
    AddColumns(columns, countAt, { menu::kProgress, menu::kStatus, menu::kType });
    // Who has made it, and when; how long it is, and how large
    AddColumns(columns, countAt, { menu::kAuthor, menu::kDate });
    // (the length of a film, and the size of the file)
    AddColumns(columns, countAt, { menu::kLength, menu::kSize });
    return menu::kDate;
})

// Looks up a number of a file that is on its way.
//   In:  r3 list: the list {.., +272 296 bytes for each line, .., +5008 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B8360, transfer_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 5008)))
        return 0;
    // 296 bytes for each line {.., +24 the file's head, .., +272 its place in the order, +276 what happens with it, .., +292 how
    // far it has come}
    const uint32_t lineOffset = line * 296;
    const uint32_t lineEntry = lineOffset + list;
    if (column == menu::kSortOrder)
    {
        Store32(numberAt, Load32(lineEntry + 544));
        return 1;
    }
    return Call(ctx, base, stored_file_get_number_for_text, lineEntry + 296, column, numberAt);
})

// Gives the time when a file was made.
//   In:  r3 list: the list {.., +272 296 bytes for each line, .., +5008 how many}
//        r4 line: which line
//        r5 column: which column; only 0x10209
//        r6 timeAt: where to put it, 8 bytes
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B83D0, transfer_list_get_time, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, timeAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Is there such a line?
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 5008)))
        return 0;
    const uint32_t lineOffset = line * 296;
    const uint32_t lineEntry = lineOffset + list;
    if (column != menu::kDate)
        return 0;
    // +504 of the line: when the file was made
    Store64(timeAt, Load64(lineEntry + 504));
    return 1;
})

// Gives how much of a file has been sent or fetched already, 0 to 1.
//   In:  r3 list: the list {.., +272 296 bytes for each line, .., +5008 how many}
//        r4 line: which line
//        r5 column: which column; only 0x1002D
//        r6 shareAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B8420, transfer_list_get_share, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, shareAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Is there such a line?
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 5008)))
        return 0;
    const uint32_t lineOffset = line * 296;
    const uint32_t lineEntry = lineOffset + list;
    if (column != menu::kProgress)
        return 0;
    // +564 of the line: how far it has come
    StoreFloat(shareAt, Real(lineEntry + 564));
    return 1;
})

// Gives the name of the text that says what happens with a file: it waits, it is sent, it is fetched ..
//   In:  r3 list: the list {.., +272 296 bytes for each line, .., +5008 how many}
//        r4 line: which line
//        r5 column: which column; only 0x1002B
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B8470, transfer_list_get_state_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    const uint32_t lineOffset = line * 296;
    const uint32_t lineEntry = lineOffset + list;
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 5008)) || column != menu::kStatus)
        return 0;
    Store32(textAt, kNone);
    const uint32_t state = Load32(lineEntry + 548);
    const uint32_t stateFrom = state - 1;
    // 1 to 4 for a file that is sent (it waits, is prepared, is sent), 5 to 8 for one that is fetched
    if (stateFrom <= 7)
    {
        uint32_t textName = 0;
        // Each state has its text
        if (stateFrom == 0)
        {
            textName = menu::kUploadPending;
        }
        else if (stateFrom == 1)
        {
            textName = menu::kPreparingBeforeUpload;
        }
        else if (stateFrom == 2 || stateFrom == 3)
        {
            textName = menu::kUploading;
        }
        else if (stateFrom == 4)
        {
            textName = menu::kDownloadPending;
        }
        else if (stateFrom != 5)
            textName = menu::kPreparingAfterDownload;
        else
            textName = menu::kDownloading;
        Store32(textAt, textName);
    }
    // 1 if there is a text
    return (Load32(textAt) != kNone ? 1u : 0u);
})

// Looks up a text of a file that is on its way; how far it has come is written as a text as well.
//   In:  r3 list: the list {.., +272 296 bytes for each line, .., +5008 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B8560, transfer_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 5008)))
        return 0;
    const uint32_t lineOffset = line * 296;
    const uint32_t lineEntry = lineOffset + list;
    // How far it has come, in percent; nothing for 0
    if (column == menu::kProgress)
    {
        const double share = Real(lineEntry + 564);
        if (share > Real(kZero))
        {
            // If that gives no text, the file's head is asked
            ctx.f1.f64 = share;
            const uint32_t percentText = Call(ctx, base, part_get_percent_text, 0u, textAt);
            if (True(percentText))
                return percentText;
            return Call(ctx, base, stored_file_head_get_text, lineEntry + 296, column, textAt);
        }
    }
    return Call(ctx, base, stored_file_head_get_text, lineEntry + 296, column, textAt);
})
