// Functions for menus: loading a shared file, waiting windows, and the pages where a player chooses armor, emblem and colors.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821E83E0, stored_kind_to_list_kind);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(822841F8, content_catalogue_find_by_name);
H3_GAME_FUNCTION(8239E5D8, shared_place_begin);
H3_GAME_FUNCTION(823B7708, task_list_add);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(8247D3C0, profile_get_looks);
H3_GAME_FUNCTION(8247D4E0, user_settings_set_first_color);
H3_GAME_FUNCTION(8247D548, user_settings_set_second_color);
H3_GAME_FUNCTION(8247D5B0, user_settings_set_third_color);
H3_GAME_FUNCTION(8247D698, user_settings_set_emblem);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486668, screen_set_lit_part);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248B7A0, widget_find_list);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(824B5228, screen_get_text_with_word);
H3_GAME_FUNCTION(824B52E0, screen_get_recommending_text);
H3_GAME_FUNCTION(824BBEE8, armor_page_get_lit);
H3_GAME_FUNCTION(824BC5B0, user_turn_emblem_switch);
H3_GAME_FUNCTION(824BD1D8, color_page_lists_to_user);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2AF8, list_widget_choose);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2DE8, list_widget_choose_by_number);
H3_GAME_FUNCTION(824E80B8, player_figure_set_look);
H3_GAME_FUNCTION(824E89B8, main_page_go_back);
H3_GAME_FUNCTION(824E8C08, main_page_press_line);
H3_GAME_FUNCTION(824E8E40, main_page_handle_event);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258F600, game_wcsstr);
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(826099D8, XNetRandom);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Places in the game's memory
    constexpr uint32_t kNoSource = 0x820009C0;  // a place without a name
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kTextMark = 0x8203E030;  // the mark in a text where another text belongs
    constexpr uint32_t kFileRequestFunctions = 0x82044674;  // the functions of the request for a file
    constexpr uint32_t kScreenFunctions = 0x8204E940;  // the functions of the simplest screen
    constexpr uint32_t kNameAndKind = 0x82051978;  // how a name and a kind are written together
    constexpr uint32_t kAskNameFunctions = 0x82051A50;  // the functions of the window that asks what to do with a name that is used
    constexpr uint32_t kColor2 = 0x831402BC;  // its second color
    constexpr uint32_t kColor3 = 0x831402C0;  // its third color
    constexpr uint32_t kEmblems = 0x831402C8;  // the emblem of each user: {picture, background, bits, three colors}

    // The explaining text for a line of a list: the data of the list has the text's name ("description"), and the page has the text.
    // Out: 1 if there is one
    uint32_t GiveDescription(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t screen, uint32_t data, uint32_t line, uint32_t textAt,
        uint32_t capacity)
    {
        const uint32_t nameAt = frame.Address(0), text = frame.Address(16);
        if (!True(CallMethod(ctx, base, data, 52, line, names::kDescription, nameAt)) || Load32(nameAt) == kNone)
            return 0;
        const uint32_t name = Load32(nameAt);
        Store16(text, 0);
        if (!True(CallMethod(ctx, base, screen, 124, name, text)))
            return 0;
        Call(ctx, base, ustrncpy, textAt, text, capacity > 1024 ? 1024 : capacity);
        return 1;
    }

    // The same for a page of settings with a list at the side and three lists with choices
    uint32_t GiveHelpText(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t screen, uint32_t textAt, uint32_t capacity,
        uint32_t list1, uint32_t list2, uint32_t list3)
    {
        // Which list has the light?
        const uint32_t litPart = Load8(screen + 220) == 0 ? Load32(screen + 216) : 0;
        const uint32_t litList = litPart != 0 ? Call(ctx, base, widget_find_own_list, litPart) : 0;
        const uint32_t sideList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
        const uint32_t sideData = sideList != 0 ? Call(ctx, base, list_widget_get_data, sideList) : 0;
        if (litList == sideList && sideData != 0)
            return GiveDescription(ctx, base, frame, screen, sideData, Call(ctx, base, menu_list_get_data_line, sideList), textAt, capacity);
        // One of the three lists: its lit line gives the text
        const uint32_t lists[] = { Call(ctx, base, widget_find_child, screen, widgets::kList, list1), Call(ctx, base, widget_find_child, screen,
            widgets::kList, list2),
            Call(ctx, base, widget_find_child, screen, widgets::kList, list3) };
        for (const uint32_t list : lists)
            if (list != 0 && True(CallMethod(ctx, base, list, 60)))
            {
                const uint32_t data = Call(ctx, base, list_widget_get_data, list);
                const uint32_t line = Call(ctx, base, menu_list_get_data_line, list);
                return data != 0 && line != kNone ? GiveDescription(ctx, base, frame, screen, data, line, textAt, capacity) : 0;
            }
        return 0;
    }
}

