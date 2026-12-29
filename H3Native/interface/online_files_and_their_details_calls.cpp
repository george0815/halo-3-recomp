// Functions for the pages with files on the internet: the list of a player's files, how much room they take, putting files there and
// their details.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "interface/list_columns.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <algorithm>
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
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821E92B0, stored_file_head_get_text);
H3_GAME_FUNCTION(821EBA98, text_widen_1024);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(8220E7E8, system_task_let_run_alone);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(823B7708, task_list_add);
H3_GAME_FUNCTION(823BB708, file_share_find_slot);
H3_GAME_FUNCTION(823BB830, file_share_update_catalogue);
H3_GAME_FUNCTION(824064B8, server_queue_remove);
H3_GAME_FUNCTION(8247BE10, user_has_paid_membership);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(82484370, size_get_text);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486BA0, screen_show_text_from_list);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B228, menu_part_set_settings);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(82491EB0, picture_widget_create_2);
H3_GAME_FUNCTION(82492858, picture_widget_show_line);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824ADA98, file_name_clean);
H3_GAME_FUNCTION(824AF688, record_page_refresh_colors);
H3_GAME_FUNCTION(824B0A90, user_online_files_are_known);
H3_GAME_FUNCTION(824B0CA0, online_file_line_get_flags);
H3_GAME_FUNCTION(824B18E0, online_file_page_is_own);
H3_GAME_FUNCTION(824B2608, stored_files_list_read);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E32E0, list_widget_find_line);
H3_GAME_FUNCTION(824E6438, text_widget_create);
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
    using h3::native::menu_lists::AddColumns;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    // Places in the game's memory
}

// Gives the number at +81216 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824B2800, record_get_81216_b2800, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 81216);
})

// Gives the number at +612 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824B4120, record_get_612_b4120, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 612);
})

// Are a user's files on the internet known already, and may the user see them?
//   In:  r3 controller: which user
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824B0A90, user_online_files_are_known, {
    const uint32_t controller = ctx.r3.u32;
    constexpr uint32_t kUserSize = 2512, kRecordSize = 4176;
    enum : uint32_t { kIsKnown = 2, kIsAskedAgain = 3 };  // states of a record: known; known, but the server is asked again
    GuestFrame frame(ctx, base, 48);
    const uint32_t user = kConsoleUsers + controller * kUserSize;
    // Only with a hard disk, and with an online account that isn't a guest's
    if (Load8(kHasStorage) == 0 || !True(Call(ctx, base, local_user_is_online, user)) || True(Call(ctx, base, user_is_online_guest, user)))
        return 0;
    // For somebody who is kept offline there is nothing to wait for
    const uint32_t isKeptOffline = Call(ctx, base, user_has_paid_membership, user);
    if (True(isKeptOffline))
        return isKeptOffline;
    // What the server has told about each user
    Store32(kUserRecords + controller * kRecordSize, controller);
    const uint32_t state = Load32(kUserRecordState + controller * kRecordSize);
    return state == kIsKnown || state == kIsAskedAgain ? 1 : 0;
})

// The answer of the internet server about a player's files has come: shows it.
//   In:  r3 screen: the page {.., +31480 a new answer has come, .., +31500 light the first line}
// (name unconfirmed)
H3_REPLACE_INT(824B0B68, online_file_page_take_answer, {
    constexpr uint32_t kMustAskAgain = 0x8315BA34, kFileCounts = 0x8315CA60;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 544);
    const uint32_t isUpdated = Call(ctx, base, file_share_update_catalogue, screen + 6936);
    // Nothing new has come, or it isn't complete yet (+6952)
    if (Load8(screen + 31480) == 0)
        return isUpdated;
    if (Load32(screen + 6952) != 0)
        return isUpdated;
    const uint32_t isOwn = Call(ctx, base, online_file_page_is_own, screen);
    uint32_t lastResult = isOwn;
    // One's own files: is it a new number of files?
    if (True(isOwn) && int32_t(Load32(screen + 23356)) > 0)
    {
        const uint32_t fileCount = Load32(screen + 23360);
        const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
        const uint32_t firstControllerOffset = firstController * 4176;
        Store32(kUserRecords + firstControllerOffset, firstController);
        // Then what is known about this user is out of date
        if (fileCount != Load32(kFileCounts + firstControllerOffset))
            Store8(kMustAskAgain + firstControllerOffset, 1);
        lastResult = firstController;
    }
    // Light the first line
    if (Load8(screen + 31500) != 0)
    {
        const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
        lastResult = list;
        if (list != 0)
            lastResult = Call(ctx, base, list_go_to_data_line, screen, list, 0u, 0u, 0u);
        Store8(screen + 31500, 0);
    }
    const uint32_t messageFromServer = screen + 0x5B44;
    if (messageFromServer != 0)
    {
        // A message from the server for the player
        Call(ctx, base, wide_string_copy_256, frame.Address(0), messageFromServer);
        Call(ctx, base, file_name_clean, frame.Address(0));
        const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
        lastResult = length;
        if (int32_t(length) > 0)
        {
            const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
            lastResult = Call(ctx, base, player_message_show, kPlayerMessages, alerts::kOnlineFilesCustomServerMessage, 0u,
                messageFromServer, firstController, 0u, 1u);
        }
    }
    Store8(screen + 31480, 0);
    return lastResult;
})

