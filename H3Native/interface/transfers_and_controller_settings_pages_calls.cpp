// Functions for the page with the files that are being fetched, for the pages where a player sets up the controller, and for the
// player's looks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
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

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(82354D48, multiplayer_universal_get_customized_character);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(823B7850, transfers_put_first);
H3_GAME_FUNCTION(823B7938, transfers_delete_file);
H3_GAME_FUNCTION(823B7A18, file_transfer_may_run);
H3_GAME_FUNCTION(823BB638, file_share_get_slot);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(8247C8A0, user_settings_set_look_inversion);
H3_GAME_FUNCTION(8247C928, user_settings_set_crouch_lock);
H3_GAME_FUNCTION(8247C9B0, user_settings_set_look_centering);
H3_GAME_FUNCTION(8247CA38, user_settings_set_button_layout);
H3_GAME_FUNCTION(8247CAA0, user_settings_set_stick_layout);
H3_GAME_FUNCTION(8247CB08, user_settings_set_look_sensitivity);
H3_GAME_FUNCTION(8247D270, user_settings_set_looks_flag);
H3_GAME_FUNCTION(8247E070, user_settings_has_earned_armor);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(82492858, picture_widget_show_line);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82498B10, pause_get_first_line_text);
H3_GAME_FUNCTION(824B99E8, screen_write_choice_text);
H3_GAME_FUNCTION(824BA2B0, looks_page_take_letters);
H3_GAME_FUNCTION(824BBC70, user_get_armor_piece);
H3_GAME_FUNCTION(824BBDA8, armor_page_get_piece_text);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2DE8, list_widget_choose_by_number);
H3_GAME_FUNCTION(824E8828, main_page_update);
H3_GAME_FUNCTION(824E89B8, main_page_go_back);
H3_GAME_FUNCTION(824E8C08, main_page_press_line);
H3_GAME_FUNCTION(824E8E40, main_page_handle_event);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kFillInFunctions = 0x8204E7D8;  // the functions of something that fills in a piece of text
    constexpr uint32_t kButtonSettings = 0x83140204;  // how each user has set the buttons
    constexpr uint32_t kStickSettings = 0x83140208;  // how each user has set the sticks
    constexpr uint32_t kLookSpeeds = 0x8314020C;  // how fast the view turns for each user
    constexpr uint32_t kServiceTags = 0x831402E0;  // the four letters that each player wears
}

// Gives the number at +620 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824B8D60, record_get_620_b8d60, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 620);
})

// Keeps the page with the files that are being fetched up to date: the help texts, and the signs of each line.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824B8600, transfer_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 384);
    // First what every page of this menu does
    Call(ctx, base, main_page_update, screen, time);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
    const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    // Shows or hides a group or a text of the page
    const auto Show = [&](uint32_t widgetKind, uint32_t name, bool isShown) {
        if (const uint32_t widget = Call(ctx, base, widget_find_child, screen, widgetKind, name); widget != 0)
            Call(ctx, base, widget_set_visible, widget, isShown ? 1u : 0u);
    };
    const auto HasFiles = [&] { return int32_t(Load32(kFileTransferCount)) > 0; };
    const auto MayRun = [&] { return True(Call(ctx, base, file_transfer_may_run, vars::kFileTransfers)); };
    // No files at all; files, but nothing goes on just now; or it goes on. (The game calls the last part "failed", but shows it as long as
    // nothing has gone wrong)
    for (const uint32_t widgetKind : { widgets::kGroup, widgets::kText })
        Show(widgetKind, menu::kEmpty, Load32(kFileTransferCount) == 0);
    for (const uint32_t widgetKind : { widgets::kGroup, widgets::kText })
        Show(widgetKind, names::kPause, HasFiles() && !MayRun());
    for (const uint32_t widgetKind : { widgets::kGroup, widgets::kText })
        Show(widgetKind, menu::kFailed, HasFiles() && MayRun() && Load8(kFileTransferHasFailed) == 0);
    if (list == 0 || data == 0)
        return ctx.r3.u32;

    // The lines that can be seen: the picture of each file, and a sign for how far it is
    constexpr uint32_t kGetLine = 20, kWaits = 1, kLastMoving = 4, kIsDone = 5;
    const uint32_t file = frame.Address(0), fileInfo = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kFileInfoBlock);
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0; line = Call(ctx, base, widget_get_next_line,
        line, 1u))
    {
        const uint32_t picture = Call(ctx, base, widget_find_child, line, widgets::kPicture, names::kMap);
        // What is known of the file in this line {.., +276 how far it is: 1 waits, 2 to 4 on its way, 5 done}
        const uint32_t isThere = Call(ctx, base, file_share_get_slot, kFileTransferList, CallMethod(ctx, base, line, kGetLine), file);
        const auto Sign = [&] { return Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kTransfers); };
        if (const uint32_t sign = Sign(); sign != 0)
            Call(ctx, base, widget_set_visible, sign, isThere);
        const uint32_t state = Load32(file + 276);
        if (const uint32_t sign = Sign(); sign != 0)
            Store32(sign + 204, True(isThere) && state >= kWaits && state <= kLastMoving ? 1 : 0);
        if (const uint32_t sign = Sign(); sign != 0)
            Call(ctx, base, widget_set_alternative_look, sign, True(isThere) && state != kWaits && state != kIsDone ? 1u : 0u);
        if (picture != 0)
            Call(ctx, base, picture_widget_show_line, picture, data, CallMethod(ctx, base, line, kGetLine), 1u);
    }
    // The large picture shows the lit file
    if (fileInfo != 0)
        if (const uint32_t largePicture = Call(ctx, base, widget_find_child, fileInfo, widgets::kPicture, names::kMap); largePicture != 0)
            Call(ctx, base, picture_widget_show_line, largePicture, data, Call(ctx, base, menu_list_get_data_line, list), 1u);
    return ctx.r3.u32;
})

