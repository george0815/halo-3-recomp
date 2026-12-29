// Functions for lists that open inside of lists, for the figure of a player on a page, for the pages of the main menu, for the lists
// with players, and for the lists with difficulties and maps.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/list_columns.h"
#include "interface/menu_events.h"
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

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AEA50, path_make_full);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E5828, level_is_allowed_in_test_version);
H3_GAME_FUNCTION(821E58E8, loaded_things_list_names);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(82244198, wide_string_copy_48);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82483C40, player_figure_place_again);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(824872E0, fill_in_forget);
H3_GAME_FUNCTION(824874D8, fill_in_add);
H3_GAME_FUNCTION(82489570, widget_create);
H3_GAME_FUNCTION(82489610, menu_part_place);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(82489BF8, widget_read_layout);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B6D0, widget_find_outer_group);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248B808, menu_part_get_color);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248E160, record_44_initialize);
H3_GAME_FUNCTION(82491D68, listed_file_construct);
H3_GAME_FUNCTION(824E1668, list_widget_find_inner_list);
H3_GAME_FUNCTION(824E1958, list_widget_initialize);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2F58, list_widget_open_inner_list);
H3_GAME_FUNCTION(824E3600, list_description_initialize);
H3_GAME_FUNCTION(824E8140, player_figure_read_layout);
H3_GAME_FUNCTION(824E87A0, menu_change_message_new);
H3_GAME_FUNCTION(824E8A98, main_page_event_is_for_outer);
H3_GAME_FUNCTION(824EB608, difficulty_get_texts);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::menu_lists::AddColumns;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kEmptyText = 0x82000A74;  // an empty text
    constexpr uint32_t kMessageFunctions = 0x8204E480;  // the functions of a message for the menus
    constexpr uint32_t kListedFileFunctions = 0x82056C64;  // the functions of a file in a list
    constexpr uint32_t kUser2 = 0x83140BB8;  // the second one
    constexpr uint32_t kUserName2 = 0x83141548;  // the second user's
    constexpr uint32_t kUser3 = 0x83141588;  // the third one
    constexpr uint32_t kUserName3 = 0x83141F18;  // the third user's
    constexpr uint32_t kUser4 = 0x83141F58;  // the fourth one
    constexpr uint32_t kUserName4 = 0x831428E8;  // the fourth user's

    // For sorting: -1 if the first number is smaller, 1 if it is larger, 0 if both are the same
    uint32_t Compare(uint32_t one, uint32_t other)
    {
        return int32_t(one) < int32_t(other) ? kNone : int32_t(one) > int32_t(other) ? 1 : 0;
    }

    // An entry of the list with players, as it is sorted: {what it is, 0 for a player, .., +224 the name, .., +256 the team, .., +300 the skill, +304
    // a second number of that kind, +308 and +312 two numbers from the session's list, .., +320 the console (64 bits), +328 the own team, ..,
    // +344 (byte) it is this user, +345 (byte) there are teams, .., +352 and +356 the best skill and second number at the same console}
    namespace player_entry
    {
        constexpr uint32_t kPlayer = 0;  // what it is
        constexpr uint32_t kName = 224, kNameLetters = 16, kTeam = 256, kSkill = 300, kSecondSkill = 304, kNumber = 308, kFirstNumber = 312;
        constexpr uint32_t kConsole = 320, kOwnTeam = 328, kIsThisUser = 344, kHasTeams = 345, kBestSkill = 352, kBestSecondSkill = 356;
    }
}

// Gives the number at +1904 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824EB750, record_get_1904_eb750, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 1904);
})

// Gives the number at +32484 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824EBF60, record_get_32484_ebf60, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 32484);
})

// Finds the smallest rectangle around all that lies in the lines of a list.
//   In:  r3 list: the list on the screen
//        r4 boundsAt: where to write it: {left, +4 right, +8 top, +12 bottom}
// (name unconfirmed)
H3_REPLACE_INT(824E31E0, list_widget_get_bounds, {
    const uint32_t list = ctx.r3.u32, boundsAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Store32(boundsAt, 0);
    Store32(boundsAt + 4, 0);
    Store32(boundsAt + 8, 0);
    Store32(boundsAt + 12, 0);
    // Widgets hang in a tree: +28 is the first child, +40 the next one beside it
    const uint32_t firstLine = Call(ctx, base, triple_value_get, list + 28);
    if (firstLine == 0)
        return 0;
    // Each line
    for (uint32_t line = firstLine; line != 0; line = Call(ctx, base, triple_value_get, line + 40))
    {
        // Kind 5 is a line of a list
        if (Load32(line + 8) != 5)
            continue;
        const uint32_t firstPart = Call(ctx, base, triple_value_get, line + 28);
        if (firstPart == 0)
            continue;
        // Each part in it
        for (uint32_t part = firstPart; part != 0; part = Call(ctx, base, triple_value_get, part + 40))
        {
            CallMethod(ctx, base, part, 44, frame.Address(0));
            // Make the rectangle larger where the part sticks out of it
            const double left = Real(boundsAt);
            const double partLeft = Real(frame.Address(0));
            double newLeft = partLeft;
            if (!(left > partLeft))
                newLeft = left;
            StoreFloat(boundsAt, newLeft);
            const double right = Real(boundsAt + 4);
            const double partRight = Real(frame.Address(4));
            double newRight = partRight;
            if (right > partRight)
                newRight = right;
            StoreFloat(boundsAt + 4, newRight);
            const double top = Real(boundsAt + 8);
            const double partTop = Real(frame.Address(8));
            double newTop = partTop;
            if (!(top > partTop))
                newTop = top;
            StoreFloat(boundsAt + 8, newTop);
            const double bottom = Real(boundsAt + 12);
            const double partBottom = Real(frame.Address(12));
            double newBottom = bottom;
            if (!(bottom > partBottom))
                newBottom = partBottom;
            StoreFloat(boundsAt + 12, newBottom);
        }
    }
    return ctx.r3.u32;
})

// Looks for the line on the screen that shows a given line of the data.
//   In:  r3 list: the list on the screen
//        r4 dataLine: which line of the data
//   Out: r3 = the line's part, or 0
// (name unconfirmed)
H3_REPLACE_INT(824E32E0, list_widget_find_line, {
    const uint32_t list = ctx.r3.u32, dataLine = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (dataLine == kNone)
        return 0;
    // Go through all parts of the kind 5, the lines
    const uint32_t childByType = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine);
    if (childByType == 0)
        return 0;
    for (uint32_t answer = childByType; answer != 0; answer = Call(ctx, base, widget_get_next_line, answer, 1u))
    {
        // Function 20 tells which line of the data it shows; the list may have been moved up or down
        const uint32_t shownLine = CallMethod(ctx, base, answer, 20);
        if (shownLine == dataLine)
            return answer;
    }
    return 0;
})