// Tells whether a line of the list of files is one of the places that only members of Bungie Pro have, and whether that needs attention.
//   In:  r3 screen: the page
//        r4 list: the list on the screen
//        r5 line: which line
//        r6 isProAt: where to put 1 if it is such a place, or 0
//        r7 isImportantAt: where to put 1 if the player should look at it, or 0
// (name unconfirmed)
H3_REPLACE_INT(824B0CA0, online_file_line_get_flags, {
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32, line = ctx.r5.u32, isProAt = ctx.r6.u32, isImportantAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t data = 0;
    uint32_t lastResult = 0;
    // The data that the list shows
    if (list == 0)
        lastResult = screen;
    else
    {
        const uint32_t focusedItem = Call(ctx, base, list_widget_get_data, list);
        data = focusedItem;
        lastResult = focusedItem;
    }
    if (isProAt != 0)
        Store8(isProAt, 0);
    if (isImportantAt != 0)
        Store8(isImportantAt, 0);
    // Function 11 of the data gives a number about a line
    if (data != 0)
    {
        const uint32_t functions = Load32(data);
        Store32(frame.Address(0), 0);
        Store32(frame.Address(4), 0);
        const uint32_t hasPro = CallIndirect(ctx, base, Load32(functions + 44), data, line, menu::kBnetPro, frame.Address(0));
        lastResult = hasPro;
        // Both answers have to be there
        if (True(hasPro))
        {
            const uint32_t hasImportant = CallMethod(ctx, base, data, 44, line, menu::kBnetProImportant, frame.Address(4));
            if (!True(hasImportant))
                return hasImportant;
            if (isProAt != 0)
                Store8(isProAt, (Load32(frame.Address(0)) != 0 ? 1u : 0u));
            if (isImportantAt != 0)
                Store8(isImportantAt, (Load32(frame.Address(4)) != 0 ? 1u : 0u));
            return hasImportant;
        }
    }
    // What was found last; nobody asks for it
    return lastResult;
})

// Chooses for each line of the list of files which signs it shows: a picture of the file, how far it is sent or fetched, that the place is empty, or
// that it is only for members of Bungie Pro.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B0DA0, online_file_page_update_lines, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
    const uint32_t focusedItem = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    if (focusedItem == 0)
        return 0;
    // +0 (byte): should the player look at the place for members? +1 (byte): is it only for members of Bungie Pro? +16 what is known of a file
    // that is on its way {.., +276 its state}
    const uint32_t isImportantAt = frame.Address(0), isProAt = frame.Address(1), transfer = frame.Address(16);
    bool hasBegun = false;
    // For each line that can be seen
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0;
        line = Call(ctx, base, widget_get_next_line, line, 1u))
    {
        const uint32_t mapPicture = Call(ctx, base, widget_find_child, line, widgets::kPicture, names::kMap);
        // Function 5 of a line: which line of the data it shows. There are 25 files at most, 304 bytes each from +23880 of the page on
        const uint32_t dataLine = CallMethod(ctx, base, line, 20), file = dataLine < 25 ? screen + 23880 + dataLine * 304 : 0;
        // Is it on its way at the moment? Kind 2: a file that is known
        const bool isMoving =
            file != 0 && True(Call(ctx, base, file_share_find_slot, kFileTransferList, h3::native::Whole{Load64(screen + 6928)}, dataLine, transfer));
        const bool isThere = !isMoving && file != 0 && Load32(file) == 2;
        const uint32_t state = Load32(transfer + 276);
        Store8(isProAt, 0);
        Store8(isImportantAt, 0);
        Call(ctx, base, online_file_line_get_flags, screen, list, dataLine, isProAt, isImportantAt);
        const uint32_t isPro = Load8(isProAt);
        const auto Show = [&](uint32_t kind, uint32_t name, uint32_t isShown) {
            ShowPart(ctx, base, line, kind, name, isShown);
        };
        // A file that is there: its kind, which rules it holds, and its picture
        const uint32_t isFile = isThere && isPro == 0 ? 1u : 0u;
        Show(widgets::kPicture, menu::kType, isFile);
        Show(widgets::kPicture, names::kGameVariant, isFile);
        Show(widgets::kPicture, names::kMap, isFile);
        // A file that is on its way: 1 to 4: it is sent to the internet (picture 1), 5 to 8: it is fetched (picture 0). The sign looks different
        // while it only waits for its turn (1 and 5)
        Show(widgets::kPicture, menu::kTransfers, isMoving && isPro == 0 ? 1u : 0u);
        const uint32_t sign = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kTransfers);
        if (sign != 0)
            Store32(sign + 204, isMoving && state >= 1 && state <= 4 ? 1 : 0);
        const uint32_t sameSign = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kTransfers);
        if (sameSign != 0)
            Call(ctx, base, widget_set_alternative_look, sameSign, isMoving && state != 1 && state != 5 ? 1u : 0u);
        // An empty place: a dark area, a sign and a text
        const uint32_t isEmpty = !isThere && !isMoving && isPro == 0 ? 1u : 0u;
        Show(widgets::kPicture, menu::kBackgroundColor, isEmpty);
        Show(widgets::kPicture, menu::kEmpty, isEmpty);
        Show(widgets::kText, menu::kItem, isEmpty);
        // A place for members of Bungie Pro: a text, an area and signs
        Show(widgets::kText, menu::kBnetProText, isPro);
        Show(widgets::kPicture, menu::kBnetProBackground, isPro);
        Show(widgets::kPicture, menu::kBnetProLogo, isPro);
        Show(widgets::kPicture, menu::kBnetProImportant, isPro != 0 && Load8(isImportantAt) != 0 ? 1u : 0u);
        // Only one picture is loaded at a time: once one has begun, the others wait for the next turn
        if (mapPicture != 0 && !hasBegun && Load32(mapPicture + 300) == kNone)
        {
            Call(ctx, base, picture_widget_show_line, mapPicture, focusedItem, dataLine, 1u);
            hasBegun = Load32(mapPicture + 300) != kNone;
        }
    }
    return 0;
})