// Makes the list of the files that are being fetched.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824B8B48, transfer_page_make_list, {
    constexpr uint32_t kTransferListFunctions = 0x82051EE8, kListOpen = 0x82051EEC;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 5016u);
    if (list == 0)
        return 0;
    // Which functions belong to it: the C++ way to make an object
    Store32(list, kTransferListFunctions);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list + 5008, 0);
    // Give the list its name; the page keeps it with its other lists (+404)
    const uint32_t isOpen = CallIndirect(ctx, base, Load32(kListOpen), list, menu::kTransfers);
    if (True(isOpen))
    {
        Store32(((Load32(screen + 532) + 101) << 2) + screen, list);
        Store32(screen + 532, Load32(screen + 532) + 1);
        return isOpen;
    }
    // It couldn't be opened: destroy it
    CallMethod(ctx, base, list, 0, 0u);
    return Call(ctx, base, menu_memory_free, list);
})

// A line of the list of the files that are being fetched was pressed: opens what can be done with it.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B8C18, transfer_page_press_line, {
    constexpr uint32_t kTransferMessageFunctions = 0x820515E4;
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32;
    GuestFrame frame(ctx, base, 352);
    if (listName != menu::kSidebar)
        return 0;
    const uint32_t index = CallMethod(ctx, base, listPart, 20);
    // Is there still a file in this line?
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(kFileTransferCount)))
        return 1;
    const uint32_t slot = Call(ctx, base, file_share_get_slot, kFileTransferList, index, frame.Address(0));
    if (!True(slot))
        return 1;
    // Take memory for it; without memory it is left out
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 384u);
    // The message that opens the page: all that is known of the file, and whether it is the first one
    if (memory == 0)
        return 1;
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 29u);
    // Now the other threads may use it again
    Call(ctx, base, lock_release, 29u);
    const uint32_t above = Load32(screen + 64);
    const uint32_t controller = Load32(event + 16);
    const uint32_t window = Call(ctx, base, screen_get_window, screen);
    Call(ctx, base, screen_request_construct, memory, menu::kStartMenuHqTransfersItemSelected, controller, window, above);
    Store32(memory, kTransferMessageFunctions);
    // Pack everything into the message: +80 what is known, +376 is it the first one, +60 its name
    Call(ctx, base, memory_copy, memory + 80, frame.Address(0), 296u);
    Store8(memory + 376, (index == 0 ? 1u : 0u));
    Call(ctx, base, csstrncpy, memory + 60, index * 320 + kFileTransferList, 17u);
    Store32(memory + 48, Load32(screen + 200));
    // (Hands the message over to the menu, which opens the page)
    Call(ctx, base, menu_message_post, memory);
    return 1;
})

// Makes the list of what can be done with a file that is being fetched: stop it, or fetch it first.
//   In:  r3 list: the list {.., +584 it is the first one already, +588 the lines, .., +620 how many}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824B8D68, transfer_action_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    // An empty list with this name
    Store32(list + 4, name);
    Store32(list + 620, 0);
    // The first line is always "cancel"; the second one, "fetch it first", only if it isn't the first one already
    Store32(list + 588, menu::kCancelTransfer);
    const uint32_t lineCount = Load32(list + 620);
    const uint32_t isFirst = Load8(list + 584);
    Store32(list + 620, lineCount + 1);
    if (isFirst != 0)
        return 1;
    Store32(((lineCount + 148) << 2) + list, menu::kTransferNow);
    Store32(list + 620, Load32(list + 620) + 1);
    return 1;
})

// Gives the name of the text for a line.
//   In:  r3 list: the list {.., +588 the lines, .., +620 how many}
//        r4 line: which line
//        r5 column: which column; only kName
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B8DC8, transfer_action_list_get_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    // Is there such a line, and is its name wanted?
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 620)))
        return 0;
    if (column != names::kName)
        return 0;
    // (147 * 4 is +588, where the lines are)
    Store32(nameAt, Load32(((line + 147) << 2) + list));
    return 1;
})

// Makes the list of what can be done with a file that is being fetched.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many, .., +6792 the file, .., +7112 it is the first one}
// (name unconfirmed)
H3_REPLACE_INT(824B8E08, transfer_action_page_make_list, {
    constexpr uint32_t kActionListFunctions = 0x82052020;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 624u);
    if (list == 0)
        return 0;
    const uint32_t isFirst = Load8(screen + 7112);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    // Which functions belong to it: the C++ way to make an object
    Store32(list, kActionListFunctions);
    // It needs to know the file: what is known of it, whether it is the first one, and its name
    Call(ctx, base, memory_copy, list + 288, screen + 6816, 296u);
    Store8(list + 584, isFirst);
    Store32(list + 620, 0);
    Call(ctx, base, csstrncpy, list + 268, screen + 6792, 17u);
    // Give the list its name; the page keeps it with its other lists (+404)
    const uint32_t isOpen = CallMethod(ctx, base, list, 4, menu::kItem);
    if (True(isOpen))
    {
        Store32(((Load32(screen + 532) + 101) << 2) + screen, list);
        Store32(screen + 532, Load32(screen + 532) + 1);
        return isOpen;
    }
    // It couldn't be opened: destroy it
    CallMethod(ctx, base, list, 0, 0u);
    return Call(ctx, base, menu_memory_free, list);
})

// Keeps the page for a file that is being fetched up to date: writes its name.
//   In:  r3 screen: the page {.., +6848 the name}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824B8EF0, transfer_action_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    // The title of the page shows the file's name
    const uint32_t titleText = Call(ctx, base, widget_find_child, screen, widgets::kText, names::kTitle);
    if (titleText == 0)
        return 0;
    return CallMethod(ctx, base, titleText, 140, screen + 6848);
})