// Empties the description of a list in a menu.
//   In:  r3 the description, 128 bytes: {+0 the mark lst3, .., +12 its tag, +16 .., .., +76, +108, +124 tags}
// (name unconfirmed)
H3_REPLACE_INT(824E3600, list_description_initialize, {
    constexpr uint32_t kNoText = 0x820009C0;
    const uint32_t description = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(description, 0);
    Store32(description + 4, 0);
    Store32(description + 8, 0);
    Store32(description + 12, 0);
    // The part that all widgets have: 44 bytes
    Call(ctx, base, record_44_initialize, description + 16);
    // Then what only lists have
    Store32(description + 60, 0);
    Store32(description + 64, 0);
    Store32(description + 68, 0);
    Store32(description + 72, 0);
    Store32(description + 76, 0);
    Store32(description + 80, 0);
    Store32(description + 84, 0);
    Store32(description + 88, 0);
    Store32(description + 92, 0);
    Store32(description + 96, 0);
    Store32(description + 100, 0);
    Store32(description + 104, 0);
    Store32(description + 108, 0);
    Store32(description + 112, 0);
    Store32(description + 116, 0);
    Store32(description + 120, 0);
    Store32(description + 124, 0);
    // No tags yet: for the list itself, and for the two kinds of lines at +108 and +124
    Store32(description + 76, kNone);
    Store32(description + 84, 0);
    Store32(description + 88, 0);
    Store32(description + 108, kNone);
    Store32(description + 124, kNone);
    // "lst3": what this description is about
    Store32(description, 0x6C737433);
    Store32(description + 4, kNoText);
    Store32(description + 8, 0);
    Store32(description + 12, kNone);
    return description;
})

// Makes the 23 pieces of text known that all menus can fill in, such as the names of the users.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824E36E0, user_name_fill_ins_add, {
    GuestFrame frame(ctx, base, 16);
    // Tags like in a web page, which change how the text looks. kNone: they belong to no certain screen
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagComment, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagBreak, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagParagraph, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagParagraphEnd, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagDivision, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagDivisionEnd, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagFont, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagFontEnd, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagColor, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kTextTagColorEnd, kNone);
    // The version of the program
    Call(ctx, base, fill_in_add, kFillInCount, kFillInBuildNumber, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInVersionNumber, kNone);
    // The names of the four users at this console
    Call(ctx, base, fill_in_add, kFillInCount, kFillInGamertag0, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInGamertag1, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInGamertag2, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInGamertag3, kNone);
    // The date and the time
    Call(ctx, base, fill_in_add, kFillInCount, kFillInDayOfWeek, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInDay, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInMonthName, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInMonth, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInYear, kNone);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInTimeWithSeconds, kNone);
    return Call(ctx, base, fill_in_add, kFillInCount, kFillInTime, kNone);
})

// Takes the 23 pieces of text away that all menus can fill in.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824E38D8, user_name_fill_ins_forget, {
    GuestFrame frame(ctx, base, 16);
    // The tags that change how the text looks
    Call(ctx, base, fill_in_forget, kTextTagComment, kNone);
    Call(ctx, base, fill_in_forget, kTextTagBreak, kNone);
    Call(ctx, base, fill_in_forget, kTextTagParagraph, kNone);
    Call(ctx, base, fill_in_forget, kTextTagParagraphEnd, kNone);
    Call(ctx, base, fill_in_forget, kTextTagDivision, kNone);
    Call(ctx, base, fill_in_forget, kTextTagDivisionEnd, kNone);
    Call(ctx, base, fill_in_forget, kTextTagFont, kNone);
    Call(ctx, base, fill_in_forget, kTextTagFontEnd, kNone);
    Call(ctx, base, fill_in_forget, kTextTagColor, kNone);
    Call(ctx, base, fill_in_forget, kTextTagColorEnd, kNone);
    // The version of the program
    Call(ctx, base, fill_in_forget, kFillInBuildNumber, kNone);
    Call(ctx, base, fill_in_forget, kFillInVersionNumber, kNone);
    // The names of the four users, the date and the time
    Call(ctx, base, fill_in_forget, kFillInGamertag0, kNone);
    Call(ctx, base, fill_in_forget, kFillInGamertag1, kNone);
    Call(ctx, base, fill_in_forget, kFillInGamertag2, kNone);
    Call(ctx, base, fill_in_forget, kFillInGamertag3, kNone);
    Call(ctx, base, fill_in_forget, kFillInDayOfWeek, kNone);
    Call(ctx, base, fill_in_forget, kFillInDay, kNone);
    Call(ctx, base, fill_in_forget, kFillInMonthName, kNone);
    Call(ctx, base, fill_in_forget, kFillInMonth, kNone);
    Call(ctx, base, fill_in_forget, kFillInYear, kNone);
    Call(ctx, base, fill_in_forget, kFillInTimeWithSeconds, kNone);
    Call(ctx, base, fill_in_forget, kFillInTime, kNone);
    return kFillInTime;
})

// Writes an empty text.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824E3A10, fill_in_empty, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, wide_text_print, text, size, kEmptyText);
    return 1;
})

// Writes the name of the first user.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E3A48, fill_in_user_name_1, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Does the first user play at this console now?
    const uint32_t isPresent = Call(ctx, base, user_is_present, kConsoleUsers);
    if (True(isPresent))
    {
        // Their gamertag
        Call(ctx, base, ustrncpy, text, kUserName, size);
        return 1;
    }
    return 0;
})

// Writes the name of the second user.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E3AA8, fill_in_user_name_2, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Does the second user play at this console now?
    const uint32_t isPresent = Call(ctx, base, user_is_present, kUser2);
    if (True(isPresent))
    {
        // Their gamertag
        Call(ctx, base, ustrncpy, text, kUserName2, size);
        return 1;
    }
    return 0;
})

// Writes the name of the third user.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E3B08, fill_in_user_name_3, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Does the third user play at this console now?
    const uint32_t isPresent = Call(ctx, base, user_is_present, kUser3);
    if (True(isPresent))
    {
        // Their gamertag
        Call(ctx, base, ustrncpy, text, kUserName3, size);
        return 1;
    }
    return 0;
})

// Writes the name of the fourth user.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E3B68, fill_in_user_name_4, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Does the fourth user play at this console now?
    const uint32_t isPresent = Call(ctx, base, user_is_present, kUser4);
    if (True(isPresent))
    {
        // Their gamertag
        Call(ctx, base, ustrncpy, text, kUserName4, size);
        return 1;
    }
    return 0;
})

// Calls function 72 of the screen that a line lies in.
//   In:  r3 line: the line's part
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824E7910, button_widget_call_screen_72, {
    const uint32_t line = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t textChild = Call(ctx, base, widget_find_own_screen, line);
    return CallMethod(ctx, base, textChild, 72, second);
})

// Calls function 76 of the screen that a line lies in.
//   In:  r3 line: the line's part
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824E7950, button_widget_call_screen_76, {
    const uint32_t line = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t textChild = Call(ctx, base, widget_find_own_screen, line);
    return CallMethod(ctx, base, textChild, 76, second);
})