// Chooses which help texts stand below the list of files, for the line that is lit.
//   In:  r3 screen: the page {.., +31501 the list is known, +31502 it is being fetched}
// (name unconfirmed)
H3_REPLACE_INT(824B1508, online_file_page_update_help, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kFiles = 25, kFileSize = 304, kFilesAt = 23880, kUserAt = 6928;  // in the page
    constexpr uint32_t kListIsKnown = 31501, kIsFetched = 31502;                        // (bytes)
    constexpr uint32_t kIsKnownFile = 2;                                                // a kind of line
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t needsProAt = frame.Address(0), list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
    Store8(needsProAt, 0);
    // What is in the lit line: nothing, or a place that only members of Bungie Pro have, or a file?
    bool isEmpty = false, needsPro = false;
    if (list != 0)
    {
        const uint32_t line = Call(ctx, base, menu_list_get_data_line, list), file = line < kFiles ? screen + kFilesAt + line * kFileSize : 0;
        // (A file that is being sent or fetched has a place, too)
        const bool isMoving = file != 0
            && True(Call(ctx, base, file_share_find_slot, kFileTransferList, h3::native::Whole{Load64(screen + kUserAt)}, line, frame.Address(16)));
        const bool isKnown = !isMoving && file != 0 && Load32(file) == kIsKnownFile;
        Call(ctx, base, online_file_line_get_flags, screen, list, line, needsProAt, 0u);
        needsPro = Load8(needsProAt) != 0;
        isEmpty = !isKnown && !isMoving && !needsPro;
    }
    // Show the text that fits, but only when the list is complete. For a place without a file it depends on whose files these are
    const auto IsComplete = [&] { return Load8(screen + kListIsKnown) != 0 && Load8(screen + kIsFetched) == 0; };
    const auto IsOwn = [&] { return True(Call(ctx, base, online_file_page_is_own, screen)); };
    ShowPart(ctx, base, screen, widgets::kGroup, menu::kEmptyOwner, isEmpty && IsOwn() && IsComplete());
    ShowPart(ctx, base, screen, widgets::kGroup, menu::kEmpty, isEmpty && !IsOwn() && IsComplete());
    ShowPart(ctx, base, screen, widgets::kGroup, menu::kBnetPro, needsPro && IsComplete());
    ShowPart(ctx, base, screen, widgets::kGroup, menu::kFileInfoBlock, !isEmpty && !needsPro && IsComplete());
    return ctx.r3.u32;
})

// Draws the bar that shows how much of the room for files on the internet is used.
//   In:  r3 screen: the page {.., +23344 all room (8 bytes), .., +31488 what is used}
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824B1790, online_file_page_refresh_room, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    Call(ctx, base, record_page_refresh_colors, screen, second);
    // Not known yet, or no bar on this page
    const uint32_t bar = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kProgress), used = Load32(screen + 31488);
    if (used == kNone || bar == 0)
        return bar;
    // Which part of it, 0 to 1. (Only the lower half of the 8 bytes with the room counts)
    const uint32_t allRoom = Load32(screen + 23344 + 4);
    const double nothing = Real(kZero), one = Real(kOne);
    const double part = allRoom != 0 ? Single(ToReal(used) / ToReal(allRoom)) : nothing;
    const double share = !(part > nothing) ? nothing : part < one ? part : one;
    // Make the bar as long as that: 112 bytes from +80 on say where the bar is and how large; +60 of them is the width
    const uint32_t settings = frame.Address(16), width = settings + 60;
    Call(ctx, base, memory_copy, settings, bar + 80, 112u);
    StoreFloat(width, Single(Real(width) * share));
    Call(ctx, base, menu_part_set_settings, bar, settings, 0u);
    // An empty bar isn't drawn at all
    return Call(ctx, base, widget_set_visible, bar, share > nothing ? 1u : 0u);
})

// Something happened on the page with files: it does what all pages of its kind do.
//   In:  r3 screen: the page
//        r4 event: what happened
// (name unconfirmed)
H3_REPLACE_INT(824B1ED8, online_file_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    return Call(ctx, base, main_page_handle_event, screen, event);
})

// Writes how much room the files take.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824B1EE0, online_file_page_fill_used_room, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t used = Load32(screen + 31488);
    Store16(frame.Address(0), 0);
    // Not known yet. Else a number with a unit, such as "3.5 MB"
    if (used == kNone)
        return 0;
    const uint32_t hasText = Call(ctx, base, size_get_text, used, frame.Address(0));
    if (!True(hasText))
        return 0;
    // At most 1024 letters
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes how much room there is for files.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824B1F50, online_file_page_fill_all_room, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2080);
    const uint32_t state = Load32(screen + 6952);
    Store16(frame.Address(0), 0);
    // Has the server's answer come? Then +23344 is how many bytes there are
    if (state != 0)
        return 0;
    const uint64_t allRoom = Load64(screen + 23344);
    if (uint32_t(allRoom) != kNone)
    {
        const uint32_t hasText = Call(ctx, base, size_get_text, h3::native::Whole{allRoom}, frame.Address(0));
        if (True(hasText))
        {
            // At most 1024 letters
            const uint32_t mostLetters = size > 1024 ? 1024 : size;
            Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
            return 1;
        }
    }
    return 0;
})