// A line of the page for a file that is being fetched was pressed: stops it, or fetches it before all others.
//   In:  r3 screen: the page {.., +6792 the file}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B8F48, transfer_action_page_press_line, {
    const uint32_t screen = ctx.r3.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    if (listName != menu::kItem)
        return 0;
    // Which of the two lines was it? Ask the list for the name of its text
    const uint32_t functions = Load32(data);
    const uint32_t lineNumber = CallMethod(ctx, base, listPart, 20);
    const uint32_t hasName = CallIndirect(ctx, base, Load32(functions + 52), data, lineNumber, names::kName, frame.Address(0));
    if (!True(hasName))
        return 1;
    const uint32_t line = Load32(frame.Address(0));
    if (line != menu::kCancelTransfer)
    {
        if (line != menu::kTransferNow)
            return 1;
        // Fetch it first
        Call(ctx, base, transfers_put_first, vars::kFileTransfers, screen + 6792);
        // Close the page
        CallMethod(ctx, base, screen, 192, 0u, 1u);
        return 1;
    }
    // Stop it
    Call(ctx, base, transfers_delete_file, vars::kFileTransfers, screen + 6792);
    CallMethod(ctx, base, screen, 192, 0u, 1u);
    return 1;
})

// Opens the page with a player's settings.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B9028, settings_page_open, {
    const uint32_t screen = ctx.r3.u32;
    return Call(ctx, base, screen_open, screen);
})

// Keeps the page with a player's settings up to date: its title depends on what is played.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824B9030, settings_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Which title fits to what is played? Without one, the usual title
    const uint32_t firstLineText = Call(ctx, base, pause_get_first_line_text);
    const uint32_t wantedTitle = firstLineText != kNone ? firstLineText : menu::kTopMenuDisplayItem0;
    const uint32_t title = Call(ctx, base, widget_find_child, screen, widgets::kText, wantedTitle);
    ShowPart(ctx, base, screen, widgets::kText, menu::kTopMenuDisplayItem0, 0u);
    // Hide all titles
    ShowPart(ctx, base, screen, widgets::kText, menu::kStartMenuGameCampaign, 0u);
    ShowPart(ctx, base, screen, widgets::kText, menu::kStartMenuGameSavedFilm, 0u);
    ShowPart(ctx, base, screen, widgets::kText, menu::kStartMenuGameEditor, 0u);
    ShowPart(ctx, base, screen, widgets::kText, menu::kStartMenuGameMultiplayer, 0u);
    // Show the one that fits
    if (title != 0)
        Call(ctx, base, widget_set_visible, title, 1u);
    return Call(ctx, base, main_page_update, screen, time);
})

// A line of the page with a player's settings was pressed. In the middle of a game some of them can't be changed.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//        r8 only handed on
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B9150, settings_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32, sixth = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    // Is this the main menu (a kind of game: 3)?
    const uint32_t isPlaying = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
    const uint32_t isInMainMenu = !True(isPlaying) || Load32(TlsSlot(ctx, kGame) + 16) != 3 ? 0u : 1u;
    // Which line it is
    if (listName == menu::kSidebar)
    {
        const uint32_t listFunctions = Load32(listPart);
        const uint32_t functions = Load32(data);
        const uint32_t getLine = Load32(listFunctions + 20);
        Store32(frame.Address(0), kNone);
        const uint32_t lineNumber = CallIndirect(ctx, base, getLine, listPart, event, listName, listPart, data, sixth, 0u, kNone);
        const uint32_t hasName = CallIndirect(ctx, base, Load32(functions + 52), data, lineNumber, names::kName, frame.Address(0));
        // The appearance can only be changed in the main menu. In a game there is a message instead
        if (True(hasName) && Load32(frame.Address(0)) == menu::kAppearance && !True(isInMainMenu))
        {
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kCanNotViewInGame, 0u, 0u, Load32(event + 16), 0u, 1u);
            return 1;
        }
    }
    return Call(ctx, base, main_page_press_line, screen, event, listName, listPart, data);
})

// Tells which columns the list of settings has: only 266.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824B92C0, setting_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    Store32(columns, names::kValue);
    Store32(countAt, Load32(countAt) + 1);
    return ctx.r3.u32;
})

// Gives the name of the text that says how a setting is now. The list itself comes from the menu's designers, the settings from the
// player.
//   In:  r3 list: the list {.., +8 the designers' list, +12 the player's settings {one bit for each switch, .., +20 which buttons, +24
//          which sticks, +28 how fast the view turns}, +16 the screen}
//        r4 line: which line
//        r5 column: which column; kValue is what this list adds
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B92E0, setting_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    constexpr uint32_t kGetFirst = 24, kGetNext = 28, kGetNumber = 44, kGetName = 52;  // functions of a list
    GuestFrame frame(ctx, base, 64);
    // Everything else is asked from the designers' list
    const uint32_t designersList = Load32(list + 8);
    if (line == kNone || column != names::kValue)
        return CallMethod(ctx, base, designersList, kGetName, line, column, numberAt);
    // Which setting does the line show? The name of its text says so
    const uint32_t settingAt = frame.Address(0), valueAt = frame.Address(4), textAt = frame.Address(8);
    Store32(settingAt, kNone);
    if (!True(CallMethod(ctx, base, designersList, kGetName, line, names::kName, settingAt)))
        return 1;
    // For each setting the page has another list with what can be chosen
    const uint32_t setting = Load32(settingAt), choices = h3::native::menu_pages::FindList(Load32(list + 16), setting);
    if (choices == 0)
        return 1;
    // How it is now
    const uint32_t settings = Load32(list + 12);
    uint32_t now = kNone;
    switch (setting)
    {
    case names::kLookSensitivity: now = Load32(settings + 28); break;
    case menu::kLookInversion: now = Load32(settings) & 1; break;
    case menu::kLookCentering: now = Load32(settings) >> 2 & 1; break;
    case menu::kCrouchLock: now = Load32(settings) >> 3 & 1; break;
    case menu::kJoystickLayout: now = Load32(settings + 24); break;
    case menu::kButtonLayout: now = Load32(settings + 20); break;
    }
    // Look for that choice, and give the name of its text
    for (uint32_t choice = CallMethod(ctx, base, choices, kGetFirst); choice != kNone; choice = CallMethod(ctx, base, choices, kGetNext, choice))
    {
        Store32(valueAt, kNone);
        if (!True(CallMethod(ctx, base, choices, kGetNumber, choice, names::kValue, valueAt)) || Load32(valueAt) != now)
            continue;
        Store32(textAt, kNone);
        if (True(CallMethod(ctx, base, choices, kGetName, choice, names::kName, textAt)))
            Store32(numberAt, Load32(textAt));
        break;
    }
    return 1;
})