// Calls function 88 of the screen that a line lies in.
//   In:  r3 line: the line's part
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824E79D0, button_widget_call_screen_88, {
    const uint32_t line = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t textChild = Call(ctx, base, widget_find_own_screen, line);
    return CallMethod(ctx, base, textChild, 88, second);
})

// Closes the inner list that a line lies in, and lets the lines around it come back.
//   In:  r3 line: the line's part
//   Out: r3 = 1 if it lay in one
// (name unconfirmed)
H3_REPLACE_INT(824E7B70, button_widget_close_inner_list, {
    const uint32_t line = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t innerList = Call(ctx, base, widget_find_own_list, line);
    // +316: is this list an inner one?
    if (innerList == 0 || Load8(innerList + 316) == 0)
        return 0;
    const uint32_t outerList = Call(ctx, base, widget_find_own_list, innerList);
    // The list around it comes back: 24 the line that it belongs to, 25 the others
    Call(ctx, base, widget_start_animation, outerList, 24u, kNone, 0u);
    const uint32_t firstLine = Call(ctx, base, triple_value_get, outerList + 28);
    if (firstLine != 0)
    {
        uint32_t outerLine = firstLine;
        do
        {
            Call(ctx, base, widget_start_animation, outerLine, ((Load32(outerList + 312) - outerLine) != 0 ? 1u : 0u) + 24, kNone, 1u);
            outerLine = Call(ctx, base, triple_value_get, outerLine + 40);
        } while (outerLine != 0);
    }
    // 27: the inner list goes away
    Call(ctx, base, widget_start_animation, innerList, 27u, kNone, 1u);
    return 1;
})

// Opens the inner list that belongs to a line, if it has one.
//   In:  r3 line: the line's part
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E7C38, button_widget_open_inner_list, {
    const uint32_t line = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    // Which line of the data does it show?
    const uint32_t dataLine = CallMethod(ctx, base, line, 20);
    const uint32_t list = Call(ctx, base, widget_find_own_list, line);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    uint32_t isDescribed = 0;
    if (data != 0)
    {
        // Function 88 of the data tells the name of the inner list that belongs to this line
        const uint32_t hasInnerList = CallMethod(ctx, base, data, 88, dataLine, frame.Address(0));
        if (True(hasInnerList))
        {
            uint32_t screenPart = 0;
            if (list != 0)
                screenPart = Call(ctx, base, widget_find_outer_group, list);
            Call(ctx, base, list_description_initialize, frame.Address(16));
            // Have the designers described an inner list with this name?
            if (screenPart != 0)
            {
                const uint32_t innerList = Call(ctx, base, list_widget_find_inner_list, screenPart, Load32(frame.Address(0)),
                    frame.Address(16));
                if (True(innerList))
                    isDescribed = 1;
            }
        }
    }
    // Then open it
    if (!True(isDescribed))
        return 0;
    const uint32_t list2 = Call(ctx, base, widget_find_own_list, line);
    if (list2 == 0)
        return 0;
    const uint32_t listName = Load32(frame.Address(0));
    const uint32_t list3 = Call(ctx, base, widget_find_own_list, line);
    return Call(ctx, base, list_widget_open_inner_list, list3, listName, kNone, 1u);
})

// Makes a part of a menu that shows the figure of a player in armor.
//   In:  r3 widget: the part {.., +200 .., .., +372 how the player looks, 30 bytes, .., +404 the turn, +408, +412}
// (name unconfirmed)
H3_REPLACE_INT(824E7D38, player_figure_construct, {
    constexpr uint32_t kFigureFunctions = 0x82056368;
    const uint32_t widget = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The ordinary parts of a widget first.
    Call(ctx, base, widget_create, widget, 2u);
    Store32(widget, kFigureFunctions);
    const double nothing = Real(kZero);
    // +200 the usual description of 52 bytes, still empty
    Store32(widget + 200, 0);
    Store32(widget + 204, 0);
    Store32(widget + 208, 0);
    Store32(widget + 212, 0);
    Store32(widget + 216, 0);
    Store32(widget + 220, 0);
    Store32(widget + 224, 0);
    Store32(widget + 228, 0);
    StoreFloat(widget + 228, nothing);
    Store32(widget + 248, kNone);
    StoreFloat(widget + 224, nothing);
    StoreFloat(widget + 220, nothing);
    StoreFloat(widget + 216, nothing);
    // +252 two places for the camera, 60 bytes each: the name, 8 numbers, and two curves at +36 and +48
    Store32(widget + 288, 0);
    StoreFloat(widget + 256, nothing);
    Store32(widget + 292, 0);
    StoreFloat(widget + 260, nothing);
    Store32(widget + 300, 0);
    StoreFloat(widget + 264, nothing);
    Store32(widget + 304, 0);
    StoreFloat(widget + 268, nothing);
    Store32(widget + 348, 0);
    StoreFloat(widget + 272, nothing);
    Store32(widget + 352, 0);
    StoreFloat(widget + 276, nothing);
    Store32(widget + 360, 0);
    StoreFloat(widget + 280, nothing);
    Store32(widget + 364, 0);
    StoreFloat(widget + 284, nothing);
    StoreFloat(widget + 316, nothing);
    StoreFloat(widget + 320, nothing);
    StoreFloat(widget + 324, nothing);
    StoreFloat(widget + 328, nothing);
    StoreFloat(widget + 332, nothing);
    StoreFloat(widget + 336, nothing);
    StoreFloat(widget + 340, nothing);
    StoreFloat(widget + 344, nothing);
    // No armor and no colors yet.
    Call(ctx, base, memory_fill, widget + 372, 0u, 30u);
    StoreFloat(widget + 408, nothing);
    StoreFloat(widget + 412, nothing);
    Store32(widget + 404, kNone);
    // (The places are cleared once more)
    Call(ctx, base, memory_fill, widget + 252, 0u, 120u);
    return widget;
})

// Gives the figure of a player what the designers have described for it, and its place; it is drawn once more then.
//   In:  r3 widget: the part {.., +64 its name, .., +204}
//        r4 the description: {.., +12 its tag, +16 what differs from it}
// (name unconfirmed)
H3_REPLACE_INT(824E7E60, player_figure_apply_description, {
    const uint32_t widget = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (description != 0)
    {
        const uint32_t figureTag = Load32(description + 12);
        uint32_t hasTag = 0;
        // First all from the tag, then only what this page wants to have otherwise
        if (figureTag != kNone)
        {
            Call(ctx, base, player_figure_read_layout, widget, TagData(figureTag), 0u);
            hasTag = 1;
        }
        Call(ctx, base, player_figure_read_layout, widget, description + 16, hasTag);
    }
    // Its name comes from the description. Then find its place again, and take a new picture of the figure
    Store32(widget + 64, Load32(widget + 204));
    const uint32_t placed = Call(ctx, base, menu_part_place, widget);
    Store8(TlsSlot(ctx, tls::kTextureCamera), 1);
    return placed;
})