// Writes the message that recommends a shared file to other players in all twelve languages, and sends it.
//   In:  r3 screen: the page: {.., +6800 the owner, +6808 the place, .., +6820, .., +6880 the name, .., +7056 the kind, .., +7120}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824B4FD0, shared_file_page_send_texts, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 12384);
    // The names of the texts: recommend_file_title, recommend_file_player_message, recommend_file_view_file_en and .._pt
    constexpr uint32_t kViewEnglish = 0x10258, kLanguages = 12, kTextSize = 512;
    constexpr uint32_t kPortuguese = 10, kLastLanguage = 11, kLastOwnText = 8;  // 8 and 9 are both Chinese; the last language uses the English text
    // The console's language, asked only once
    uint32_t language = Load32(kConsoleLanguage);
    const uint32_t kindOfFile = frame.Address(512);
    Store16(kindOfFile, 0);
    if (language == kNone)
    {
        language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, language);
    }
    // The words that change in the text: what kind of file it is
    if (!True(Call(ctx, base, screen_get_recommending_text, screen, language, Load32(screen + 7056), kindOfFile)))
        return ctx.r3.u32;
    // The message {the title, +512 the name and the kind, +1024 the text, +1536 for each language {its number, +4 "view this file"}}
    const uint32_t message = frame.Address(4608), fileName = message + kTextSize, text = message + 2 * kTextSize,
        inLanguages = message + 3 * kTextSize;
    constexpr uint32_t kEntrySize = 4 + kTextSize;
    Store16(message, 0);
    Store16(fileName, 0);
    Store16(text, 0);
    for (uint32_t i = 0; i < kLanguages; ++i)
        Store16(inLanguages + i * kEntrySize + 4, 0);
    if (!True(Call(ctx, base, screen_get_text_with_word, screen, menu::kRecommendFileTitle, 0u, kindOfFile, message))
        || !True(Call(ctx, base, screen_get_text_with_word, screen, menu::kRecommendFilePlayerMessage, 0u, kindOfFile, text)))
        return ctx.r3.u32;
    Call(ctx, base, wide_text_print_256, fileName, kNameAndKind, screen + 6880, kindOfFile);
    // Then "view this file" in each language, with the word for the kind of file in that language
    uint32_t entry = inLanguages;
    for (uint32_t i = 0; i < kLanguages; ++i)
    {
        const uint32_t kindInLanguage = frame.Address(2560), viewText = frame.Address(0);
        Store16(kindInLanguage, 0);
        if (!True(Call(ctx, base, screen_get_recommending_text, screen, i, Load32(screen + 7056), kindInLanguage)))
            continue;
        Store16(viewText, 0);
        const uint32_t name = i == kPortuguese ? menu::kRecommendFileViewFilePt : kViewEnglish + (i == kLastLanguage ? 0 : std::min(i, kLastOwnText));
        const bool hasText = True(Call(ctx, base, screen_get_text_with_word, screen, name, 0u, kindInLanguage, viewText));
        Store32(entry, hasText ? i : kNone);
        if (hasText)
            Call(ctx, base, wide_string_copy_256, entry + 4, viewText);
        entry += kEntrySize;
    }
    // Hand all this to the service, which sends it
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
    return Call(ctx, base, shared_place_begin, controller, h3::native::Whole{ Load64(screen + 6800) }, Load32(screen + 6808), screen + 6820,
        screen + 7120, message);
})