// Makes the two pieces of text that the page with the controller's settings fills in: how the buttons and the sticks are used.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B9518, controller_page_make_fill_ins, {
    constexpr uint32_t kFirstTextName = 0x8205215C, kSecondTextName = 0x82052198, kControllerPageFillButtonSetting = 0x824B9B70,
        kControllerPageFillStickSetting = 0x824B9BF0;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Take memory for it; without memory it is left out
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 20u);
    if (memory != 0)
    {
        // A fill-in is {functions, the name in the text, .., the page, the function that writes it}
        Store32(memory, kFillInFunctions);
        Store32(memory + 12, screen);
        Store32(memory + 4, kFirstTextName);
        Store32(memory + 16, kControllerPageFillStickSetting);
        Store16(memory + 8, 0);
    }
    Call(ctx, base, screen_add_fill_in, screen, memory);
    // Take memory for it; without memory it is left out
    const uint32_t memory2 = Call(ctx, base, menu_memory_allocate, 20u);
    if (memory2 != 0)
    {
        Store32(memory2, kFillInFunctions);
        Store32(memory2 + 12, screen);
        Store32(memory2 + 4, kSecondTextName);
        Store32(memory2 + 16, kControllerPageFillButtonSetting);
        Store16(memory2 + 8, 0);
    }
    return Call(ctx, base, screen_add_fill_in, screen, memory2);
})

// Makes the list of the controller's settings for the user.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824B9600, controller_page_make_list, {
    constexpr uint32_t kSettingListFunctions = 0x820522A0, kSettingListOpen = 0x8205230C;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, screen_make_lists, screen);
    // Whose page is it? The settings lie at 2,512 bytes for each user
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController > 3)
        return firstController;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    Store32(frame.Address(0), kNone);
    // The list that the designers made; the new one adds how each setting is now
    const uint32_t childByKey = Call(ctx, base, ui_find_child_by_key, screen, menu::kSidebarItems, frame.Address(0));
    if (childByKey == 0)
        return 0;
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 20u);
    if (list == 0)
        return 0;
    Store32(list + 8, childByKey);
    Store32(list + 16, screen);
    // Which functions belong to it: the C++ way to make an object
    Store32(list, kSettingListFunctions);
    Store32(list + 4, 0);
    Store32(list + 12, userOffset + kUserSettingsKept);
    // The page keeps it with its other lists (+404)
    const uint32_t isOpen = CallIndirect(ctx, base, Load32(kSettingListOpen), list);
    if (True(isOpen))
    {
        Store32(((Load32(screen + 532) + 101) << 2) + screen, list);
        Store32(screen + 532, Load32(screen + 532) + 1);
        return isOpen;
    }
    // It couldn't be opened: destroy it
    CallMethod(ctx, base, list, 0, 0u);
    return Call(ctx, base, menu_memory_free, list);
})

// The A button was pressed on a choice for one of the controller's settings: it counts from now on.
//   In:  r3 screenHandle: the page {.., +216 the lit line, .., +220 nothing can be lit}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 0 = the A button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B9718, controller_page_handle_event, {
    const uint32_t screenHandle = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t screen = screenHandle, choiceAt = frame.Address(0);
    // The line that is lit, the list that it is in, and what this list shows
    const uint32_t lit = Load8(screen + 220) == 0 ? Load32(screen + 216) : 0;
    uint32_t list = 0, data = 0;
    if (lit != 0 && Load32(lit + 8) == widgets::kLine)
    {
        list = Call(ctx, base, widget_find_own_list, lit);
        data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    }
    // The A button, by a user who is there. Which choice is on that line?
    const uint32_t controller = Load32(event + menu_events::kController), userOffset = controller * 2512;
    bool isChosen = controller <= 3 && True(Call(ctx, base, user_is_present, kConsoleUsers + userOffset)) && list != 0 && data != 0 &&
                    Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kA;
    if (isChosen)
    {
        Store32(choiceAt, kNone);
        const uint32_t number = Call(ctx, base, menu_list_get_data_line, list);
        isChosen = True(CallMethod(ctx, base, data, 44, number, names::kValue, choiceAt));
    }
    if (!isChosen)
        return Call(ctx, base, main_page_handle_event, screen, event);
    // The list is named after the setting
    const uint32_t settings = kUserSettingsKept + userOffset, choice = Load32(choiceAt), isOn = choice != 0 ? 1 : 0;
    switch (Load32(list + 64))
    {
    case names::kLookSensitivity:
        if (int32_t(choice) >= 0)
            Call(ctx, base, user_settings_set_look_sensitivity, settings, choice, 1u);
        break;
    case menu::kLookInversion:
        Call(ctx, base, user_settings_set_look_inversion, settings, isOn, 1u);
        break;
    case menu::kLookCentering:
        Call(ctx, base, user_settings_set_look_centering, settings, isOn, 1u);
        break;
    case menu::kCrouchLock:
        Call(ctx, base, user_settings_set_crouch_lock, settings, isOn, 1u);
        break;
    }
    // The line shows it
    CallMethod(ctx, base, lit, 108);
    return 1;
})