// Dresses the figure of a player; only something new has to be loaded.
//   In:  r3 widget: the part {.., +372 how the player looks, 30 bytes, .., +404 the turn}
//        r4 look: how the player looks, 30 bytes
//        r5 the turn
// (name unconfirmed)
H3_REPLACE_INT(824E80B8, player_figure_set_look, {
    const uint32_t widget = ctx.r3.u32, look = ctx.r4.u32, turn = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t newByte = look;
    const uint32_t currentLook = widget + 372;
    uint32_t oldByte = currentLook;
    uint32_t difference = 0;
    // Compare the 30 bytes of the look
    do
    {
        difference = uint32_t(Load8(oldByte)) - uint32_t(Load8(newByte));
        newByte = newByte + 1;
        oldByte = oldByte + 1;
    } while (difference == 0 && oldByte != (widget + 402));
    uint32_t answer = currentLook;
    // Something is new: note it, and load what it needs
    if (difference == 0 && Load32(widget + 404) == turn)
        return answer;
    Call(ctx, base, memory_copy, currentLook, look, 30u);
    Store32(widget + 404, turn);
    return Call(ctx, base, player_figure_place_again, look);
})

// Takes the layout of the figure and its places for the camera from the designers' description.
//   In:  r3 widget: the part {.., +252 the places for the camera, 60 bytes each}
//        r4 layout: the description {.., +44 how many places, +48 the places, 60 bytes each}
//        r5 onlyChanges: 1 if only what differs is in it
// (name unconfirmed)
H3_REPLACE_INT(824E8140, player_figure_read_layout, {
    const uint32_t widget = ctx.r3.u32, layout = ctx.r4.u32, onlyChanges = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Its color comes from the part around it
    const uint32_t outer = Call(ctx, base, triple_value_get, widget + 16);
    Call(ctx, base, menu_part_get_color, outer, frame.Address(0));
    const uint32_t isRead = Call(ctx, base, widget_read_layout, Load32(widget + 8), layout, widget + 200, frame.Address(0), onlyChanges);
    // No places for the camera?
    if (int32_t(Load32(layout + 44)) <= 0)
        return isRead;
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(layout + 44)); ++index)
    {
        const uint32_t placeAt = widget + 256 + index * 60;
        const uint32_t places = Load32(layout + 48);
        const uint32_t place = places + (0xFFFFFF00 - widget);
        // (Worked out from the address in the widget: the same place in the description)
        const uint32_t from = place + placeAt;
        // {the name, +4 how wide it sees, +8 and +12 how far away, first and at last, +16 the step, +20 and +24 how high,
        // +28 the step, +32 how fast it turns, +36 and +48 the curves for these movements}
        Store32(placeAt - 4, Load32(from));
        StoreFloat(placeAt, Real(from + 4));
        StoreFloat(placeAt + 4, Real(from + 8));
        StoreFloat(placeAt + 8, Real(from + 12));
        StoreFloat(placeAt + 12, Real(from + 16));
        StoreFloat(placeAt + 16, Real(from + 20));
        StoreFloat(placeAt + 20, Real(from + 24));
        StoreFloat(placeAt + 24, Real(from + 28));
        StoreFloat(placeAt + 28, Real(from + 32));
        // Only if there are curves
        if (int32_t(Load32(from + 36)) > 0)
            Store32(placeAt + 32, Load32(from + 40));
        if (int32_t(Load32(from + 48)) > 0)
            Store32(placeAt + 44, Load32(from + 52));
    }
    return isRead;
})

// Gives the place for the camera that fits the player's kind.
//   In:  r3 widget: the part {.., +252 the places, 60 bytes each, .., +376 the kind: 0, 1}
//   Out: r3 = its address
// (name unconfirmed)
H3_REPLACE_INT(824E8238, player_figure_get_camera, {
    const uint32_t widget = ctx.r3.u32;
    const uint32_t species = Load8(widget + 376);
    // Elites are larger, so their picture is taken from another place. The places have names: for the Spartan, for the Elite
    uint32_t placeName = 0;
    if (Signed8(species) < 1)
        placeName = names::kMasterchief;
    else if (Signed8(species) == 1)
        placeName = names::kDervish;
    else
        placeName = Load32(widget + 64);
    const uint32_t places = widget + 252;
    uint32_t placeAt = places;
    uint32_t index = 0;
    uint32_t answer = places;
    while (true)
    {
        // Look for this name among the two
        if (Load32(placeAt) != placeName)
        {
            const uint32_t nextIndex = index + 1;
            if (nextIndex >= 2)
                break;
            placeAt = placeAt + 60;
            index = nextIndex;
            continue;
        }
        const uint32_t placeBytes = index * 60;
        const uint32_t placeEntry = placeBytes + widget;
        const uint32_t cameraPlace = placeEntry + 252;
        // (Never happens. Without a fitting name it is the first place)
        if (cameraPlace == 0)
            return answer;
        return cameraPlace;
    }
    return answer;
})

// Makes the message that changes the page of the main menu.
//   In:  r3 message: the message {.., +4 when, +8 5, +12 0x10081, +16 controller, +20 place, +24 what to do, +28 -1}
//        r4 the what to do: 0 = one page back, 2 = close all
//        r5 controller: the user
//        r6 place: where on the screen
// (name unconfirmed)
H3_REPLACE_INT(824E87A0, menu_change_message_new, {
    const uint32_t message = ctx.r3.u32, whatToDo = ctx.r4.u32, controller = ctx.r5.u32, place = ctx.r6.u32;
    // The two ways differ only in the time
    Store32(message, kMessageFunctions);
    // Does the game's clock run already? Then note the time
    if (!(TlsSlot(ctx, kGameTime) == 0 || Load8(TlsSlot(ctx, kGameTime)) == 0))
    {
        Store32(message + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
        Store32(message + 16, controller);
        Store32(message + 20, place);
        Store32(message + 24, whatToDo);
        Store32(message, kMessageFunctions);
        Store32(message + 8, 5);
        Store32(message + 12, menu::kStartMenu);
        Store32(message + 28, kNone);
        return ctx.r3.u32;
    }
    // No clock yet
    Store32(message + 4, 0);
    Store32(message + 16, controller);
    Store32(message + 20, place);
    Store32(message + 24, whatToDo);
    Store32(message, kMessageFunctions);
    Store32(message + 8, 5);
    Store32(message + 12, menu::kStartMenu);
    Store32(message + 28, kNone);
    return ctx.r3.u32;
})

// Keeps a page of the main menu up to date: the part that belongs to the lit line, and the help text.
//   In:  r3 the page {.., +228 the help text, .., +324 its usual name, .., +6916 its name while an inner list is open, or -1}
//        r4 time: the time of the menus
//   Out: r3 = what screen_update_and_check_user answers
// (name unconfirmed)
H3_REPLACE_INT(824E8828, main_page_update, {
    constexpr uint32_t kHelpText = 228, kUsualHelp = 324, kHelpInInnerList = 6916, kOpenLine = 312, kName = 64;
    constexpr uint32_t kIsLit = 60, kGetName = 52;                 // functions of a list and of its data
    constexpr uint32_t kShownGroup = 0, kShownHelp = 1;            // two parts of a page that can be exchanged for others
    const uint32_t page = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Is the list at the side in use? Then its data tell which part of the page belongs to the lit line
    const uint32_t sidebar = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kSidebar);
    if (sidebar != 0 && True(CallMethod(ctx, base, sidebar, kIsLit)))
    {
        const uint32_t groupAt = frame.Address(0), data = Call(ctx, base, list_widget_get_data, sidebar);
        Store32(groupAt, kNone);
        if (data != 0 && True(CallMethod(ctx, base, data, kGetName, Call(ctx, base, menu_list_get_data_line, sidebar), menu::kDisplayGroup, groupAt)))
            Call(ctx, base, screen_change_shown_part, page, kShownGroup, Load32(groupAt));
    }
    // The page can have another help text while the inner list of a line is open
    if (Load32(page + kHelpInInnerList) != kNone)
    {
        const uint32_t helpText = Load32(page + kHelpText);
        bool isOpen = false;
        uint32_t group = Call(ctx, base, widget_find_child_by_type, page, widgets::kGroup);
        while (group != 0 && !isOpen)
        {
            uint32_t list = Call(ctx, base, widget_find_child_by_type, group, widgets::kList);
            while (list != 0 && Load32(list + kOpenLine) == 0)
                list = Call(ctx, base, widget_find_child_by_type_second_list, list, widgets::kList);
            isOpen = list != 0;
            group = Call(ctx, base, widget_find_child_by_type_second_list, group, widgets::kGroup);
        }
        // Change the help text only if it is another one than now
        const uint32_t help = Load32(page + (isOpen ? kHelpInInnerList : kUsualHelp));
        if (helpText != 0 && Load32(helpText + kName) != help)
            Call(ctx, base, screen_change_shown_part, page, kShownHelp, help);
    }
    return Call(ctx, base, screen_update_and_check_user, page, time);
})