// Gives a text of a page in which another text is put in place of the mark.
//   In:  r3 screen: the page
//        r4 name: the name of the text
//        r6 word: the other text
//        r7 textAt: where to put the text
//   Out: r3 = 1 if there is such a text
// (name unconfirmed)
H3_REPLACE_INT(824B5228, screen_get_text_with_word, {
    const uint32_t screen = ctx.r3.u32, name = ctx.r4.u32, word = ctx.r6.u32, textAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t functions = Load32(screen);
    const uint32_t getText = Load32(functions + 124);
    Store16(frame.Address(0), 0);
    const uint32_t isThere = CallIndirect(ctx, base, getText, screen, name, frame.Address(0));
    if (!True(isThere))
        return 0;
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    if (int32_t(length) > 0)
    {
        const uint32_t mark = Call(ctx, base, game_wcsstr, frame.Address(0), kTextMark);
        // With a mark: write the text with the word at its place
        if (mark != 0 && uint32_t(int32_t(mark - frame.Address(0)) >> 1) != kNone)
        {
            Call(ctx, base, wide_text_print_256, textAt, frame.Address(0), word);
            return 1;
        }
    }
    // Without one: the text as it is
    Call(ctx, base, wide_string_copy_256, textAt, frame.Address(0));
    return 1;
})

// Goes on with loading a shared file: waits for the name that the player types, and looks whether there is a file with this name
// already.
//   In:  r3 screen: the page: {.., +64, .., +200, .., +6792 the account, +6800 the owner, +6808 the place, .., +6820, .., +6856 the
//          file, .., +7056 the kind, .., +27928 the keyboard, +27932 what it does, +27936 the name}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824B5700, shared_file_page_continue_loading, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    constexpr uint32_t kKeyboard = 27928, kState = 27932, kName = 27936;  // parts of the page
    enum { kNothing = 0, kNameIsChosen = 3, kAsksWhereTo = 4, kAsksAboutName = 5, kKeyboardIsOpen = 6 };
    // A name has up to 16 letters and a 0
    const auto CopyName = [&](uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i <= 16; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
    };
    const auto ClosePage = [&]
    {
        const uint32_t functions = Load32(screen);
        Store32(screen + kState, kNothing);
        return CallIndirect(ctx, base, Load32(functions + 192), screen, 0u, 1u);
    };

    const uint32_t state = Load32(screen + kState);
    if (state == kNameIsChosen)
    {
        // Is there a file with this name already?
        // Where would such a file be stored, and whose files are they?
        const uint32_t listKind = Call(ctx, base, stored_kind_to_list_kind, Load32(screen + 7056));
        const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
        if (listKind != kNone
            && Call(ctx, base, content_catalogue_find_by_name, user * 672 + kStoredFiles, screen + kName, listKind) != kNone)
        {
            // Yes: ask what to do. Without memory for the question nothing happens
            const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
            // (the question isn't open then, and the page tries it again)
            if (memory == 0)
                return 0;
            const uint32_t screenName = Load32(screen + 64);
            const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            const uint32_t question = Call(ctx, base, question_request_construct, memory, controller, window, screenName,
                questions::kFileShareNameConflict, screenName);
            if (question == 0)
                return 0;
            Store32(question + 48, Load32(screen + 200));
            const uint32_t posted = Call(ctx, base, menu_message_post, question);
            Store32(screen + kState, kAsksAboutName);
            return posted;
        }
        // No: load the file under the new name. What is known about it is copied, and gets the user's account, the name, and a new number
        Call(ctx, base, memory_copy, frame.Address(32), screen + 6856, 264u);
        Store8(frame.Address(40), 0);
        CopyName(frame.Address(56), screen + kName);
        Call(ctx, base, XNetRandom, frame.Address(16), 8u);
        const uint64_t account = Load64(screen + 6792);
        // Hand it over to the transfers: 2 means "fetch"
        const uint32_t place = Load32(screen + 6808);
        const uint64_t owner = Load64(screen + 6800);
        Store8(frame.Address(7), 0);
        const uint64_t newNumber = Load64(frame.Address(16));
        Store64(frame.Address(32), account);
        Store64(frame.Address(48), newNumber);
        Call(ctx, base, task_list_add, kFileTransfers, 2u, frame.Address(32), kNoSource, screen + 6820, h3::native::Whole{account},
            h3::native::Whole{owner}, place);
        return ClosePage();
    }

    if (state == kKeyboardIsOpen)
    {
        // +6 of the keyboard: 1 to 3 while it is open, 4 when the player has said "done"
        const uint32_t keyboard = Load32(screen + kKeyboard);
        // (there is none; nothing to wait for)
        if (keyboard == 0)
            return screen;
        const uint32_t keyboardState = SignedShort(keyboard + 6);
        if (keyboardState == 1 || keyboardState == 2 || keyboardState == 3)
            return screen;
        // Take over the name, or go back to the beginning if the player gave up
        if (Load16(keyboard + 6) == 4)
        {
            CopyName(screen + kName, keyboard + 16);
            Store32(screen + kState, kNameIsChosen);
        }
        else
            Store32(screen + kState, kNothing);
        // The keyboard isn't needed any more
        const uint32_t leftover = CallMethod(ctx, base, Load32(screen + kKeyboard), 28);
        Store32(Load32(screen + kKeyboard) + 8, kNone);
        return leftover;
    }

    if (state != kAsksWhereTo)
        return screen;
    // Open the page that shows the file and asks where to put it. It gets the account, the owner, the place, and what is known about the file
    Call(ctx, base, memory_copy, frame.Address(32), screen + 6856, 264u);
    Store8(frame.Address(40), 0);
    CopyName(frame.Address(56), screen + kName);
    Store64(frame.Address(32), Load64(screen + 6792));
    // Take memory for it; without memory it is left out
    const uint32_t request = Call(ctx, base, menu_memory_allocate, 384u);
    if (request != 0)
    {
        const uint32_t windowKind = Load32(screen + 64);
        const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
        const uint32_t place = Load32(screen + 6808);
        const uint64_t owner = Load64(screen + 6800);
        const uint64_t account = Load64(screen + 6792);
        const uint32_t window = Call(ctx, base, screen_get_window, screen);
        Call(ctx, base, screen_request_construct, request, menu::kScreenshotsFileSharePreviewer, controller, window, windowKind);
        Store64(request + 64, account);
        Store64(request + 72, owner);
        Store32(request + 80, place);
        Store32(request, kAskNameFunctions);
        Call(ctx, base, memory_copy, request + 120, frame.Address(32), 264u);
        Call(ctx, base, memory_copy, request + 84, screen + 6820, 33u);
        const uint32_t page = Call(ctx, base, widget_find_own_screen, screen);
        Store32(request + 48, Load32(page + 200));
        Call(ctx, base, menu_message_post, request);
    }
    return ClosePage();
})