// Lights the choice in a list that fits the setting as it is now.
//   In:  r3 screen: the page
//        r4 list: the list on the screen {.., +64 the name of the setting that it is for}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(824B9918, controller_page_light_choice, {
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32;
    constexpr uint32_t kMostUsers = 4, kUserBytes = 2512;
    GuestFrame frame(ctx, base, 32);
    // Whose page is it?
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen), user = controller * kUserBytes;
    if (controller >= kMostUsers)
        return controller;
    const uint32_t isPresent = Call(ctx, base, user_is_present, kConsoleUsers + user);
    if (!True(isPresent))
        return isPresent;
    const auto Choose = [&](uint32_t value) {
        return value == kNone ? isPresent : Call(ctx, base, list_widget_choose_by_number, list, names::kValue, value, 0u);
    };
    // Settings with yes or no are one bit each
    const auto Bit = [&](uint32_t number) { return Load32(kUserSettingsKept + user) >> number & 1; };
    switch (Load32(list + 64))
    {
    case menu::kLookInversion: return Choose(Bit(0));
    case menu::kLookCentering: return Choose(Bit(2));
    case menu::kCrouchLock: return Choose(Bit(3));
    case names::kLookSensitivity: return Choose(Load32(kLookSpeeds + user));
    default: return isPresent;
    }
})

// Writes the text for a choice: looks for its number in one of the screen's lists.
//   In:  r3 screen: the screen {.., +404 its lists, .., +532 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 listName: the list's name
//        r7 choice: the choice's number
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B99E8, screen_write_choice_text, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32, listName = ctx.r6.u32, choice = ctx.r7.u32;
    GuestFrame frame(ctx, base, 2144);
    constexpr uint32_t kLists = 404, kListCount = 532, kGetText = 124;             // of the screen
    constexpr uint32_t kFirst = 24, kNext = 28, kGetNumber = 44, kGetName = 52;    // functions of a list
    constexpr uint32_t kMostLetters = 1024;
    const uint32_t valueAt = frame.Address(0), nameAt = frame.Address(4), found = frame.Address(16);
    // Look for the list
    uint32_t list = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(screen + kListCount)); ++i)
    {
        list = Load32(screen + kLists + i * 4);
        if (Load32(list + 4) == listName)
            break;
        list = 0;
    }
    if (list == 0)
        return 0;
    // Look for the choice in it, read the name of its text, and then the text
    for (uint32_t line = CallMethod(ctx, base, list, kFirst); line != kNone; line = CallMethod(ctx, base, list, kNext, line))
    {
        Store32(valueAt, kNone);
        if (!True(CallMethod(ctx, base, list, kGetNumber, line, names::kValue, valueAt)) || Load32(valueAt) != choice)
            continue;
        if (!True(CallMethod(ctx, base, list, kGetName, line, names::kDescription, nameAt)))
            continue;
        Store16(found, 0);
        if (!True(CallMethod(ctx, base, screen, kGetText, Load32(nameAt), found)))
            continue;
        Call(ctx, base, ustrncpy, text, found, size > kMostLetters ? kMostLetters : size);
        return 1;
    }
    return 0;
})

// Writes how the buttons are used.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824B9B70, controller_page_fill_button_setting, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // Whose page is it? 2,512 bytes for each user
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController > 3)
        return 0;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (True(isPresent))
    {
        // Six ways: standard, south paw, boxer, green thumb, professional, walkie-talkie
        return Call(ctx, base, screen_write_choice_text, screen, text, size, menu::kButtonLayout, Load32(kButtonSettings + userOffset));
    }
    return 0;
})

// Writes how the sticks are used.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824B9BF0, controller_page_fill_stick_setting, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // Whose page is it? 2,512 bytes for each user
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController > 3)
        return 0;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (True(isPresent))
    {
        // Four ways: standard, south paw, legacy, legacy south paw
        return Call(ctx, base, screen_write_choice_text, screen, text, size, menu::kJoystickLayout, Load32(kStickSettings + userOffset));
    }
    return 0;
})

// Opens the page where one chooses how the buttons are used, and lights the choice that counts now.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B9C70, button_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Whose page is it? 2,512 bytes for each user
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController <= 3)
    {
        const uint32_t userOffset = firstController * 2512;
        const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
        if (True(isPresent))
        {
            const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
            if (list != 0)
                // Light the line whose value is the present setting
                Call(ctx, base, list_widget_choose_by_number, list, names::kValue, Load32(kButtonSettings + userOffset), 0u);
        }
    }
    return Call(ctx, base, screen_open_with_script, screen);
})