// Writes how much room is still free for files.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824B1FD0, online_file_page_fill_free_room, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2080);
    const uint32_t state = Load32(screen + 6952);
    const uint32_t used = Load32(screen + 31488);
    Store16(frame.Address(0), 0);
    // Has the server's answer come?
    if (state != 0)
        return 0;
    const uint64_t allRoom = Load64(screen + 23344);
    if (uint32_t(allRoom) != kNone && used != kNone)
    {
        const uint32_t free = uint32_t(allRoom) - used;
        // Never less than 0
        const uint32_t freeNow = int32_t(free) <= 0 ? 0 : free;
        const uint32_t hasText = Call(ctx, base, size_get_text, freeNow, frame.Address(0));
        if (True(hasText))
        {
            const uint32_t mostLetters = size > 1024 ? 1024 : size;
            Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
            return 1;
        }
    }
    return 0;
})

// Writes the first of three texts that the internet server has sent for a user.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B2110, server_message_fill_first, {
    constexpr uint32_t kFirstTexts = 0x8315BE58;
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // Only for one of the console's four users who is there
    if (firstController > 3)
        return 0;
    const uint32_t isPresent = Call(ctx, base, user_is_present, firstController * 2512 + kConsoleUsers);
    if (!True(isPresent))
        return 0;
    const uint32_t userOffset = firstController * 4176;
    // The record notes whose it is
    Store32(kUserRecords + userOffset, firstController);
    // 4176 bytes for each user: what the server has told about them. The text has up to 256 letters
    if (Load8(kUserRecordIsThere + userOffset) == 0)
        return 0;
    Call(ctx, base, wide_string_copy_256, frame.Address(0), userOffset + kFirstTexts);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the second of three texts that the internet server has sent for a user.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B21B8, server_message_fill_second, {
    constexpr uint32_t kSecondTexts = 0x8315C058;
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // Only for one of the console's four users who is there
    if (firstController > 3)
        return 0;
    const uint32_t isPresent = Call(ctx, base, user_is_present, firstController * 2512 + kConsoleUsers);
    if (!True(isPresent))
        return 0;
    const uint32_t userOffset = firstController * 4176;
    // The record notes whose it is
    Store32(kUserRecords + userOffset, firstController);
    // 4176 bytes for each user: what the server has told about them. The text has up to 256 letters
    if (Load8(kUserRecordIsThere + userOffset) == 0)
        return 0;
    Call(ctx, base, wide_string_copy_256, frame.Address(0), userOffset + kSecondTexts);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the third of three texts that the internet server has sent for a user.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B2260, server_message_fill_third, {
    constexpr uint32_t kThirdTexts = 0x8315C258;
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // Only for one of the console's four users who is there
    if (firstController > 3)
        return 0;
    const uint32_t isPresent = Call(ctx, base, user_is_present, firstController * 2512 + kConsoleUsers);
    if (!True(isPresent))
        return 0;
    const uint32_t userOffset = firstController * 4176;
    // The record notes whose it is
    Store32(kUserRecords + userOffset, firstController);
    // 4176 bytes for each user: what the server has told about them. The text has up to 256 letters
    if (Load8(kUserRecordIsThere + userOffset) == 0)
        return 0;
    Call(ctx, base, wide_string_copy_256, frame.Address(0), userOffset + kThirdTexts);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Keeps the page where one chooses a kind of files up to date; it closes if the files aren't known any more.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824B2308, file_kind_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kCategory);
    if (list != 0)
    {
        // The text that explains the lit line comes from the list's data (column 670, the description)
        const uint32_t listName = Load32(list + 284);
        const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
        Call(ctx, base, screen_show_text_from_list, screen, names::kDescription, listName, dataLine, 670u);
    }
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t areKnown = Call(ctx, base, user_online_files_are_known, firstController);
    if (True(areKnown))
        return areKnown;
    // Function 48 closes the page
    return CallMethod(ctx, base, screen, 192, 0u, 1u);
})

// Writes how much room is still free on the page that puts a file on the internet.
//   In:  r3 screen: the page {.., +6812 what is used, +6816 all room}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824B2588, file_store_page_fill_free_room, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t allRoom = Load32(screen + 6816);
    const uint32_t used = Load32(screen + 6812);
    Store16(frame.Address(0), 0);
    // Are both known? A number with a unit, such as "3.5 MB"
    if (allRoom == kNone || used == kNone)
        return 0;
    const uint32_t hasText = Call(ctx, base, size_get_text, allRoom - used, frame.Address(0));
    if (!True(hasText))
        return 0;
    // At most 1024 letters
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Opens the page that puts a file on the internet.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B27F8, file_store_page_open, {
    const uint32_t screen = ctx.r3.u32;
    return Call(ctx, base, stored_files_list_read, screen);
})

// Tells which columns the list of a user's stored files has: 15 of them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824B2810, stored_file_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // Each column goes behind the last one, and the count is written after each: its name, its description, the name of the
    // file, its size
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kName, names::kDescription });
    // (the name of the file on the disk)
    AddColumns(columns, countAt, { menu::kFilename, menu::kSize });
    // Four pairs of a heading and a value: first the headings
    AddColumns(columns, countAt, { menu::kMetadataLine1Label, menu::kMetadataLine2Label, menu::kMetadataLine3Label,
                                   menu::kMetadataLine4Label });
    // Then the values
    AddColumns(columns, countAt, { menu::kMetadataLine1, menu::kMetadataLine2 });
    // The third and the fourth value
    AddColumns(columns, countAt, { menu::kMetadataLine3, menu::kMetadataLine4 });
    // Its kind, the kind of game, and the level
    AddColumns(columns, countAt, { menu::kType, menu::kGameEngineIndex, menu::kMapId });
    return menu::kMetadataLine3Label;
})