// Shows a window after half a second of waiting, and takes it away when it was seen for three seconds.
//   In:  r3 screen: the page: {.., +6792 the user, .., +7100 since when it waits, +7104 since when the window is there}
//        r4 isWaiting: whether it still waits
//        r5 isBusyAt: where to put whether it waits or the window is there; may be 0
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824B7C78, page_wait_window_update, {
    const uint32_t screen = ctx.r3.u32, isWaiting = ctx.r4.u32, isBusyAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kWaitsSince = 7100, kShownSince = 7104;  // times in milliseconds, or kNone
    // The clock of the menus is set by another thread
    const auto Now = []
    {
        const uint32_t now = Load32(kMenuTime);
        Barrier();
        return now;
    };
    uint32_t leftover = screen;

    if (!True(isWaiting))
        Store32(screen + kWaitsSince, kNone);
    if (Load32(screen + kWaitsSince) != kNone && Now() > Load32(screen + kWaitsSince) + 500)
    {
        // It takes longer than half a second: show the window
        Store32(screen + kWaitsSince, kNone);
        Store32(screen + kShownSince, Now());
        // Take memory for it; without memory it is left out
        const uint32_t request = Call(ctx, base, menu_memory_allocate, 72u);
        leftover = request;
        if (request != 0)
        {
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            Call(ctx, base, wait_window_request_construct, request, Load32(screen + 6792), window, menu::kScreenshotDeleteProgressTitle,
                menu::kScreenshotDeleteProgressMessage);
            Store32(request + 48, Load32(screen + 200));
            leftover = Call(ctx, base, menu_message_post, request);
        }
    }

    // It has been there for three seconds, so that it can be read, or it shouldn't be there at all: close it
    if (Load32(screen + kShownSince) == kNone || Now() > Load32(screen + kShownSince) + 3000)
    {
        const uint32_t window = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kInProgress);
        Store32(screen + kShownSince, kNone);
        leftover = window;
        if (window != 0)
            leftover = CallMethod(ctx, base, window, 192, 0u, 1u);
    }

    if (isBusyAt != 0)
        Store8(isBusyAt, Load32(screen + kWaitsSince) != kNone || Load32(screen + kShownSince) != kNone ? 1 : 0);
    return leftover;
})