// The A button was pressed on a choice for the buttons: it counts from now on, and the page closes.
//   In:  r3 screenHandle: the page {.., +216 the lit line, .., +220 nothing can be lit}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 0 = the A button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B9CF0, button_page_handle_event, {
    const uint32_t screenHandle = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t data = 0;
    uint32_t list = 0;
    // The lit line and its list
    if (Load8(screenHandle + 220) == 0)
    {
        const uint32_t focused = Load32(screenHandle + 216);
        // (kind 5 is a line of a list)
        if (focused != 0 && Load32(focused + 8) == 5)
        {
            const uint32_t screen = Call(ctx, base, widget_find_own_list, focused);
            if (screen != 0)
                data = Call(ctx, base, list_widget_get_data, screen);
            list = screen;
        }
    }
    const uint32_t controller = Load32(event + menu_events::kController);
    const uint32_t eventKind = Load32(event + menu_events::kInput);
    const uint32_t button = Load32(event + menu_events::kButton);
    if (controller <= 3)
    {
        const uint32_t userOffset = controller * 2512;
        // Is the user still there?
        const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
        if (True(isPresent) && list != 0 && data != 0 && eventKind == menu_events::kButtonPressed && button == menu_events::kA)
        {
            const uint32_t functions = Load32(data);
            Store32(frame.Address(0), kNone);
            // Which choice is it?
            const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
            const uint32_t hasValue = CallIndirect(ctx, base, Load32(functions + 44), data, dataLine, names::kValue, frame.Address(0));
            if (True(hasValue) && Load32(list + 64) == menu::kSidebar)
            {
                const uint32_t choice = Load32(frame.Address(0));
                if (int32_t(choice) >= 0)
                {
                    // Set it
                    Call(ctx, base, user_settings_set_button_layout, userOffset + kUserSettingsKept, choice, 1u);
                }
                Call(ctx, base, main_page_go_back, screenHandle);
                return 1;
            }
        }
    }
    return Call(ctx, base, main_page_handle_event, screenHandle, event);
})

// Opens the page where one chooses how the sticks are used, and lights the choice that counts now.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B9E50, stick_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Whose page is it? 2,512 bytes for each user
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController <= 3)
    {
        const uint32_t userOffset = firstController * 2512;
        const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
        if (True(isPresent))
        {
            const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
            if (list != 0)
                // Light the line whose value is the present setting
                Call(ctx, base, list_widget_choose_by_number, list, names::kValue, Load32(kStickSettings + userOffset), 0u);
        }
    }
    return Call(ctx, base, screen_open_with_script, screen);
})

// The A button was pressed on a choice for the sticks: it counts from now on, and the page closes.
//   In:  r3 screenHandle: the page {.., +216 the lit line, .., +220 nothing can be lit}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 0 = the A button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B9ED0, stick_page_handle_event, {
    const uint32_t screenHandle = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t data = 0;
    uint32_t list = 0;
    // The lit line and its list
    if (Load8(screenHandle + 220) == 0)
    {
        const uint32_t focused = Load32(screenHandle + 216);
        // (kind 5 is a line of a list)
        if (focused != 0 && Load32(focused + 8) == 5)
        {
            const uint32_t screen = Call(ctx, base, widget_find_own_list, focused);
            if (screen != 0)
                data = Call(ctx, base, list_widget_get_data, screen);
            list = screen;
        }
    }
    const uint32_t controller = Load32(event + menu_events::kController);
    const uint32_t eventKind = Load32(event + menu_events::kInput);
    const uint32_t button = Load32(event + menu_events::kButton);
    if (controller <= 3)
    {
        const uint32_t userOffset = controller * 2512;
        // Is the user still there?
        const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
        if (True(isPresent) && list != 0 && data != 0 && eventKind == menu_events::kButtonPressed && button == menu_events::kA)
        {
            const uint32_t functions = Load32(data);
            Store32(frame.Address(0), kNone);
            // Which choice is it?
            const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
            const uint32_t hasValue = CallIndirect(ctx, base, Load32(functions + 44), data, dataLine, names::kValue, frame.Address(0));
            if (True(hasValue) && Load32(list + 64) == menu::kSidebar)
            {
                const uint32_t choice = Load32(frame.Address(0));
                if (int32_t(choice) >= 0)
                {
                    // Set it
                    Call(ctx, base, user_settings_set_stick_layout, userOffset + kUserSettingsKept, choice, 1u);
                }
                Call(ctx, base, main_page_go_back, screenHandle);
                return 1;
            }
        }
    }
    return Call(ctx, base, main_page_handle_event, screenHandle, event);
})

// Makes the two pieces of text that the page with the player's looks fills in.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BA030, looks_page_make_fill_ins, {
    constexpr uint32_t kServiceTagTextName = 0x82052514, kChoiceTextName = 0x82052530, kLooksPageFillServiceTag = 0x824BA970,
        kLooksPageFillChoice = 0x824BA9F0;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Take memory for it; without memory it is left out
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 20u);
    if (memory != 0)
    {
        // A fill-in is {functions, the name in the text, .., the page, the function that writes it}
        Store32(memory, kFillInFunctions);
        Store32(memory + 12, screen);
        Store32(memory + 4, kServiceTagTextName);
        Store32(memory + 16, kLooksPageFillServiceTag);
        Store16(memory + 8, 0);
    }
    Call(ctx, base, screen_add_fill_in, screen, memory);
    // Take memory for it; without memory it is left out
    const uint32_t memory2 = Call(ctx, base, menu_memory_allocate, 20u);
    if (memory2 != 0)
    {
        Store32(memory2, kFillInFunctions);
        Store32(memory2 + 12, screen);
        Store32(memory2 + 4, kChoiceTextName);
        Store32(memory2 + 16, kLooksPageFillChoice);
        Store16(memory2 + 8, 0);
    }
    return Call(ctx, base, screen_add_fill_in, screen, memory2);
})

// Opens the page with the player's looks; one line isn't there for some users.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824BA118, looks_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open_with_script, screen);
    // Only in a test version without the campaign: then a line is taken out. The finished game never is one
    const uint32_t isTestVersion = Call(ctx, base, test_version_lacks_campaign);
    if (!True(isTestVersion))
        return isTestVersion;
    const uint32_t listCount = Load32(screen + 532);
    if (int32_t(listCount) <= 0)
        return isTestVersion;
    for (uint32_t index = 0; int32_t(index) < int32_t(listCount); ++index)
    {
        const uint32_t at = screen + 404 + index * 4;
        // Look for the list, and take the line "model" out of it
        if (Load32(Load32(at) + 4) != menu::kSidebarItems)
            continue;
        const uint32_t list = Load32(((index + 101) << 2) + screen);
        if (list == 0)
            return 0;
        return CallMethod(ctx, base, list, 96, names::kName, menu::kModel);
    }
    return isTestVersion;
})