// Looks up a text in the list of a user's stored files.
//   In:  r3 list: the list {.., +280 536 bytes for each line, .., +81216 how many}
//        r4 line: which line
//        r5 column: which column; 0x10034 is where the file is stored
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B29C0, stored_file_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 304);
    // Is there such a line? (+81216 how many files there are)
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 81216)))
        return 0;
    // 536 bytes for each file: 280 about where it is, and then its head (256), which knows the name, the date and so on
    if (column == menu::kFilename)
    {
        const uint32_t pathText = Call(ctx, base, file_reference_get_path, line * 536 + list + 280, 13u, frame.Address(0));
        Call(ctx, base, text_widen_1024, textAt, pathText);
        return 1;
    }
    return Call(ctx, base, stored_file_head_get_text, line * 536 + list + 560, column, textAt);
})

// Makes the three pieces of text that the page that puts a file on the internet fills in: the used, the whole and the free room.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B2BA8, file_store_page_make_fill_ins, {
    constexpr uint32_t kQuotaUsedWord = 0x82051448, kQuotaTotalWord = 0x82051460, kQuotaRemainingWord = 0x8205147C,
        kFileStorePageFillFreeRoom = 0x824B2588, kFileStorePageFillUsedRoom = 0x824B3F70, kFileStorePageFillAllRoom = 0x824B3FE0;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Take memory for it; without memory it is left out
    AddFillIn(ctx, base, screen, kQuotaUsedWord, kFileStorePageFillUsedRoom);
    AddFillIn(ctx, base, screen, kQuotaTotalWord, kFileStorePageFillAllRoom);
    return AddFillIn(ctx, base, screen, kQuotaRemainingWord, kFileStorePageFillFreeRoom);
})

// Closes the page that puts a file on the internet, and stops what is still going on.
//   In:  r3 screen: the page {.., +7352 a job of the console, .., +7358 how far it is}
// (name unconfirmed)
H3_REPLACE_INT(824B2CD0, file_store_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isClosed = Call(ctx, base, screen_close_and_free, screen);
    const uint32_t jobState = SignedShort(screen + 7358);
    // 1 to 3: it waits or works
    if (!(jobState == 1 || jobState == 2 || jobState == 3))
        return isClosed;
    const uint32_t job = screen + 7352;
    Call(ctx, base, system_task_let_run_alone, job);
    return Call(ctx, base, system_task_cancel, job);
})

// Makes the list of the user's stored files that can be put on the internet.
//   In:  r3 screen: the page {.., +6820 which kind of files, +6824 the list}
// (name unconfirmed)
H3_REPLACE_INT(824B2D48, file_store_page_make_list, {
    constexpr uint32_t kStoredFileListFunctions = 0x82051880, kStoredFileListBegin = 0x82051884;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 0x13D48u);
    if (list == 0)
        return 0;
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // {.., +268 whose files, +272 which kind, +280 536 bytes for each file, .., +81216 how many, +81220 they are being looked
    // for}
    Store32(list + 272, Load32(screen + 6820));
    Store32(list, kStoredFileListFunctions);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list + 81216, 0);
    Store8(list + 81220, 0);
    Store32(list + 268, firstController);
    const uint32_t isReady = CallIndirect(ctx, base, Load32(kStoredFileListBegin), list, menu::kItem);
    // It is ready: enter it in the page
    if (True(isReady))
    {
        const uint32_t listCount = Load32(screen + 532);
        Store32(screen + 6824, list);
        Store32(((listCount + 101) << 2) + screen, list);
        Store32(screen + 532, Load32(screen + 532) + 1);
        return isReady;
    }
    // It couldn't be filled: away with it
    CallMethod(ctx, base, list, 0, 0u);
    return Call(ctx, base, menu_memory_free, list);
})

// Makes a text part for the page that puts a file on the internet; the part 624 shows a picture.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824B2E50, file_store_page_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == 624)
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

// Draws the bar that shows how much of the room for files on the internet is used.
//   In:  r3 screen: the page {.., +6812 what is used, +6816 all room}
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824B31F8, file_store_page_refresh_room, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    Call(ctx, base, widget_refresh_inside, screen, second);
    const uint32_t bar = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kProgress);
    const uint32_t used = Load32(screen + 6812);
    uint32_t lastResult = bar;
    // Not known yet, or no bar on this page
    if (used == kNone || bar == 0)
        return lastResult;
    const uint32_t allRoom = Load32(screen + 6816);
    const double nothing = Real(kZero);
    // Which part of it, 0 to 1. The original writes the limits out so that it divides three times
    double share = 0;
    if (allRoom == 0)
        share = nothing;
    else
    {
        const double shareA = Single(ToReal(used) / ToReal(allRoom));
        if (shareA > nothing)
        {
            const double one = Real(kOne);
            if (shareA < one)
            {
                const double shareB = Single(ToReal(used) / ToReal(allRoom));
                share = shareB;
                if (!(shareB > nothing))
                    share = nothing;
            }
            else
                share = one;
        }
        else
        {
            const double shareC = Single(ToReal(used) / ToReal(allRoom));
            share = shareC;
            if (!(shareC > nothing))
                share = nothing;
        }
    }
    // Make the bar as long as that
    Call(ctx, base, memory_copy, frame.Address(16), bar + 80, 112u);
    // 112 bytes from +80 on say where the bar is and how large; +60 of them is the width
    StoreFloat(frame.Address(76), Single(Real(frame.Address(76)) * share));
    // An empty bar isn't drawn at all
    Call(ctx, base, menu_part_set_settings, bar, frame.Address(16), 0u);
    const uint32_t isAnythingUsed = !(share > nothing) ? 0u : 1u;
    return Call(ctx, base, widget_set_visible, bar, isAnythingUsed);
})