// Writes which line of the armor is lit, counted from 1.
//   In:  r3 screen: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if one is lit
// (name unconfirmed)
H3_REPLACE_INT(824BBB00, armor_page_get_line_text, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    if (screen == 0)
        return 0;
    const uint32_t lit = Call(ctx, base, armor_page_get_lit, screen, frame.Address(4), frame.Address(0));
    // The number of the line, counted from 1, in a text of up to 256 letters
    if (!True(lit))
        return 0;
    Store16(frame.Address(16), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(16), kNumberFormat, Load32(frame.Address(0)) + 1);
    // Never more than there is room for
    const uint32_t capacity2 = capacity > 256 ? 256 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(16), capacity2);
    return 1;
})

// Writes how many lines the lit list of the armor has.
//   In:  r3 screen: the page: {.., +404 the lists' data, .., +532 how many}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if one is lit
// (name unconfirmed)
H3_REPLACE_INT(824BBB88, armor_page_get_count_text, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 576);
    constexpr uint32_t kLists = 404, kListCount = 532, kGetLineCount = 20, kMostLetters = 256;
    const uint32_t wantedAt = frame.Address(0), number = frame.Address(16);
    // Which list is lit?
    if (screen == 0 || !True(Call(ctx, base, armor_page_get_lit, screen, wantedAt, frame.Address(4))))
        return 0;
    const uint32_t wanted = Load32(wantedAt), count = Load32(screen + kListCount);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t data = Load32(screen + kLists + i * 4);  // {functions, +4 the name of its list}
        if (Load32(data + 4) != wanted)
            continue;
        if (data == 0)
            return 0;
        // Print how many lines it has
        Store16(number, 0);
        Call(ctx, base, wide_text_print_256, number, kNumberFormat, CallMethod(ctx, base, data, kGetLineCount));
        Call(ctx, base, ustrncpy, textAt, number, capacity > kMostLetters ? kMostLetters : capacity);
        return 1;
    }
    return 0;
})

// Opens the page for the emblem: the two lists stand on the user's picture and background.
//   In:  r3 screen: the page
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824BC108, emblem_page_open, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open_with_script, screen);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // The user's emblem: {picture, background, bits, three colors}, a byte each
    Store64(frame.Address(0), Load64(kEmblems + firstController * 2512));
    const uint32_t pictureList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kForegroundEmblem);
    const uint32_t backgroundList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kBackgroundEmblem);
    uint32_t answer = backgroundList;
    // Light the lines that stand for them
    if (pictureList != 0 && backgroundList != 0)
    {
        Call(ctx, base, list_widget_choose_by_number, pictureList, menu::kImageIndex, uint32_t(Load8(frame.Address(0))), 1u);
        return Call(ctx, base, list_widget_choose_by_number, backgroundList, menu::kImageIndex,
            uint32_t(Load8(frame.Address(1))), 1u);
    }
    return answer;
})