// Keeps the page with the player's looks up to date; when the console's keyboard is done, takes the new letters.
//   In:  r3 screen: the page {.., +6920 the keyboard}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824BA1D8, looks_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    constexpr uint32_t kKeyboard = 6920, kMostUsers = 4;
    constexpr int32_t kIsDone = 4;  // the keyboard's state (+6, 2 bytes); 1 to 3: the player is still typing
    constexpr uint32_t kReset = 28;        // a function of the keyboard
    GuestFrame frame(ctx, base, 32);
    // {.., +8 whose it is, or -1, .., +16 the letters}
    if (const uint32_t keyboard = Load32(screen + kKeyboard); keyboard != 0 && Load32(keyboard + 8) < kMostUsers)
    {
        const int32_t state = Short(keyboard + 6);
        if (state == kIsDone)
            Call(ctx, base, looks_page_take_letters, screen, Load32(keyboard + 8), keyboard + 16);
        if (state < 1 || state > 3)
        {
            // Get the keyboard ready for the next time; it belongs to nobody now
            CallMethod(ctx, base, Load32(screen + kKeyboard), kReset);
            Store32(Load32(screen + kKeyboard) + 8, kNone);
        }
    }
    return Call(ctx, base, main_page_update, screen, time);
})

// A line of the page with the player's looks was pressed: change the letters on the armor, or a choice of two.
//   In:  r3 screen: the page {.., +6920 what opens the console's keyboard}
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
H3_REPLACE_INT(824BA588, looks_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4208);
    constexpr uint32_t kKeyboard = 6920, kUserSize = 2512, kIsGuest = 4, kMainMenu = 3;
    constexpr uint32_t kGetLine = 20, kGetText = 52, kReadText = 124;  // functions of a list, of its lines, and of a page
    const auto User = [&] { return Load32(event + 16); };
    // Not in the middle of a game, only in the main menu
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    const bool isMainMenu = isRunning && Load32(game + 16) == kMainMenu;
    const uint32_t nameAt = frame.Address(0), title = frame.Address(16), description = frame.Address(2064);
    // The letters on the armor: open the console's keyboard. Tells whether it is open
    const auto OpenKeyboard = [&] {
        // {.., +6 (2 bytes) 1 to 3 while it is open, +8 which user, +12 which letters are allowed, .., +1680 how many}
        const auto Keyboard = [&] { return Load32(screen + kKeyboard); };
        if (Keyboard() == 0 || (Short(Keyboard() + 6) >= 1 && Short(Keyboard() + 6) <= 3))
            return false;
        const uint32_t itsUser = User() * kUserSize;
        if ((Load16(kConsoleUsers + itsUser) & kIsGuest) != 0)
        {
            Call(ctx, base, menu_play_sound, 0u, kNone);
            return false;
        }
        // Two texts explain what it is for
        Store16(title, 0);
        Store16(description, 0);
        if (!True(CallMethod(ctx, base, screen, kReadText, menu::kServiceTagKeyboardName, title))
            || !True(CallMethod(ctx, base, screen, kReadText, menu::kServiceTagKeyboardDescription, description)))
            return false;
        const uint32_t keyboard = Keyboard();
        Store32(keyboard + 8, User());
        Call(ctx, base, keyboard_task_set_text, Keyboard(), kServiceTags + itsUser);
        Call(ctx, base, keyboard_task_set_title, Keyboard(), title);
        Call(ctx, base, keyboard_task_set_description, Keyboard(), description);
        Store32(Keyboard() + 1680, 4);
        Store32(Keyboard() + 12, 0x4008);
        return True(Call(ctx, base, shared_places_add, Keyboard()));
    };
    if (listName == menu::kSidebar)
    {
        // Which line is it?
        Store32(nameAt, kNone);
        if (True(CallMethod(ctx, base, data, kGetText, CallMethod(ctx, base, listPart, kGetLine), names::kName, nameAt)))
        {
            const uint32_t line = Load32(nameAt);
            if (line == menu::kGender)
                h3::native::menu_pages::AskQuestion(ctx, base, screen, User(), questions::kSettingsPickGender, true);
            else if (line == menu::kServiceTag)
            {
                if (!isMainMenu)
                {
                    Call(ctx, base, player_message_show, kPlayerMessages, alerts::kCanNotViewInGame, 0u, 0u, User(), 0u, 1u);
                    return 1;
                }
                if (OpenKeyboard())
                    return 1;
            }
        }
    }
    return Call(ctx, base, main_page_press_line, screen, event, listName, listPart, data);
})

// The answer to a question that the page with the player's looks asked.
//   In:  r4 answerHandle: the answer: {.., +16 controller, .., +24 which answer, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824BA8B0, looks_page_handle_answer, {
    const uint32_t answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kUserSize = 2512, kFirstAnswer = 0, kSecondAnswer = 1;
    const uint32_t controller = Load32(answerHandle + 16), choice = Load32(answerHandle + 24), question = Load32(answerHandle + 28);
    if (question == questions::kSettingsPickGender)
    {
        // The first answer is "male", the second one "female"
        if (choice == kFirstAnswer || choice == kSecondAnswer)
            Call(ctx, base, user_settings_set_looks_flag, kUserSettingsKept + controller * kUserSize, choice == kSecondAnswer ? 1u : 0u, 1u);
        return 1;
    }
    if (question != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    // "Choose where to save first": with a yes the console asks for a place
    if (choice == kFirstAnswer)
        Call(ctx, base, user_begin_sign_in_check, controller);
    return 1;
})