// The X button on the page that puts a file on the internet asks whether to change the file's name or its description.
//   In:  r3 screen: the page {.., +9468 the lit line}
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824B35E8, file_store_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // 13: a button was pressed, 2: the X button
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kX)
    {
        const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
        if (list != 0)
        {
            const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
            if (dataLine != kNone)
            {
                Store32(screen + 9468, dataLine);
                // Take memory for it; without memory it is left out
                const uint32_t request = Call(ctx, base, menu_memory_allocate, 76u);
                if (request == 0)
                    return 1;
                // The question goes over this page
                const uint32_t above = Load32(screen + 64);
                const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
                const uint32_t window = Call(ctx, base, screen_get_window, screen);
                const uint32_t question = Call(ctx, base, question_request_construct, request, firstController, window, above,
                    questions::kFileShareUploadRename, above);
                // +48: where the light goes back to
                if (question != 0)
                {
                    Store32(question + 48, Load32(screen + 200));
                    Call(ctx, base, menu_message_post, question);
                }
                return 1;
            }
        }
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// The answer to that question: opens the console's keyboard, with the name or the description to begin with.
//   In:  r3 screen: the page {.., +6824 the list, +6828 what goes on, .., +9468 the line, +9472 the keyboard, .., +9988 the file's kind}
//        r4 event: the answer: {.., +16 controller, .., +24 0 = the name, 1 = the description, +28 which question}
//        r7 to r9: only handed on
//   Out: r3 = 1 if it was used
H3_REPLACE_INT(824B36E0, file_store_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32, seventh = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6224);
    const uint32_t question = Load32(event + 28), answerNumber = Load32(event + 24);
    constexpr uint32_t kNothingGoesOn = 0, kNameIsTyped = 2, kDescriptionIsTyped = 3;  // +6828
    const auto Keyboard = [&] { return Load32(screen + 9472); };
    // Opens the keyboard with the present text of the line and two texts that explain what to type
    const auto OpenKeyboard = [&](uint32_t textName, uint32_t titleName, uint32_t explanationName, uint32_t letters, uint32_t state) {
        // Function 12 of a list gives a text about a line, function 11 a number, and function 31 of the page one of its own texts
        if (!True(CallMethod(
                ctx, base, Load32(screen + 6824), 48, Load32(screen + 9468), textName, frame.Address(16), fifth, sixth, seventh, question)))
            return;
        if (!True(CallMethod(ctx, base, Load32(screen + 6824), 44, Load32(screen + 9468), menu::kType, frame.Address(0))))
            return;
        if (!True(CallMethod(ctx, base, screen, 124, titleName, frame.Address(2064)))
            || !True(CallMethod(ctx, base, screen, 124, explanationName, frame.Address(4112))))
            return;
        Store32(screen + 9988, Load32(frame.Address(0)));
        const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
        Store32(Keyboard() + 8, controller);
        Call(ctx, base, keyboard_task_set_text, Keyboard(), frame.Address(16));
        Call(ctx, base, keyboard_task_set_title, Keyboard(), frame.Address(2064));
        Call(ctx, base, keyboard_task_set_description, Keyboard(), frame.Address(4112));
        Store32(Keyboard() + 1680, letters);
        Store32(Keyboard() + 12, 0x4001);
        // If it can't be opened, function 7 frees it
        if (True(Call(ctx, base, shared_places_add, Keyboard())))
            Store32(screen + 6828, state);
        else
            CallMethod(ctx, base, Keyboard(), 28);
    };
    // The question whether to change the name or the description
    if (question == questions::kFileShareUploadRename && Load32(screen + 6828) == kNothingGoesOn)
    {
        Store16(frame.Address(2064), 0);
        Store16(frame.Address(4112), 0);
        Store16(frame.Address(16), 0);
        Store32(frame.Address(0), 0);
        Store32(screen + 9988, kNone);
        if (answerNumber == 0)
            OpenKeyboard(668, menu::kRenameFile, menu::kRenameFileDescription, 16, kNameIsTyped);
        else if (answerNumber == 1)
            OpenKeyboard(670, menu::kEditFileDescription, menu::kEditFileDescriptionDescription, 128, kDescriptionIsTyped);
        return 1;
    }
    if (question != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    // Another question: nowhere to save. With the first answer the player can choose where
    if (answerNumber == 0)
        Call(ctx, base, user_begin_sign_in_check, Load32(event + 16));
    return 1;
})