// Takes the chosen picture or background for the user's emblem.
//   In:  r3 screen: the page
//        r4 the event: {.., +16 the user}
//        r5 listName: the name of the list
//        r6 listPart: the list
//        r7 data: its data
//        r8 only handed on
//   Out: r3 = 1 if it was handled
// (name unconfirmed)
H3_REPLACE_INT(824BC328, emblem_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32, sixth = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The emblem has two lists: the picture in front, and the background. Any other list is handled as on every page
    const bool isPicture = listName == menu::kForegroundEmblem;
    if (!isPicture && listName != menu::kBackgroundEmblem)
        return Call(ctx, base, main_page_press_line, screen, event, listName, listPart, data);

    // The emblem as it is: {picture, background, bits, three colors}, a byte each
    const uint32_t userOffset = Load32(event + 16) * 2512;
    const uint32_t emblem = frame.Address(8);
    const uint32_t getLine = Load32(Load32(listPart) + 20);
    Store64(emblem, Load64(kEmblems + userOffset));
    // Which picture stands behind the chosen line?
    const uint32_t line = CallIndirect(ctx, base, getLine, listPart, event, listName, listPart, data, sixth, getLine);
    const uint32_t getNumber = Load32(Load32(data) + 44);
    Store32(frame.Address(0), kNone);
    const uint32_t isKnown = CallIndirect(ctx, base, getNumber, data, line, menu::kImageIndex, frame.Address(0));
    const uint32_t number = Load32(frame.Address(0));
    if (True(isKnown) && int32_t(number) >= 0)
    {
        // Put the number into the emblem, and store it with the user's settings
        Store8(emblem + (isPicture ? 0 : 1), number);
        Call(ctx, base, user_settings_set_emblem, userOffset + kUserSettingsKept, emblem, 1u);
    }
    return 1;
})

// Turns the switch in the user's emblem around, which shows or hides a part of it.
//   In:  r3 user: which user
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824BC5B0, user_turn_emblem_switch, {
    const uint32_t user = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t userOffset = user * 2512;
    const uint32_t profile = userOffset + kUserSettingsKept;
    uint32_t answer = profile;
    // Bit 8: the settings can't be changed
    if (((Load32(kUserSettingsKept + userOffset) >> 8) & 1) != 0)
        return answer;
    Store64(frame.Address(0), Load64(kEmblems + userOffset));
    const uint32_t bits = Load8(frame.Address(2));
    const uint32_t newBits = (bits & 1) == 0 ? bits | 1 : bits & 0xFE;
    // Bit 0 of the emblem's third byte is the switch
    Store8(frame.Address(2), newBits);
    return Call(ctx, base, user_settings_set_emblem, profile, frame.Address(0), 1u);
})

// Shows the figure with the colors that are lit just now in the six lists.
//   In:  r3 screen: the page
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824BC920, color_page_show_choice, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t page = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kGroupSelector);
    if (page == 0)
        return 0;
    const uint32_t armorList1 = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kColorArmor1);
    const uint32_t armorList2 = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kColorArmor2);
    const uint32_t armorList3 = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kColorArmor3);
    const uint32_t emblemList1 = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kColorEmblem1);
    const uint32_t emblemList2 = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kColorEmblem2);
    const uint32_t emblemList3 = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kColorEmblem3);
    if (armorList1 == 0 || armorList2 == 0 || armorList3 == 0 || emblemList1 == 0 || emblemList2 == 0 || emblemList3 == 0)
        return emblemList3;
    // The figure of this user
    const uint32_t figurePart = Call(ctx, base, widget_find_child_by_type, screen, widgets::kGroup);
    if (figurePart == 0)
        return 0;
    const uint32_t figure = Call(ctx, base, widget_find_child_by_type, figurePart, widgets::kModel);
    if (figure == 0)
        return 0;

    // How the user looks now: {.., +1 to +3 the colors of the armor, .., +9 to +11 those of the emblem}. The six colors are replaced by the
    // numbers of the lit lines, each kept between 0 and 31
    const uint32_t looks = frame.Address(16);
    const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
    Call(ctx, base, profile_get_looks, user * 2512 + kUserSettingsKept, looks);
    const auto LitColor = [&](uint32_t list)
    {
        const int32_t line = int32_t(Call(ctx, base, menu_list_get_data_line, list));
        // (The original keeps the number and its limits on the stack)
        Store32(frame.Address(0), 31);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(8), uint32_t(line));
        return uint32_t(std::clamp(line, 0, 31));
    };
    Store8(looks + 1, LitColor(armorList1));
    Store8(looks + 2, LitColor(armorList2));
    Store8(looks + 3, LitColor(armorList3));
    Store8(looks + 9, LitColor(emblemList1));
    Store8(looks + 10, LitColor(emblemList2));
    Store8(looks + 11, LitColor(emblemList3));
    return Call(ctx, base, player_figure_set_look, figure, looks, kNone);
})