// Writes the letters that the player wears on the armor.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if the user is known
// (name unconfirmed)
H3_REPLACE_INT(824BA970, looks_page_fill_service_tag, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    Store16(frame.Address(0), 0);
    // Whose page is it? 2,512 bytes for each user
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t userOffset = firstController * 2512;
    if ((userOffset + kUserSettingsKept) == 0)
        return 0;
    Call(ctx, base, wide_string_copy_256, frame.Address(0), userOffset + kServiceTags);
    // Not more letters than there are
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes which of two choices the player has made.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BA9F0, looks_page_fill_choice, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2096);
    Store16(frame.Address(0), 0);
    // Whose page is it? 2,512 bytes for each user
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t userOffset = firstController * 2512;
    const uint32_t settings = userOffset + kUserSettingsKept;
    if (settings == 0)
        return 0;
    // Bit 16 of the settings; the two texts come from the menu's own list
    const uint32_t choiceName = ((Load32(kUserSettingsKept + userOffset) >> 4) & 1) != 0 ? menu::kFemale : menu::kMale;
    const uint32_t hasText = CallMethod(ctx, base, screen, 124, choiceName, frame.Address(0));
    if (True(hasText))
    {
        const uint32_t mostLetters = size > 1024 ? 1024 : size;
        Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    }
    return hasText;
})

// Tells which columns the list of the armor's pieces has: kValue and kDescription.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824BAAB0, armor_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // Write the two names one after the other, and count them
    Store32(countAt, 0);
    Store32(columns, names::kValue);
    const uint32_t count = Load32(countAt);
    const uint32_t nextCount = count + 1;
    Store32(countAt, nextCount);
    Store32((nextCount << 2) + columns, names::kDescription);
    Store32(countAt, Load32(countAt) + 1);
    return ctx.r3.u32;
})

// Gives the names of the texts for a piece of the armor: what the player wears there.
//   In:  r3 list: the list {.., +8 the designers' list, +12 the player's settings, +16 the screen}
//        r4 line: which line
//        r5 column: which column; kValue and kDescription are what this list adds
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BAAE8, armor_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // These two columns belong to this list; the others are asked from the designers' list
    if (line != kNone && (column == names::kValue || column == names::kDescription))
    {
        const uint32_t source = Load32(list + 8);
        Store32(frame.Address(0), kNone);
        // Which part of the armor does the line stand for? The name of its text says so
        const uint32_t hasName = CallMethod(ctx, base, source, 52, line, names::kName, frame.Address(0));
        if (!True(hasName))
            return 1;
        const uint32_t screen = Load32(list + 16);
        const uint32_t listCount = Load32(screen + 532);
        if (int32_t(listCount) <= 0)
            return 1;
        uint32_t placeIt = Load32(frame.Address(0));
        // The list for this place on the body
        for (uint32_t index = 0; int32_t(index) < int32_t(listCount); ++index)
        {
            const uint32_t at = screen + 404 + index * 4;
            if (Load32(Load32(at) + 4) != placeIt)
                continue;
            if (Load32(((index + 101) << 2) + screen) == 0)
                return 1;
            // What the player wears there, and its text
            const uint32_t armorPiece = Call(ctx, base, user_get_armor_piece, Load32(list + 12), placeIt);
            const uint32_t columnToo = column != names::kValue ? names::kDescription : names::kName;
            Call(ctx, base, armor_page_get_piece_text, Load32(list + 16), Load32(frame.Address(0)), armorPiece, columnToo,
                numberAt);
            return 1;
        }
        return 1;
    }
    const uint32_t sourceB = Load32(list + 8);
    return CallMethod(ctx, base, sourceB, 52, line, column, numberAt);
})

// How many choices a player has for one place of the armor. Some pieces have to be earned first.
//   In:  r3 list: the list {.., +268 the player's settings, +272 which place on the body}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824BAC00, armor_choice_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kPlaceSize = 16, kPieceSize = 28, kMustBeEarned = 2;
    // Spartan (0) or Elite (1)
    const uint32_t settings = Load32(list + 268), species = Load32(settings + 212);
    // The game's list of armor for this kind: {.., +4 how many places on the body, +8 the places {name, +4 how many pieces, +8 the pieces}}
    const uint32_t character = Call(ctx, base, multiplayer_universal_get_customized_character, species >= 2 ? 0 : species);
    if (character == 0)
        return 0;
    const uint32_t wanted = Load32(list + 272);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(character + 4)); ++i)
    {
        const uint32_t place = Load32(character + 8) + i * kPlaceSize;
        if (Load32(place) != wanted)
            continue;
        // Count the pieces that the player may wear {.., +8 (2 bytes) bits, .., +12 what for}
        uint32_t count = 0;
        for (uint32_t k = 0; int32_t(k) < int32_t(Load32(place + 4)); ++k)
        {
            const uint32_t piece = Load32(place + 8) + k * kPieceSize;
            if ((Load16(piece + 8) & kMustBeEarned) == 0
                || True(Call(ctx, base, user_settings_has_earned_armor, Load32(list + 268), Load32(piece + 12))))
                ++count;
        }
        return count;
    }
    return 0;
})

// Tells which columns the list of choices has: kValue, kName and kDescription.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824BACE0, armor_choice_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // The place where the count goes is part of the same record, so it is counted there
    Store32(countAt, 0);
    for (const uint32_t column : { names::kValue, names::kName, names::kDescription })
    {
        const uint32_t count = Load32(countAt);
        Store32(columns + count * 4, column);
        Store32(countAt, count + 1);
    }
    return ctx.r3.u32;
})