// Goes back to the page of the main menu from before.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824E89B8, main_page_go_back, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Take memory for it; without memory it is left out
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 32u);
    if (message == 0)
        return 0;
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t window = Call(ctx, base, screen_get_window, screen);
    Call(ctx, base, menu_change_message_new, message, 0u, firstController, window);
    return Call(ctx, base, menu_message_post, message);
})

// Closes all pages of the main menu.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824E8A28, main_page_close_all, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Take memory for it; without memory it is left out
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 32u);
    if (message == 0)
        return 0;
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t window = Call(ctx, base, screen_get_window, screen);
    Call(ctx, base, menu_change_message_new, message, 2u, firstController, window);
    return Call(ctx, base, menu_message_post, message);
})

// Tells whether an event belongs to the page around this one, such as B or a step to the side.
//   In:  r3 the page {.., +216 the lit line, .., +220 (byte) nothing can be lit}
//        r4 the event, see interface/menu_events.h
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(824E8A98, main_page_event_is_for_outer, {
    constexpr uint32_t kLitLine = 216, kNothingCanBeLit = 220, kKind = 8, kName = 64;
    constexpr uint32_t kSideIsOpen = 6912, kSidePart = 6980, kCanBeLit = 200;  // in the page around it; a function of its parts
    const uint32_t page = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kStart)
        return 1;
    // Everything else only if a line of certain lists is lit: the others have nothing beside them
    const uint32_t outerPage = Call(ctx, base, widget_find_own_screen, page), line = Load8(page + kNothingCanBeLit) != 0
        ? 0 : Load32(page + kLitLine);
    if (outerPage == 0 || line == 0 || Load32(line + kKind) != widgets::kLine || Call(ctx, base, widget_find_own_list, line) == 0)
        return 0;
    const uint32_t list = Load32(Call(ctx, base, widget_find_own_list, line) + kName);
    if (list != menu::kSidebar && list != menu::kForegroundEmblem && list != menu::kBackgroundEmblem)
        return 0;
    // Left and right: if the page around it has something at its side that can be lit
    const uint32_t input = Load32(event + menu_events::kInput), button = Load32(event + menu_events::kButton),
        partName = Load32(outerPage + kSidePart);
    const uint32_t part = partName != kNone ? Call(ctx, base, widget_find_child, outerPage, widgets::kScreen, partName) : 0;
    const bool goesToTheSide = part != 0 && True(CallMethod(ctx, base, part, kCanBeLit)) && Load32(outerPage + kSideIsOpen) == 1
        && (input == menu_events::kLeft || input == menu_events::kRight);
    return goesToTheSide || button == menu_events::kStart || button == menu_events::kB ? 1 : 0;
})

// Something happened on a page of the main menu: hands it to the page around it, if it is meant for that.
//   In:  r3 screen: the page
//        r4 event: what happened
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824E8E40, main_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isForOuter = Call(ctx, base, main_page_event_is_for_outer, screen, event);
    uint32_t answer = 0;
    if (True(isForOuter))
    {
        const uint32_t outerPage = Call(ctx, base, widget_find_own_screen, screen);
        if (outerPage != 0)
        {
            const uint32_t outerPage2 = Call(ctx, base, widget_find_own_screen, screen);
            // Function 172 of that page uses the event, or says that it doesn't want it
            if (outerPage2 != screen)
            {
                const uint32_t outerPage3 = Call(ctx, base, widget_find_own_screen, screen);
                answer = CallMethod(ctx, base, outerPage3, 172, event);
            }
        }
    }
    // Nobody has used it: the usual way
    if (!True(answer))
        return Call(ctx, base, screen_press_button, screen, event);
    return answer;
})

// Tells whether a screen is one of the pages of the main menu.
//   In:  r3 screen: the screen {.., +64 its name}
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(824E8ED8, screen_is_main_page, {
    const uint32_t screen = ctx.r3.u32;
    if (screen == 0)
        return 0;
    const uint32_t screenName = Load32(screen + 64);
    // All their names lie close together in the game's list of names
    const uint32_t place = screenName - menu::kStartMenuHq;
    if (place <= 22)
    {
        // It must be one of these 18, since there are other names in between
        return screenName == menu::kStartMenuHq || screenName == menu::kStartMenuHqServiceRecord
            || screenName == menu::kStartMenuHqServiceRecordFileShare || screenName == menu::kStartMenuHqServiceRecordFileShareBungie
            || screenName == menu::kStartMenuHqScreenshots || screenName == menu::kStartMenuHqTransfers
            || screenName == menu::kStartMenuSettings || screenName == menu::kStartMenuSettingsControls
            || screenName == menu::kStartMenuSettingsControlsButton || screenName == menu::kStartMenuSettingsControlsThumbstick
            || screenName == menu::kStartMenuSettingsAppearance || screenName == menu::kStartMenuSettingsAppearanceModel
            || screenName == menu::kStartMenuSettingsAppearanceEmblem || screenName == menu::kStartMenuSettingsAppearanceColors
            || screenName == menu::kStartMenuSettingsVoice || screenName == menu::kStartMenuSettingsCamera
            || screenName == menu::kStartMenuSettingsFilmAutosave || screenName == menu::kStartMenuSettingsDisplay ? 1 : 0;
    }
    return 0;
})