// The console is done with checking a file: begins to send it to the internet, or says what is wrong.
//   In:  r3 screen: the page {.., +6828 what goes on, +6832 the file, .., +7358 how far the check is, .., +9416 the results}
// (name unconfirmed)
H3_REPLACE_INT(824B3D20, file_store_page_finish, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // +6828: 1 the console's service checks whether name and description contain words that aren't allowed
    if (Load32(screen + 6828) != 1)
        return screen;
    const uint32_t waitWindow = Call(ctx, base, widget_find_child, screen, widgets::kScreen, menu::kInProgress),
                   jobState = SignedShort(screen + 7358);
    // The end of it, whatever came out: the window that says to wait closes
    const auto Finish = [&](uint32_t left) {
        if (waitWindow != 0)
            left = CallMethod(ctx, base, waitWindow, 192, 0u, 1u);
        Store32(screen + 6828, 0);
        return left;
    };
    const auto SayWhatIsWrong = [&](uint32_t alert) {
        const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
        return Finish(Call(ctx, base, player_message_show, kPlayerMessages, alert, 0u, 0u, controller, 0u, 1u));
    };
    // 4: the check is done, 5: it has failed
    if (jobState == 5)
        return SayWhatIsWrong(alerts::kOnlineFilesStringVerifyFailedVerify);
    if (jobState == 4)
    {
        // Are the name and the description allowed?
        if (Load8(screen + 9416) == 0)
            return SayWhatIsWrong(alerts::kOnlineFilesStringVerifyFailedName);
        if (Load8(screen + 9417) == 0)
            return SayWhatIsWrong(alerts::kOnlineFilesStringVerifyFailedDescription);
        // Send it: whose files, the file, what is known about it
        const uint32_t ownerEnd = Load32(screen + 6808);
        const uint64_t owner = Load64(screen + 6792), ownerRest = Load64(screen + 6800);
        Store8(frame.Address(7), 0);
        Call(ctx, base, task_list_add, vars::kFileTransfers, 1u, screen + 6832, screen + 7096, 0u, h3::native::Whole{owner},
            h3::native::Whole{ownerRest}, ownerEnd);
        CallMethod(ctx, base, screen, 192, 0u, 1u);
        // Close the page that led to this one, too
        uint32_t left = Call(ctx, base, widget_find_own_screen, screen);
        if (left != 0)
        {
            left = Call(ctx, base, widget_find_own_screen, screen);
            if (Load32(left + 64) == menu::kStartMenuHqServiceRecordFileShareChooseCategory)
                left = CallMethod(ctx, base, Call(ctx, base, widget_find_own_screen, screen), 192, 0u, 1u);
        }
        return Finish(left);
    }
    // Still going on: show a window with that, if there is none yet
    if (waitWindow != 0)
        return waitWindow;
    const uint32_t request = Call(ctx, base, menu_memory_allocate, 72u);
    if (request == 0)
        return 0;
    Call(ctx, base, wait_window_request_construct, request, 255u, 4u, menu::kPreparingToUploadTitle, menu::kPreparingToUploadMessage);
    Store32(request + 48, Load32(screen + 200));
    return Call(ctx, base, menu_message_post, request);
})

// Writes how much room the files on the internet take.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824B3F70, file_store_page_fill_used_room, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t used = Load32(screen + 6812);
    Store16(frame.Address(0), 0);
    // Not known yet. Else a number with a unit, such as "3.5 MB"
    if (used == kNone)
        return 0;
    const uint32_t hasText = Call(ctx, base, size_get_text, used, frame.Address(0));
    if (!True(hasText))
        return 0;
    // At most 1024 letters
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes how much room there is for files on the internet.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824B3FE0, file_store_page_fill_all_room, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t allRoom = Load32(screen + 6816);
    Store16(frame.Address(0), 0);
    // Not known yet. Else a number with a unit, such as "3.5 MB"
    if (allRoom == kNone)
        return 0;
    const uint32_t hasText = Call(ctx, base, size_get_text, allRoom, frame.Address(0));
    if (!True(hasText))
        return 0;
    // At most 1024 letters
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Copies a text and makes each letter one byte instead of two. Letters that don't fit become question marks.
//   In:  r3 to: where to put it, 256 letters
//        r4 from: the text
// (name unconfirmed)
H3_REPLACE_INT(824B4050, text_narrow_256, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    constexpr uint32_t kRoom = 256, kLastPlain = 127;
    for (uint32_t place = 0; place < kRoom; ++place)
    {
        // The last place is for the 0 at the end
        const uint32_t letter = Load16(from + place * 2);
        Store8(to + place, place == kRoom - 1 ? 0 : letter <= kLastPlain ? letter : '?');
        if (letter == 0)
            break;
    }
    return to;
})

// The message that opens the page with one file gives it all that is known of the file.
//   In:  r3 the message
//        r4 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B40B0, file_action_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint64_t ownerRest = Load64(message + 72);
    const uint64_t owner = Load64(message + 64);
    // Whose file it is: 20 bytes
    Store32(screen + 6808, Load32(message + 80));
    Store64(screen + 6800, ownerRest);
    Store64(screen + 6792, owner);
    // What the page is to begin with (33 bytes), and the file's own head (264)
    Call(ctx, base, memory_copy, screen + 6812, message + 84, 33u);
    return Call(ctx, base, memory_copy, screen + 6848, message + 120, 264u);
})

// Tells which columns the list of what can be done with a file has: only 668.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824B4128, file_action_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    Store32(columns, names::kName);
    Store32(countAt, Load32(countAt) + 1);
    return ctx.r3.u32;
})

// Makes the list of what can be done with a file: look at it, fetch it, delete it.
//   In:  r3 list: the list {.., +272 what is known of the file, .., +512 its kind, .., +576 it is one's own, +580 the lines, +612 how
//          many}
//        r4 name: its name
//   Out: r3 = 1 if there is something
// (name unconfirmed)
H3_REPLACE_INT(824B4148, file_action_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    constexpr uint32_t kPictureFile = 13;
    const uint32_t actions = list + 580, countAt = list + 612, fileState = Load32(list + 272), fileKind = Load32(list + 512);
    Store32(list + 4, name);
    Store32(countAt, 0);
    // Only for a file that is known (2)
    if (fileState != 2)
        return 0;
    // A picture can be looked at
    if (fileKind == kPictureFile)
        AddColumns(actions, countAt, {menu::kScreenshotsPreview});
    // Only one's own file can be deleted
    if (Load8(list + 576) != 0)
        AddColumns(actions, countAt, {menu::kRecommend, menu::kDownload, menu::kDelete});
    else
        AddColumns(actions, countAt, {menu::kDownload, menu::kRecommend});
    return 1;
})