// Handles a button on the page of the colors: takes the chosen color, or goes back to the list with the six parts.
//   In:  r3 screen: the page
//        r4 the event: {.., +16 the user, .., +24 what, +28 which button}
//   Out: r3 = 1 if it was handled
// (name unconfirmed)
H3_REPLACE_INT(824BCBE0, color_page_handle_event_2, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t eventKind = Load32(event + menu_events::kInput);
    const uint32_t button = Load32(event + menu_events::kButton);
    // Which list has the light, and which is the one with the six parts?
    const auto LitPart = [&] { return Load8(screen + 220) == 0 ? Load32(screen + 216) : 0; };
    const uint32_t litPart = LitPart(), litList = litPart != 0 ? Call(ctx, base, widget_find_own_list, litPart) : 0;
    const uint32_t partList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kGroupSelector);
    // The first line of a list, and the next one; 0 if there is none
    const auto FirstLine = [&](uint32_t list) { return Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); };
    const auto NextLine = [&](uint32_t line) { return Call(ctx, base, widget_get_next_line, line, 1u); };
    const auto NumberOf = [&](uint32_t line) { return CallMethod(ctx, base, line, 128); };

    // A on one of the six parts: go into its list, to the line of the color that it has
    const auto OpenColors = [&] {
        const uint32_t litNow = LitPart(), part = litNow != 0 ? Call(ctx, base, widget_find_list, litNow) : 0;
        const uint32_t colorList = Call(ctx, base, widget_find_child, screen, widgets::kList, Load32(part + 64));
        if (colorList == 0)
            return false;
        const uint32_t chosenLine = Load32(colorList + 296);
        bool isFound = false;
        for (uint32_t line = FirstLine(colorList); line != 0; line = NextLine(line))
            if (NumberOf(line) == chosenLine)
            {
                Call(ctx, base, screen_set_lit_part, screen, line, 1u, 1u);
                isFound = true;
            }
        return isFound;
    };
    // The light goes back from a list of colors to the six parts, to the line that this list belongs to
    const auto GoBackToParts = [&](uint32_t listName) {
        uint32_t line = FirstLine(partList);
        while (line != 0 && Load32(line + 64) != listName)
            line = NextLine(line);
        if (line == 0)
            return;
        const uint32_t lineNumber = NumberOf(line);
        Call(ctx, base, list_widget_choose, partList, lineNumber, 0u);
        Call(ctx, base, screen_set_lit_part, screen, line, 1u, 1u);
    };
    // Takes a color: one of three of the armor, or of three of the emblem {picture, background, bits, three colors}
    const auto TakeColor = [&](uint32_t listName, uint32_t color) {
        const uint32_t userOffset = Load32(event + menu_events::kController) * 2512;
        const uint32_t profile = userOffset + kUserSettingsKept, emblem = frame.Address(0);
        Store64(emblem, Load64(kEmblems + userOffset));
        if (listName == menu::kColorArmor1 && int32_t(color) >= 0)
            Call(ctx, base, user_settings_set_first_color, profile, color, 1u);
        else if (listName == menu::kColorArmor2 && int32_t(color) >= 0)
            Call(ctx, base, user_settings_set_second_color, profile, color, 1u);
        else if (listName == menu::kColorArmor3 && int32_t(color) >= 0)
            Call(ctx, base, user_settings_set_third_color, profile, color, 1u);
        else if (listName == menu::kColorEmblem1 || listName == menu::kColorEmblem2 || listName == menu::kColorEmblem3)
        {
            Store8(emblem + 3 + (listName - menu::kColorEmblem1), color);
            Call(ctx, base, user_settings_set_emblem, profile, emblem, 1u);
        }
    };

    // A or B
    if (litList != 0 && partList != 0 && eventKind == menu_events::kButtonPressed && button <= menu_events::kB)
    {
        if (litList != partList)
        {
            // The light is in one of the six lists with colors. B: not chosen, the lists stand on the old colors again
            const uint32_t listName = Load32(litList + 64);
            GoBackToParts(listName);
            if (button == menu_events::kA)
                TakeColor(listName, Load32(litList + 296));
            else
                Call(ctx, base, color_page_lists_to_user, screen);
            return 1;
        }
        if (button == menu_events::kB)
        {
            Call(ctx, base, main_page_go_back, screen);
            return 1;
        }
        if (OpenColors())
            return 1;
    }
    // X turns the switch of the emblem around; 14 and 15 do nothing here
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
    {
        const uint32_t buttonNow = Load32(event + menu_events::kButton);
        if (buttonNow == menu_events::kX)
            Call(ctx, base, user_turn_emblem_switch, Load32(event + menu_events::kController));
        if (buttonNow == menu_events::kX || buttonNow == 14 || buttonNow == 15)
            return 1;
    }
    return Call(ctx, base, main_page_handle_event, screen, event);
})