// Makes a list with players: room for sixteen.
//   In:  r3 list: the list {.., +280 the players, 360 bytes each, .., +6040 how many, +6044 the user, +6048}
//        r4 controller: the user
// (name unconfirmed)
H3_REPLACE_INT(824E8F78, player_list_construct, {
    constexpr uint32_t kListFunctions = 0x820563F0;
    const uint32_t list = ctx.r3.u32, controller = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list, kListFunctions);
    Store32(list + 268, 0);
    Store32(list + 272, 0);
    uint32_t left = 15;
    uint32_t entryAt = list + 536;
    // The 16 entries: {the kind, +4 which player, +8 their id, .., +24 what is known about them, 272 bytes, ..}
    do
    {
        // Begin with everything 0
        Call(ctx, base, memory_fill, entryAt - 232, 0u, 200u);
        Call(ctx, base, memory_fill, entryAt - 32, 0u, 72u);
        Store32(entryAt + 4, kNone);
        Store32(entryAt, kNone);
        left = left - 1;
        entryAt = entryAt + 360;
    } while (int32_t(left) >= 0);
    // Nobody in it yet
    Store32(list + 6040, 0);
    Store32(list + 6044, controller);
    Store8(list + 6048, 0);
    Call(ctx, base, memory_fill, list + 280, 0u, 5760u);
    return list;
})

// Tells which columns the list with players has: sixteen of them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E9160, player_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { menu::kPlayerRowType });
    // Which player it is, their team and the color of their armor
    AddColumns(columns, countAt, { menu::kPlayerIndex, names::kTeam, menu::kBaseColor });
    // At which controller, and whether they talk
    AddColumns(columns, countAt, { menu::kControllerIndex, menu::kVoiceOutput });
    // The picture of the button X, and the name
    AddColumns(columns, countAt, { menu::kButtonX, names::kPlayerName, menu::kServiceTag });
    // Lines without a player: "press A to join", "looking for a player", "player found"
    AddColumns(columns, countAt, { names::kPressAToJoin, menu::kLookingForPlayer, menu::kPlayerFound });
    // How good and how experienced they are
    AddColumns(columns, countAt, { menu::kExperience, menu::kSkillLevel });
    // How long the bar beside those is who came together
    AddColumns(columns, countAt, { menu::kPartyBarLength, menu::kSpecialStatus });
    return menu::kButtonX;
})

// Gives the player in a line.
//   In:  r3 list: the list {.., +280 the players, 360 bytes each, .., +6040 how many}
//        r4 line: which line
//        r5 playerAt: where to put it, 8 bytes
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E9328, player_list_get_player, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, playerAt = ctx.r5.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 6040)))
        return 0;
    const uint32_t offset = line * 360;
    const uint32_t entry = offset + list;
    // (The numbers count from the list's beginning.) Is anything known about this player?
    if (Load8(entry + 296) == 0)
        return 0;
    CopyBytes(playerAt, entry + 288, 8);
    return 1;
})

// Compares two entries of the list with players, for sorting them during a match over the network: this user first, then the own team, then
// the others.
//   In:  r3 the one, see player_entry
//        r4 the other
//   Out: r3 = below 0 if the first one comes first, above 0 if the second one
// (name unconfirmed)
H3_REPLACE_INT(824EA3D0, player_list_compare_own_team_first, {
    namespace entry = player_entry;
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    // Players come before all other lines, and those aren't sorted
    if (const uint32_t order = Compare(Load32(first), Load32(second)); order != 0)
        return order;
    if (Load32(first) != entry::kPlayer)
        return 0;
    if (Load8(second + entry::kIsThisUser) != 0)
        return 1;
    if (Load8(first + entry::kIsThisUser) != 0)
        return kNone;
    if (Load8(first + entry::kHasTeams) != 0)
    {
        // The own team first, then the others by their numbers
        const auto IsInOwnTeam = [](uint32_t player) { return Load32(player + entry::kTeam) == Load32(player + entry::kOwnTeam) ? 1u : 0u; };
        if (const uint32_t order = Compare(IsInOwnTeam(second), IsInOwnTeam(first)); order != 0)
            return order;
        if (const uint32_t order = Compare(Load32(first + entry::kTeam), Load32(second + entry::kTeam)); order != 0)
            return order;
    }
    // Then by two numbers whose meaning isn't known: of the one the smaller comes first, of the other the larger
    if (const uint32_t order = Compare(Load32(first + entry::kFirstNumber), Load32(second + entry::kFirstNumber)); order != 0)
        return order;
    if (const uint32_t order = Compare(Load32(second + entry::kNumber), Load32(first + entry::kNumber)); order != 0)
        return order;
    return Call(ctx, base, game_wcsncmp, first + entry::kName, second + entry::kName, entry::kNameLetters);
})

// Compares two entries of the list with players, for sorting them in the lobby: by team, then the best players first. Those who play at one
// console stay together, so the best one of each console counts first.
//   In:  r3 the one, see player_entry
//        r4 the other
//   Out: r3 = below 0 if the first one comes first, above 0 if the second one
// (name unconfirmed)
H3_REPLACE_INT(824EA578, player_list_compare_by_skill, {
    namespace entry = player_entry;
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Lines without a player aren't sorted. (The original also compares what the two entries are, but then doesn't use it)
    if (Load32(first) != entry::kPlayer)
        return 0;
    if (Load8(first + entry::kHasTeams) != 0)
        if (const uint32_t order = Compare(Load32(first + entry::kTeam), Load32(second + entry::kTeam)); order != 0)
            return order;
    // The larger number comes first, so the two are compared the other way round
    for (uint32_t at : { entry::kBestSkill, entry::kSkill, entry::kBestSecondSkill, entry::kSecondSkill })
        if (const uint32_t order = Compare(Load32(second + at), Load32(first + at)); order != 0)
            return order;
    // The console's number only keeps its players together, so its lower half is enough
    if (const uint32_t order = Compare(Load32(first + entry::kConsole + 4), Load32(second + entry::kConsole + 4)); order != 0)
        return order;
    return Call(ctx, base, game_wcsncmp, first + entry::kName, second + entry::kName, entry::kNameLetters);
})

// Makes the part of a menu that shows a list with players.
//   In:  r3 widget: the part {.., +320 kind, +321, .., +323, +324 16 bytes for each line}
//        r4 kind: its kind
// (name unconfirmed)
H3_REPLACE_INT(824EA728, player_list_widget_construct, {
    constexpr uint32_t kListFunctions = 0x820564E0;
    const uint32_t widget = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, list_widget_initialize, widget);
    Store8(widget + 320, kind);
    Store8(widget + 321, 0);
    Store32(widget, kListFunctions);
    Store8(widget + 323, 0);
    // What is noted about each of the 16 lines: {1 byte, +4 which player, +8 and +12}
    uint32_t lineAt = widget + 328;
    uint32_t left = 16;
    do
    {
        // Nobody is shown there yet
        Store8(lineAt - 4, 0);
        Store32(lineAt, kNone);
        Store32(lineAt + 4, 0);
        Store32(lineAt + 8, 0);
        lineAt = lineAt + 16;
        left = left - 1;
    } while (left != 0);
    return widget;
})