// Gives the name of the text for a line.
//   In:  r3 list: the list {.., +580 the lines, +612 how many}
//        r4 line: which line
//        r5 column: which column; only 668
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B4270, file_action_list_get_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 612)))
        return 0;
    if (column != names::kName)
        return 0;
    // Each line is the name of a text
    Store32(nameAt, Load32(((line + 145) << 2) + list));
    return 1;
})

// Closes the page with one file, and stops all that it still does.
//   In:  r3 screen: the page {.., +7272 a job for the internet server, .., +8308 a job of the console, .., +27928 another one}
// (name unconfirmed)
H3_REPLACE_INT(824B4420, file_action_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t serverJob = Load32(screen + 7272);
    // The picture that was asked for from the server
    if (serverJob != 0)
    {
        Call(ctx, base, server_queue_remove, kWebQueue, serverJob);
        Store32(screen + 7272, 0);
        Store64(screen + 7216, 0);
        Store64(screen + 7224, 0);
        Store32(screen + 7232, kNone);
        Store32(screen + 7276, 3);
    }
    // The two jobs of the console. 1 to 3: it waits or works
    const uint32_t job = Load32(screen + 27928);
    const uint32_t jobState = SignedShort(job + 6);
    if (jobState == 1 || jobState == 2 || jobState == 3)
    {
        Call(ctx, base, system_task_let_run_alone, job);
        Call(ctx, base, system_task_cancel, Load32(screen + 27928));
    }
    const uint32_t jobStateB = SignedShort(screen + 8314);
    if (jobStateB == 1 || jobStateB == 2 || jobStateB == 3)
    {
        const uint32_t thirdJob = screen + 8308;
        Call(ctx, base, system_task_let_run_alone, thirdJob);
        Call(ctx, base, system_task_cancel, thirdJob);
    }
    return Call(ctx, base, screen_close_and_free, screen);
})

// Gets the text that recommends a file of some kind in one of the languages, from a screen.
//   In:  r3 the screen
//        r4 the language: 0 English, 1 Japanese and so on; 10 is Portuguese
//        r5 kind: the kind of file: 1 to 9 rules, 10 a map, 11 a film, 12 a part of a film, 13 a picture
//        r6 textAt: where to put the text
//   Out: r3 = what the screen's function gives, or 0
// (name unconfirmed)
H3_REPLACE_INT(824B52E0, screen_get_recommending_text, {
    // The names of the texts: recommend_game_variant_en, recommend_map_variant_en, recommend_film_en, recommend_film_clip_en and
    // recommend_screenshot_en. Those for the other languages follow; the ones for Portuguese (.._pt) were added later, somewhere else
    constexpr uint32_t kEnglish[] = { menu::kRecommendGameVariantEn, menu::kRecommendMapVariantEn, menu::kRecommendFilmEn,
        menu::kRecommendFilmClipEn, menu::kRecommendScreenshotEn };
    constexpr uint32_t kPortuguese = 0x105C1;
    const uint32_t screen = ctx.r3.u32, language = ctx.r4.u32, kind = ctx.r5.u32, textAt = ctx.r6.u32;
    if (kind < 1 || kind > 13)
        return 0;
    const uint32_t group = kind <= 9 ? 0 : kind - 9;
    uint32_t textName = kEnglish[group];
    if (language == 10)
        textName = kPortuguese + group;
    else if (language >= 1 && language <= 9)
        textName = textName + std::min(language, 8u);  // 8 and 9 are both Chinese
    return CallMethod(ctx, base, screen, 124, textName, textAt);
})

// A message gives a page a number.
//   In:  r3 the message
//        r4 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B5A88, number_message_apply_7096, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    Store32(screen + 7096, Load32(message + 60));
    return ctx.r3.u32;
})

// Writes the title that belongs to the lit line of a page.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B5A98, record_page_fill_title, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2112);
    Store16(frame.Address(0), 0);
    if (screen == 0)
        return 0;
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScreenshotsList);
    if (list == 0)
        return 0;
    // Which line has the light
    const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
    const uint32_t line = Call(ctx, base, list_widget_find_line, list, dataLine);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    if (data == 0 || line == 0)
        return 0;
    // Function 5 of the line: which line of the data it shows. Function 12 of the data gives a text: column 669, the title
    const uint32_t functions = Load32(data);
    const uint32_t dataLineAgain = CallMethod(ctx, base, line, 20);
    const uint32_t hasTitle = CallIndirect(ctx, base, Load32(functions + 48), data, dataLineAgain, 669u, frame.Address(0));
    if (!True(hasTitle))
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text that belongs to the lit line of a page.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B5B80, record_page_fill_text, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2112);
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
    // Function 5 of the line: which line of the data it shows. Function 12 of the data gives a text: column 670, the description
    const uint32_t functions = Load32(data);
    const uint32_t dataLineAgain = CallMethod(ctx, base, line, 20);
    const uint32_t hasText = CallIndirect(ctx, base, Load32(functions + 48), data, dataLineAgain, 670u, frame.Address(0));
    if (!True(hasText))
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes who has made what the lit line of a page stands for.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824B5C60, record_page_fill_second_text, {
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
    // Function 5 of the line: which line of the data it shows. Function 12 of the data gives a text: here who has made it
    const uint32_t functions = Load32(data);
    const uint32_t dataLineAgain = CallMethod(ctx, base, line, 20);
    const uint32_t hasAuthor = CallIndirect(ctx, base, Load32(functions + 48), data, dataLineAgain, menu::kAuthor, frame.Address(0));
    if (!True(hasAuthor))
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})