// Puts the light of the six lists on the colors that the user has: two or three for the armor, three for the emblem.
//   In:  r3 screen: the page
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824BD1D8, color_page_lists_to_user, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kUsers = 4, kUserSize = 2512;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Only for one of the four users, and only if they are there
    const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
    if (user >= kUsers)
        return user;
    const uint32_t userOffset = user * kUserSize;
    if (const uint32_t isPresent = Call(ctx, base, user_is_present, kConsoleUsers + userOffset); !True(isPresent))
        return isPresent;
    const auto Choose = [&](uint32_t listName, uint32_t color) {
        if (const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, listName); list != 0)
            Call(ctx, base, list_widget_choose, list, color, 0u);
    };
    // The armor
    Choose(menu::kColorArmor1, Load32(kUserColor + userOffset));
    Choose(menu::kColorArmor2, Load32(kColor2 + userOffset));
    Choose(menu::kColorArmor3, Load32(kColor3 + userOffset));
    // The emblem: its colors are the bytes 3 to 5
    constexpr uint32_t kEmblemLists[] = { menu::kColorEmblem1, menu::kColorEmblem2, menu::kColorEmblem3 };
    const uint32_t emblem = frame.Address(0);
    for (uint32_t i = 0; i < 3; ++i)
    {
        Store64(emblem, Load64(kEmblems + userOffset));
        Choose(kEmblemLists[i], Signed8(Load8(emblem + 3 + i)));
    }
    return 0;
})

// Gives the explaining text for the line that is lit on the page of the voices (who is heard).
//   In:  r3 screenHandle: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BDD80, voice_page_get_help_text, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2144);
    return GiveHelpText(ctx, base, frame, screen, textAt, capacity, menu::kVoiceMute, menu::kVoiceProximity, menu::kVoiceMatchmaking);
})

// Gives the explaining text for the line that is lit on the page of the settings for picture and sound.
//   In:  r3 screenHandle: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BF920, display_page_get_help_text, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2144);
    return GiveHelpText(ctx, base, frame, screen, textAt, capacity, menu::kFilmAutosaveCampaign, menu::kFilmAutosaveMultiplayer,
        menu::kFilmAutosaveEditor);
})

// Takes the page for choosing matches apart, and gives its memory back if that is wanted.
//   In:  r3 screen: the page
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(824C0310, matchmaking_page_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Two requests for files belong to the page: end them first
    Store32(screen + 12892, kFileRequestFunctions);
    const uint32_t request1 = screen + 0x325C;
    Call(ctx, base, wanted_file_end, request1);
    Store32(screen + 7116, kFileRequestFunctions);
    const uint32_t request2 = screen + 7116;
    Call(ctx, base, wanted_file_end, request2);
    Store32(screen, kScreenFunctions);
    Call(ctx, base, menu_delete_parts, screen);
    // Give the memory of the page back
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, screen);
    }
    return screen;
})