// Gives the name and the description of a difficulty.
//   In:  r3 difficulty: 0 to 3
//        r4 name: where to write the name
//        r5 description: where to write the description
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EB608, difficulty_get_texts, {
    const uint32_t difficulty = ctx.r3.u32, name = ctx.r4.u32, description = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (difficulty > 3)
        return 0;
    // The numbers of the texts in the game's list of names
    uint32_t descriptionName = 0;
    uint32_t nameName = 0;
    switch (difficulty)
    {
    case 0:
        descriptionName = menu::kEasyDescription;
        nameName = names::kEasy;
        break;
    case 1:
        descriptionName = menu::kNormalDescription;
        nameName = names::kNormal;
        break;
    case 2:
        descriptionName = menu::kHeroicDescription;
        nameName = names::kHeroic;
        break;
    default:
        // 0 easy, 1 normal, 2 heroic, 3 legendary
        descriptionName = menu::kLegendaryDescription;
        nameName = names::kLegendary;
        break;
    }
    // In the language of this console
    Call(ctx, base, string_id_get_text, nameName, name);
    Call(ctx, base, string_id_get_text, descriptionName, description);
    return 1;
})

// Makes the list with the difficulties, empty.
//   In:  r3 list: the list {.., +272 four entries, 408 bytes each, .., +1904 how many}
// (name unconfirmed)
H3_REPLACE_INT(824EB6C0, difficulty_list_construct, {
    constexpr uint32_t kListFunctions = 0x82056568;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(list, kListFunctions);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    uint32_t left = 3;
    uint32_t entryAt = list + 272;
    // An entry is made like a file that can be chosen, with one more number at +400: the difficulty
    do
    {
        Call(ctx, base, listed_file_construct, entryAt, kNone, kEmptyText, kEmptyText, kNone, kNone);
        Store32(entryAt + 400, kNone);
        // (First it was a question, now it is an entry of a list)
        Store32(entryAt, kListedFileFunctions);
        left = left - 1;
        entryAt = entryAt + 408;
    } while (int32_t(left) >= 0);
    Store32(list + 1904, 0);
    return list;
})

// Fills the list with the four difficulties.
//   In:  r3 list: the list {.., +272 four entries, 408 bytes each, .., +1904 how many}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824EB758, difficulty_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4560);
    Store16(frame.Address(2464), 0);
    Store16(frame.Address(416), 0);
    // Begin with an empty list
    Store32(list + 4, name);
    Store32(list + 1904, 0);
    for (uint32_t difficulty = 0; difficulty < 4; ++difficulty)
    {
        const uint32_t texts = Call(ctx, base, difficulty_get_texts, difficulty, frame.Address(2464), frame.Address(416));
        if (!True(texts))
            continue;
        // Make the entry on the stack first, then copy it into the list
        const uint32_t count = Load32(list + 1904);
        Store32(list + 1904, count + 1);
        Call(ctx, base, listed_file_construct, frame.Address(0), 1u, frame.Address(2464), frame.Address(416), kNone, kNone);
        const uint32_t controllerNow = Load32(frame.Address(8));
        Store32(frame.Address(0), kListedFileFunctions);
        // +400 of an entry: which difficulty it is
        Store32(frame.Address(400), difficulty);
        const uint32_t offset = count * 408;
        const uint32_t entry = offset + list;
        // Everything but the functions, which are there already (an entry begins at +272)
        Store32(entry + 280, controllerNow);
        Store32(entry + 284, Load32(frame.Address(12)));
        Store32(entry + 288, Load32(frame.Address(16)));
        Store8(entry + 292, Load8(frame.Address(20)));
        Store8(entry + 293, Load8(frame.Address(21)));
        Store8(entry + 294, Load8(frame.Address(22)));
        Call(ctx, base, memory_copy, entry + 296, frame.Address(24), 376u);
        Store32(entry + 672, Load32(frame.Address(400)));
    }
    return 1;
})

// Tells which columns the list with the difficulties has: number, name, description and picture.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824EB848, difficulty_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kCategory, names::kTitle, names::kDescription });
    // Which picture belongs to it
    AddColumns(columns, countAt, { menu::kImageIndex });
    return ctx.r3.u32;
})

// Gives the number of a difficulty.
//   In:  r3 list: the list {.., +272 four entries, 408 bytes each, .., +1904 how many}
//        r4 line: which line
//        r5 column: which column: 254 or 0x10327
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EB8B8, difficulty_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    Store32(numberAt, kNone);
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 1904)))
        return 0;
    // Both columns have the same number: 0 easy to 3 legendary
    if (column != names::kCategory && column != menu::kImageIndex)
        return 0;
    Store32(numberAt, Load32(line * 408 + list + 672));
    return 1;
})

// Gives the name or the description of a difficulty.
//   In:  r3 list: the list {.., +272 four entries, 408 bytes each, .., +1904 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EB910, difficulty_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 1904)))
        return 0;
    if (column != names::kTitle)
    {
        if (column != names::kDescription)
            return 0;
        const uint32_t offset = line * 408;
        const uint32_t entry = offset + list;
        const uint32_t file = entry + 272;
        // Function 20 of an entry gives its description
        const uint32_t descriptionText = CallIndirect(ctx, base, Load32(Load32(entry + 272) + 20), file);
        Call(ctx, base, wchar_string_copy_1024, textAt, descriptionText);
        return 1;
    }
    const uint32_t offset2 = line * 408;
    const uint32_t entry2 = offset2 + list;
    const uint32_t file2 = entry2 + 272;
    // Function 12 gives its name
    const uint32_t nameText = CallIndirect(ctx, base, Load32(Load32(entry2 + 272) + 12), file2, line, column, textAt);
    Call(ctx, base, wchar_string_copy_1024, textAt, nameText);
    return 1;
})

// Gives the name of the part that shows the picture of a difficulty.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EB9A8, difficulty_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kDifficultyImage);
    return 1;
})

// Gives the data of a difficulty.
//   In:  r3 list: the list {.., +272 four entries, 408 bytes each}
//        r4 line: which line
//   Out: r3 = its address
// (name unconfirmed)
H3_REPLACE_INT(824EB9D0, difficulty_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    return line * 408 + list + 272;
})

// Gives the full path of a file in a list, if it lies on the disk.
//   In:  r3 file: the file {.., +410 which disk, +412 the path}
//        r4 path: where to write it
//        r5 size: how many letters fit
//   Out: r3 = 1 if it has one
// (name unconfirmed)
H3_REPLACE_INT(824EBCC8, listed_file_get_path, {
    const uint32_t file = ctx.r3.u32, path = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t fileKind = CallMethod(ctx, base, file, 4);
    // Only the kinds 1 and 2 are files on a disk
    if (fileKind != 1)
    {
        const uint32_t fileKind2 = CallMethod(ctx, base, file, 4);
        if (fileKind2 != 2)
            return 0;
    }
    Call(ctx, base, path_make_full, uint32_t(Load16(file + 410)), file + 412, path, size);
    return 1;
})

// Fills the list with the maps that own versions can be stored for, and with two groups for other files. It sorts them.
//   In:  r3 list: the list {.., +268 the first group's name, .., +364 its description, .., +876, +972 those of the second one, .., +1484
//          the entries, 620 bytes each: {kind, map, name, description, .., place}, .., +32484 how many}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824EBD48, map_group_list_begin, {
    constexpr uint32_t kCompareMapGroups = 0x824EE148;
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 1152);
    // Begin empty
    Store32(list + 4, name);
    Store32(list + 32484, 0);
    Store32(list + 1484, 0);
    // The first group for other files: no map belongs to it. The number at the end of an entry says where it is sorted
    Store32(Load32(list + 32484) * 620 + list + 1488, kNone);
    Call(ctx, base, wide_string_copy_48, Load32(list + 32484) * 620 + list + 1492, list + 268);
    Call(ctx, base, wide_string_copy_256, Load32(list + 32484) * 620 + list + 1588, list + 364);
    Store32(Load32(list + 32484) * 620 + list + 2100, 0xFFFFFFFE);
    const uint32_t hasStorage = Load8(kHasStorage);
    const uint32_t count = Load32(list + 32484);
    const uint32_t nextCount = count + 1;
    Store32(list + 32484, nextCount);
    // The second group
    if (hasStorage != 0)
    {
        Store32(nextCount * 620 + list + 1484, 1);
        Store32(Load32(list + 32484) * 620 + list + 1488, kNone);
        Call(ctx, base, wide_string_copy_48, Load32(list + 32484) * 620 + list + 1492, list + 876);
        Call(ctx, base, wide_string_copy_256, Load32(list + 32484) * 620 + list + 1588, list + 972);
        Store32(Load32(list + 32484) * 620 + list + 2100, kNone);
        Store32(list + 32484, Load32(list + 32484) + 1);
    }
    Store32(frame.Address(0), 50);
    Call(ctx, base, loaded_things_list_names, frame.Address(16), frame.Address(0));
    const uint32_t mapCount = Load32(frame.Address(0));
    if (int32_t(mapCount) > 0)
    {
        uint32_t left = mapCount;
        uint32_t mapAt = frame.Address(16);
        // The maps that are there
        do
        {
            const uint32_t map = Load32(mapAt);
            const uint32_t isAllowedInTestVersion = Call(ctx, base, level_is_allowed_in_test_version, map);
            if (True(isAllowedInTestVersion))
            {
                const uint32_t isKnown = Call(ctx, base, level_table_find, Load32(kMatchLevels), map, frame.Address(224));
                if (True(isKnown))
                {
                    Store32(Load32(list + 32484) * 620 + list + 1484, 2);
                    Store32(Load32(list + 32484) * 620 + list + 1488, map);
                    Call(ctx, base, wide_string_copy_48, Load32(list + 32484) * 620 + list + 1492, frame.Address(232));
                    Call(ctx, base, wide_string_copy_256, Load32(list + 32484) * 620 + list + 1588, frame.Address(296));
                    Store32(Load32(list + 32484) * 620 + list + 2100, Load32(frame.Address(1068)));
                    Store32(list + 32484, Load32(list + 32484) + 1);
                }
            }
            left = left - 1;
            mapAt = mapAt + 4;
        } while (left != 0);
    }
    // Sort them by that number
    Call(ctx, base, crt_sort, list + 1484, Load32(list + 32484), 620u, kCompareMapGroups);
    return 1;
})

// Gives the name or the description of a map or of a group.
//   In:  r3 list: the list {.., +1484 the entries, 620 bytes each, .., +32484 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EBF68, map_group_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(line) < 0)
        return 0;
    // (The original has both columns written out)
    if (int32_t(line) >= int32_t(Load32(list + 32484)))
        return 0;
    // +104 of an entry is the description, +8 the name
    if (column != names::kTitle)
    {
        if (column != names::kDescription)
            return 0;
        Call(ctx, base, wchar_string_copy_1024, textAt, line * 620 + list + 1588);
        return 1;
    }
    Call(ctx, base, wchar_string_copy_1024, textAt, line * 620 + list + 1492);
    return 1;
})

// Gives the number or the kind of a map or of a group.
//   In:  r3 list: the list {.., +1484 the entries, 620 bytes each, .., +32484 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EBFD8, map_group_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    Store32(numberAt, kNone);
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 32484)))
        return 0;
    // (The names of the columns are numbers, so they can be larger or smaller than another one)
    if (int32_t(column) <= int32_t(menu::kImageIndex))
    {
        if (column != menu::kImageIndex)
        {
            // Which map it is
            if (column != names::kCategory && column != menu::kMapId)
                return 0;
            Store32(numberAt, Load32(line * 620 + list + 1488));
            return 1;
        }
        // The picture: only the two groups for other files have one
        const uint32_t entryKind = Load32(line * 620 + list + 1484);
        if (entryKind == 0)
        {
            Store32(numberAt, entryKind);
            return 1;
        }
        if (entryKind != 1)
            return 0;
        Store32(numberAt, 1);
        return 1;
    }
    // What kind of entry: 0 and 1 the groups, 2 a map
    if (column != menu::kSpecialStatus)
        return 0;
    Store32(numberAt, Load32(line * 620 + list + 1484));
    return 1;
})

// Gives the name of the part that shows the picture of a map.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EC0A0, map_group_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kMapImage);
    return 1;
})

// Makes a list with stored maps: room for 151.
//   In:  r3 list: the list {.., +268 the user, +272 the files, 680 bytes each, .., +102952 how many, .., +116912, +116916, .., +117824,
//          +117828, +117832}
// (name unconfirmed)
H3_REPLACE_INT(824EC0C8, map_file_list_construct, {
    constexpr uint32_t kMapFileFunctions = 0x820565D8, kListFunctions = 0x82056670;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(list, kListFunctions);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list + 268, kNone);
    uint32_t left = 150;
    uint32_t fileAt = list + 272;
    // Each entry is made as an empty question first, then it becomes a file with a map
    do
    {
        Call(ctx, base, listed_file_construct, fileAt, kNone, kEmptyText, kEmptyText, kNone, 0u);
        Store32(fileAt + 676, 0);
        Store32(fileAt, kMapFileFunctions);
        left = left - 1;
        fileAt = fileAt + 680;
    } while (int32_t(left) >= 0);
    // No file in it, and no search is running
    Store32(list + 102952, 0);
    Store32(list + 102956, kNone);
    Store8(list + 102960, 0);
    Store32(list + 102968, kNone);
    Store32(list + 102972, 0);
    // (What the last five numbers mean isn't known)
    Store32(list + 116912, 0);
    Store32(list + 116916, 0);
    Store32(list + 117824, kNone);
    Store32(list + 117828, 1);
    Store32(list + 117832, 0);
    return list;
})
