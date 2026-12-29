// Functions for menus: parts of screens, the list of players, texts that are filled in, and the question to boot a player.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "interface/list_columns.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208B418, output_user_count_clamped);
H3_GAME_FUNCTION(8208B4F8, game_end_should_start);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(82119D60, game_state_read_at_60);
H3_GAME_FUNCTION(82134638, player_get_screen_message);
H3_GAME_FUNCTION(82189498, text_drawer_prepare);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(8219F780, game_state_write_at_60);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821E9AE0, stored_head_make_long);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(8220C798, player_throw_out);
H3_GAME_FUNCTION(8220E3E8, buttons_set_usual);
H3_GAME_FUNCTION(82219360, campaign_metagame_take_state);
H3_GAME_FUNCTION(82223098, player_may_be_booted);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(8229A880, round_time_get_text);
H3_GAME_FUNCTION(823B0E20, other_session_get_membership);
H3_GAME_FUNCTION(823B2FC8, countdown_get_delaying_player);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(823C04B0, network_user_has_mark);
H3_GAME_FUNCTION(823C4A70, user_get_wide_name);
H3_GAME_FUNCTION(8241C560, event_make);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246BA10, session_find_first_player_here);
H3_GAME_FUNCTION(8246BD20, session_find_local_player);
H3_GAME_FUNCTION(8246C170, squad_player_is_at_host);
H3_GAME_FUNCTION(8246C698, network_session_get_player_entry);
H3_GAME_FUNCTION(8246C800, group_member_get_number);
H3_GAME_FUNCTION(8246C890, lobby_player_get_account);
H3_GAME_FUNCTION(8246C928, squad_player_get);
H3_GAME_FUNCTION(8246DB58, lobby_find_player);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(8246DED8, session_find_player_who_stays);
H3_GAME_FUNCTION(8246F3A8, user_get_screen_parts);
H3_GAME_FUNCTION(824820F8, menus_close_screen);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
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
H3_GAME_FUNCTION(82486668, screen_set_lit_part);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82487390, text_draw_with_fonts);
H3_GAME_FUNCTION(824874D8, fill_in_add);
H3_GAME_FUNCTION(824889D8, chud_state_allocate);
H3_GAME_FUNCTION(82489570, widget_create);
H3_GAME_FUNCTION(82489738, widget_close);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248A820, widget_update_movements);
H3_GAME_FUNCTION(8248AC58, widget_update_movements_of_all);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B228, menu_part_set_settings);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BBC0, widget_add_child);
H3_GAME_FUNCTION(8248BF08, widget_find_first_to_light);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C0C8, widget_find_before_of_kind);
H3_GAME_FUNCTION(8248E050, triple_reset);
H3_GAME_FUNCTION(8248E200, roster_screen_shows_others);
H3_GAME_FUNCTION(8248E488, roster_collect_lines);
H3_GAME_FUNCTION(8248F6C8, roster_screen_set_kind);
H3_GAME_FUNCTION(8248F9B8, roster_screen_update_message);
H3_GAME_FUNCTION(8248FAB8, roster_screen_fill_lines);
H3_GAME_FUNCTION(82490108, roster_screen_update_buttons);
H3_GAME_FUNCTION(82490910, screen_move_part);
H3_GAME_FUNCTION(82490B20, roster_screen_open_player_menu);
H3_GAME_FUNCTION(82490ED0, roster_kind_is_multiplayer);
H3_GAME_FUNCTION(82490F48, roster_can_show_teams);
H3_GAME_FUNCTION(82491158, player_get_account);
H3_GAME_FUNCTION(824915E0, boot_screen_throw_out);
H3_GAME_FUNCTION(82491F68, picture_widget_drop);
H3_GAME_FUNCTION(824927D8, picture_widget_choose_file);
H3_GAME_FUNCTION(82493258, wide_text_has_symbols);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);
H3_GAME_FUNCTION(82494598, player_message_fill);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(824A6678, dynamic_picture_get);
H3_GAME_FUNCTION(824CC938, player_page_message_new);
H3_GAME_FUNCTION(824E18B8, record_104_clear);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824E7D38, player_figure_construct);
H3_GAME_FUNCTION(8257CF28, playlist_find_description);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F528, game_wcscmp);  // wcscmp
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNoText = 0x820587A8;  // an empty text
}

// The A button was pressed on a button of a screen's list: asks the button and then the screen to do what belongs to the chosen line.
//   In:  r3 the screen
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 0 = the A button}
//        r5 button: the part that was pressed
//   Out: r3 = what the screen answers, or 0
// (name unconfirmed)
H3_REPLACE_INT(82486498, screen_press_item, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, button = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    if (event == 0 || Load32(event + menu_events::kInput) != menu_events::kButtonPressed || Load32(event + menu_events::kButton) != menu_events::kA)
        return 0;
    const uint32_t list = Call(ctx, base, widget_find_own_list, button);
    const uint32_t pressed = Load32(button + 8) != 5 ? 0 : button;
    if (list == 0 || pressed == 0)
        return 0;
    const uint32_t result = CallMethod(ctx, base, pressed, 28, event, button);
    if (True(result))
    {
        // Which line is chosen
        const uint32_t focusedItem = Call(ctx, base, list_widget_get_data, list);
        if (focusedItem == 0)
            return 0;
        return CallMethod(ctx, base, screen, 168, event, Load32(list + 64), pressed, focusedItem);
    }
    // It can't be pressed: only a sound
    Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
    return 0;
})

// Moves the light in a screen to another part, if that one can be lit.
//   In:  r3 screen: the screen {.., +216 the lit part}
//        r4 the part
//        r5 playOn: 1 to play the animation of the new part
//        r6 playOff: 1 to play the one of the old part
// (name unconfirmed)
H3_REPLACE_INT(82486668, screen_set_lit_part, {
    const uint32_t screen = ctx.r3.u32, part = ctx.r4.u32, playOn = ctx.r5.u32, playOff = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // Function 14 of a part (+56): can it be lit? If not, the light stays where it is
    const uint32_t canBeLit = CallMethod(ctx, base, part, 56);
    if (!True(canBeLit))
        return canBeLit;
    const uint32_t oldPart = Load32(screen + 216);
    uint32_t answer = canBeLit;
    // 16 and 17 are the numbers of the animations for "gets the light" and "loses the light"
    if (True(playOn))
        answer = Call(ctx, base, widget_start_animation, part, 16u, kNone, 1u);
    // The old part's light goes out
    if (oldPart != 0 && True(playOff))
        answer = Call(ctx, base, widget_start_animation, oldPart, 17u, kNone, 1u);
    // From now on this is the lit part
    Store32(screen + 216, part);
    return answer;
})

// Closes a screen.
//   In:  r3 the screen
//        r5 reason: why, 0 for no animation
// (name unconfirmed)
H3_REPLACE_INT(82486988, screen_close, {
    const uint32_t screen = ctx.r3.u32, reason = ctx.r5.u32;
    return Call(ctx, base, menus_close_screen, kMenus, screen, reason);
})

// Gives a text part of a screen another text. Nothing happens if the screen has no part of that name.
//   In:  r3 the screen
//        r4 name: the part's name
//        r5 the text
// (name unconfirmed)
H3_REPLACE_INT(82486A48, screen_set_text_of_part, {
    const uint32_t screen = ctx.r3.u32, name = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t child = Call(ctx, base, widget_find_child, screen, widgets::kText, name);
    if (child == 0)
        return 0;
    // Function 35 of a text part (+140) takes the new text
    return CallMethod(ctx, base, child, 140, text);
})

// Writes a text from one of a screen's lists into the help text of the screen (the part "description"). If the list has no text for that line, the
// help text becomes empty.
//   In:  r3 screen: the screen {.., +404 its lists, .., +532 how many}
//        r5 listName: the list's name
//        r6 line: which line
//        r7 column: which column
// (name unconfirmed)
H3_REPLACE_INT(82486A98, screen_show_help_from_list, {
    const uint32_t screen = ctx.r3.u32, listName = ctx.r5.u32, line = ctx.r6.u32, column = ctx.r7.u32;
    GuestFrame frame(ctx, base, 2096);
    // The part that shows the help text
    const uint32_t child = Call(ctx, base, widget_find_child, screen, widgets::kText, names::kDescription);
    const uint32_t listCount = Load32(screen + 532);
    // The lists of the screen: their addresses stand from +404 on (that is entry 101 of 4 bytes)
    if (int32_t(listCount) <= 0)
        return child;
    uint32_t at = screen + 404;
    uint32_t index = 0;
    uint32_t last = child;
    uint32_t count = listCount;
    // Look for the list
    while (true)
    {
        if (Load32(Load32(at) + 4) != listName)
        {
            const uint32_t nextIndex = index + 1;
            if (int32_t(nextIndex) >= int32_t(count))
                break;
            at = at + 4;
            index = nextIndex;
            continue;
        }
        const uint32_t list = Load32(((index + 101) << 2) + screen);
        uint32_t textResult = list;
        // Ask it for the text
        if (list != 0 && child != 0)
        {
            Store16(frame.Address(0), 0);
            const uint32_t hasText = CallMethod(ctx, base, list, 48, line, column, frame.Address(0));
            if (True(hasText))
            {
                const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
                if (int32_t(length) > 0)
                    return CallMethod(ctx, base, child, 140, frame.Address(0));
            }
            // There is none: show an empty text
            textResult = CallMethod(ctx, base, child, 140, kNoText);
        }
        return textResult;
    }
    return last;
})

// Shows a text in a part of a screen; a line of one of the screen's lists says which.
//   In:  r3 screen: the screen {.., +404 its lists, .., +532 how many}
//        r4 partName: the part's name
//        r5 listName: the list's name
//        r6 line: which line
//        r7 column: which column
// (name unconfirmed)
H3_REPLACE_INT(82486BA0, screen_show_text_from_list, {
    const uint32_t screen = ctx.r3.u32, partName = ctx.r4.u32, listName = ctx.r5.u32, line = ctx.r6.u32, column = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t child = Call(ctx, base, widget_find_child, screen, widgets::kText, partName);
    const uint32_t listCount = Load32(screen + 532);
    // The lists of the screen: their addresses stand from +404 on (that is entry 101 of 4 bytes)
    if (int32_t(listCount) <= 0)
        return child;
    uint32_t at = screen + 404;
    uint32_t index = 0;
    uint32_t last = child;
    uint32_t count = listCount;
    // Look for the list
    while (true)
    {
        if (Load32(Load32(at) + 4) != listName)
        {
            const uint32_t nextIndex = index + 1;
            if (int32_t(nextIndex) >= int32_t(count))
                break;
            at = at + 4;
            index = nextIndex;
            continue;
        }
        const uint32_t list = Load32(((index + 101) << 2) + screen);
        uint32_t textResult = list;
        // Ask it for the number of the text
        if (list != 0 && child != 0)
        {
            // Function 13 of a list gives the number of a text, function 12 (see screen_show_help_from_list) the text itself
            const uint32_t hasText = CallMethod(ctx, base, list, 52, line, column, frame.Address(0));
            if (True(hasText))
            {
                const uint32_t textNumber = Load32(frame.Address(0));
                if (textNumber != kNone)
                    return CallMethod(ctx, base, child, 144, screen, textNumber);
            }
            // There is none: show an empty text
            textResult = CallMethod(ctx, base, child, 140, kNoText);
        }
        return textResult;
    }
    return last;
})

// Makes the list of a screen whose lines the menu's designers wrote down, and adds it to the screen.
//   In:  r3 screen: the screen {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(82486DD8, screen_make_designed_list, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kDesignedListFunctions = 0x82050508;
    constexpr uint32_t kDelete = 0, kFill = 4, kCountLines = 72, kMakeLine = 76, kSetValue = 84;                // functions of a list
    constexpr uint32_t kListSize = 12, kLists = 404, kListCount = 532, kUnsetValue = 12345;
    GuestFrame frame(ctx, base, 48);
    // A screen that has lists already doesn't get this one
    const uint32_t answer = Call(ctx, base, screen_make_lists, screen);
    if (Load32(screen + kListCount) != 0)
        return answer;
    // A list {its functions, +4 and +8 what the function for filling puts there}
    const uint32_t list = Call(ctx, base, menu_memory_allocate, kListSize);
    if (list == 0)
        return 0;
    Store32(list, kDesignedListFunctions);
    SetToZero(list + 4, 8);
    // It couldn't be filled: away with it
    if (!True(CallMethod(ctx, base, list, kFill, Load32(screen + 64))))
    {
        CallMethod(ctx, base, list, kDelete, 0u);
        return Call(ctx, base, menu_memory_free, list);
    }
    // Make as many lines as the designers wrote down. Each has a value of 4 bytes; only the last two are set, to a number that stands for "nothing
    // yet"
    const uint32_t value = frame.Address(0);
    for (uint32_t line = 0; int32_t(line) < int32_t(CallMethod(ctx, base, list, kCountLines)); ++line)
    {
        const uint32_t entry = CallMethod(ctx, base, list, kMakeLine);
        Store16(value + 2, kUnsetValue);
        CallMethod(ctx, base, list, kSetValue, entry, value, 4u);
    }
    // The screen keeps it
    const uint32_t count = Load32(screen + kListCount);
    Store32(screen + kLists + count * 4, list);
    Store32(screen + kListCount, count + 1);
    return ctx.r3.u32;
})

// Adds a function to a screen that fills in a piece of a text, such as a player's name. A screen can have 20.
//   In:  r3 screen: the screen {.., +536 the functions, .., +616 how many}
//        r4 fillIn: what fills in the text
// (name unconfirmed)
H3_REPLACE_INT(82486F08, screen_add_fill_in, {
    const uint32_t screen = ctx.r3.u32, fillIn = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (fillIn == 0)
        return screen;
    // There is room for 20 of them only. One more is simply left out
    if (Load32(screen + 616) >= 20)
        return screen;
    // It gets a letter; where that letter stands in a text, the piece is put in
    const uint32_t letterResult = Call(ctx, base, fill_in_add, kFillInCount, fillIn, Load32(screen + 200));
    Store32(((Load32(screen + 616) + 134) << 2) + screen, fillIn);
    Store32(screen + 616, Load32(screen + 616) + 1);
    return letterResult;
})

// Forgets something that fills in pieces of text.
//   In:  r3 fillIn: what filled in the text {.., +8 its letter (2 bytes)}
//        r4 owner: for whom
// (name unconfirmed)
H3_REPLACE_INT(824872E0, fill_in_forget, {
    const uint32_t fillIn = ctx.r3.u32, owner = ctx.r4.u32;
    // Has it got a letter at all? There are 256 of them, from 0xF7FF on
    const uint32_t letter = Load16(fillIn + 8);
    if (letter < 0xF7FF || letter > 0xF8FE)
        return ctx.r3.u32;
    // Look for it: 8 bytes for each entry {what fills in, +4 for whom}
    uint32_t index = 0;
    while (
        int32_t(index) < int32_t(Load32(kFillInCount)) && (Load32(kFillInNames + index * 8) != fillIn || Load32(kFillInOwners + index * 8) != owner))
        ++index;
    if (int32_t(index) >= int32_t(Load32(kFillInCount)))
        return ctx.r3.u32;
    Store32(kFillInNames + index * 8, 0);
    // The ones behind it move up
    for (uint32_t i = index; int32_t(i) < int32_t(Load32(kFillInCount)); ++i)
        Copy(kFillInNames + i * 8, kFillInNames + (i + 1) * 8, 8);
    Store32(kFillInCount, Load32(kFillInCount) - 1);
    return ctx.r3.u32;
})

// Remembers something that fills in pieces of text, and gives it a letter of its own. Where that letter stands in a text, the piece
// goes. There are 256 such letters, from 0xF7FF on.
//   In:  r3 not used, only given back
//        r4 fillIn: what fills in the text {.., +4 its name, +8 its letter (2 bytes)}
//        r5 owner: for whom
// (name unconfirmed)
H3_REPLACE_INT(824874D8, fill_in_add, {
    const uint32_t extra = ctx.r3.u32, fillIn = ctx.r4.u32, owner = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    // When all 256 letters are used up, it is left out
    uint32_t count = Load32(kFillInCount), result = extra;
    if (count >= 256)
        return extra;
    // Is there one with this name already, for the same owner?
    bool isNew = true;
    for (uint32_t i = 0; isNew && int32_t(i) < int32_t(count); ++i)
    {
        if (Load32(kFillInOwners + i * 8) != owner)
            continue;
        result = Call(ctx, base, game_wcscmp, Load32(Load32(kFillInNames + i * 8) + 4), Load32(fillIn + 4));
        count = Load32(kFillInCount);
        isNew = result != 0;
    }
    if (!isNew)
        return result;
    // Which letters are taken, one bit for each: 32 letters in each of the 8 words
    const uint32_t taken = frame.Address(0);
    SetToZero(taken, 32);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t letterNumber = Load16(Load32(kFillInNames + i * 8) + 8) - 0xF7FF;
        const uint32_t word = taken + (uint32_t(int32_t(letterNumber) >> 5) << 2);
        Store32(word, ShiftBit(letterNumber & 0x1F) | Load32(word));
    }
    // Add it to the list
    Store32(kFillInNames + count * 8, fillIn);
    Store32(kFillInOwners + count * 8, owner);
    Store16(fillIn + 8, 0);
    // It gets the first free letter
    uint32_t freeLetter = 0;
    while (freeLetter < 256 && (ShiftBit(freeLetter & 0x1F) & Load32(taken + (freeLetter >> 5) * 4)) != 0)
        ++freeLetter;
    Store16(fillIn + 8, freeLetter + 0xF7FF);
    Store32(kFillInCount, Load32(kFillInCount) + 1);
    return result;
})

// The displays of all players at this console appear again after a script had taken them away.
// (name unconfirmed)
H3_REPLACE_INT(82487830, hud_show_again_for_all, {
    GuestFrame frame(ctx, base, 16);
    // No player has taken the display away, and no script either
    Store32(TlsSlot(ctx, tls::kCinematicNow) + 4, kNone);
    Store32(TlsSlot(ctx, tls::kCinematicNow) + 8, 0);
    // Which user is the first one with a player? Without any the work is done
    uint32_t user = 0;
    while (user < 4 && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
        ++user;
    if (user == 4)
        return kNone;
    // 0x2880 bytes for each user: +110 says whether the display is shown
    const uint32_t displays = TlsSlot(ctx, tls::kChudUserData);
    for (; user != kNone; user = Call(ctx, base, user_next_with_player, user))
        Store8(user * 0x2880 + displays + 110, 1);
    return user;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8248792C, interface_do_nothing_1, {
    return ctx.r3.u32;
})

// Starts the effect with which Cortana appears before the player's eyes. A script asks for it.
//   In:  r3 effect: the tag with its pictures and times
H3_REPLACE_INT(82487930, play_cortana_effect, {
    const uint32_t effect = ctx.r3.u32;
    if (effect == kNone)
        return ctx.r3.u32;
    const uint32_t definition = TagData(effect);
    // What is shown, and since when
    Store32(TlsSlot(ctx, tls::kCortanaEffect), effect);
    Store32(TlsSlot(ctx, tls::kCortanaEffect) + 8, 0);
    Store32(TlsSlot(ctx, tls::kCortanaEffect) + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store32(TlsSlot(ctx, tls::kCortanaEffect) + 12, Load32(definition + 4));
    if (Load32(definition + 72) == kNone)
        return ctx.r3.u32;
    // Does the level have the scene that belongs to it? +4 of each scene is its name
    const uint32_t count = Load32(Load32(kScenario) + 1072), scenes = Load32(Load32(kScenario) + 1076), wanted = Load32(definition + 76);
    uint32_t index = 0;
    while (int32_t(index) < int32_t(count) && Load32(scenes + index * 28 + 4) != wanted)
        ++index;
    // It may begin
    if (index != count)
    {
        Store8(TlsSlot(ctx, tls::kScriptedCamera), 1);
        Store8(TlsSlot(ctx, tls::kScriptedCamera) + 1, 1);
    }
    return ctx.r3.u32;
})

// Makes room for the displays' data in the state of the game, and puts its address into the thread's slot 248.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(824889D8, chud_state_allocate, {
    constexpr uint32_t kGameStateSetChud = 0x82487820;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kCortanaEffect, kGameStateSetChud);
})

// Makes room for the displays' data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(82488A78, chud_state_allocate_unnamed, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, chud_state_allocate, handle, name, kPlace, size);
})

// Gives back the displays' piece of the game's state.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82488A90, chud_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kCortanaEffect + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, value);
})

// Tells which columns the list of controllers has: only one, 0x100CE.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824892D0, controller_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 1);
    Store32(columns + 4, menu::kCameraListDatasource);
    return ctx.r3.u32;
})

// Closes a part of a menu with all parts in it. If it is lit, the light goes to the next part outside of it that can be lit.
//   In:  r3 widget: the part
// (name unconfirmed)
H3_REPLACE_INT(82489738, widget_close, {
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The screen that the part belongs to; the search looks outwards
    const uint32_t screen = Load32(widget + 8) == widgets::kScreen ? widget : Call(ctx, base, widget_find_own_screen, widget);
    // Is it the lit one? Then the light goes to the nearest part outside of it that can be lit
    if (screen != 0 && (Load8(screen + 220) == 0 ? Load32(screen + 216) : 0u) == widget)
    {
        for (uint32_t outer = Call(ctx, base, triple_value_get, widget + 16); outer != 0; outer = Call(ctx, base, triple_value_get, outer + 16))
        {
            // Function 14: can it be lit?
            if (True(CallMethod(ctx, base, outer, 56)))
            {
                Call(ctx, base, screen_set_lit_part, screen, outer, 1u, 1u);
                break;
            }
        }
    }
    // All parts in it close too. Function 4 closes a part. A screen inside of this one closes by itself
    for (uint32_t child = Call(ctx, base, triple_value_get, widget + 28); child != 0; child = Call(ctx, base, triple_value_get, child + 40))
        if (Load32(child + 8) != widgets::kScreen)
            CallMethod(ctx, base, child, 16);
    return 0;
})

// Hands a call on to the screen that a part of a menu stands in: its function 6 (at +24).
//   In:  r3 widget: the part
//   Out: r3 = what that function gives, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82489BA8, widget_call_screen_24, {
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t screen = Call(ctx, base, widget_find_own_list, widget);
    if (screen != 0)
        return CallMethod(ctx, base, screen, 24);
    return kNone;
})

// Makes a new line in a list of a menu and sets it up.
//   In:  r3 the list
//        r4 settings: how the line looks
//   Out: r3 = the line, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248A3B0, widget_make_line, {
    const uint32_t list = ctx.r3.u32, settings = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Function 20 of a list makes a line of the right kind
    const uint32_t line = CallMethod(ctx, base, list, 80);
    if (line != 0)
    {
        // It becomes a part of the list, and its function 32 takes over how it looks
        Call(ctx, base, widget_add_child, list, line);
        CallMethod(ctx, base, line, 128, settings);
    }
    return line;
})

// Moves the animations of a part of a menu on, and those of all parts in it.
//   In:  r3 widget: the part
//        r4 the time
// (name unconfirmed)
H3_REPLACE_INT(8248AC58, widget_update_movements_of_all, {
    const uint32_t widget = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, widget_update_movements, widget, time);
    // +28 is the first part inside, +40 leads from there to the next one
    const uint32_t firstChild = Call(ctx, base, triple_value_get, widget + 28);
    if (firstChild == 0)
        return 0;
    for (uint32_t child = firstChild; child != 0; child = Call(ctx, base, triple_value_get, child + 40))
    {
        // Kind 8 is a screen: it moves its animations by itself
        if (Load32(child + 8) != 8)
            Call(ctx, base, widget_update_movements_of_all, child, time);
    }
    return ctx.r3.u32;
})

// Makes a part of a menu of the kind 4.
//   Out: r3 = the new part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(8248AEB8, picture_list_widget_new, {
    constexpr uint32_t kPlace = 0x82055F40;
    GuestFrame frame(ctx, base, 16);
    // Take memory for it; without memory it is left out
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 312u);
    if (memory == 0)
        return 0;
    Call(ctx, base, widget_create, memory, 4u);
    Call(ctx, base, record_104_clear, memory + 200);
    Store8(memory + 304, 0);
    Store32(memory, kPlace);
    return memory;
})

// Makes a part of a menu that has 416 bytes.
//   Out: r3 = the new part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(8248AFD8, widget_416_new, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 416u);
    if (memory != 0)
        return Call(ctx, base, player_figure_construct, memory);
    return 0;
})

// Finds the group (a part of the kind 3) that a part of a menu stands in. It can be the part itself.
//   In:  r3 widget: the part
//   Out: r3 = that group, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248B6D0, widget_find_outer_group, {
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Look outwards, from one part to the one that it stands in
    for (uint32_t outer = Call(ctx, base, triple_value_get, widget + 16); outer != 0; outer = Call(ctx, base, triple_value_get, outer + 16))
        if (Load32(outer + 8) == widgets::kGroup)
            return outer;
    // No group around it: perhaps it is one itself
    return Load32(widget + 8) == widgets::kGroup ? widget : 0u;
})

// Works out the rectangle that a part of a menu covers together with all parts in it.
//   In:  r3 widget: the part
//        r4 bounds: where to write the rectangle: {left, right, top, bottom}, 4 fractions
// (name unconfirmed)
H3_REPLACE_INT(8248B9F8, widget_get_bounds_with_children, {
    const uint32_t widget = ctx.r3.u32, bounds = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Begin with the part itself: its function 10 gives its rectangle
    CallMethod(ctx, base, widget, 40, bounds);
    const uint32_t firstChild = Call(ctx, base, triple_value_get, widget + 28);
    if (firstChild == 0)
        return bounds;
    // Make it larger so that each part fits in
    for (uint32_t child = firstChild; child != 0; child = Call(ctx, base, triple_value_get, child + 40))
    {
        // A screen (kind 8) in it doesn't count
        if (Load32(child + 8) == 8)
            continue;
        CallMethod(ctx, base, child, 44, frame.Address(0));
        // The smaller of the two first numbers. The original compares so that a number that isn't one (NaN) keeps the old edge
        const double firstEdge = Real(bounds);
        const double childFirstEdge = Real(frame.Address(0));
        double lowerFirst = childFirstEdge;
        if (!(firstEdge > childFirstEdge))
            lowerFirst = firstEdge;
        StoreFloat(bounds, lowerFirst);
        // The third number, then the second and the fourth one
        const double thirdEdge = Real(bounds + 8);
        const double childThirdEdge = Real(frame.Address(8));
        double lowerThird = childThirdEdge;
        if (!(thirdEdge > childThirdEdge))
            lowerThird = thirdEdge;
        StoreFloat(bounds + 8, lowerThird);
        const double secondEdge = Real(bounds + 4);
        const double childSecondEdge = Real(frame.Address(4));
        double upperSecond = childSecondEdge;
        if (secondEdge > childSecondEdge)
            upperSecond = secondEdge;
        StoreFloat(bounds + 4, upperSecond);
        const double fourthEdge = Real(bounds + 12);
        const double childFourthEdge = Real(frame.Address(12));
        double upperFourth = fourthEdge;
        if (!(fourthEdge > childFourthEdge))
            upperFourth = childFourthEdge;
        StoreFloat(bounds + 12, upperFourth);
    }
    return bounds;
})

// Hands a call on to the part of a menu that a part stands in: its function 29 (at +116). Parts that don't handle something themselves do that.
//   In:  r3 widget: the part
//        r4 second: the first argument; it and all others are only handed on
//   Out: r3 = what that function gives, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248BAF0, widget_call_parent_116, {
    const uint32_t widget = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t parentHolder = widget + 16;
    const uint32_t hasParent = Call(ctx, base, triple_value_get, parentHolder);
    // Without an outer part nothing happens
    if (hasParent != 0)
    {
        const uint32_t parent = Call(ctx, base, triple_value_get, parentHolder);
        return CallMethod(ctx, base, parent, 116, second);
    }
    return 0;
})

// Hands a call on to the part of a menu that a part stands in: its function 30 (at +120). Parts that don't handle something themselves do that.
//   In:  r3 widget: the part
//        r4 second: the first argument; it and all others are only handed on
//   Out: r3 = what that function gives, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248BB58, widget_call_parent_120, {
    const uint32_t widget = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t parentHolder = widget + 16;
    const uint32_t hasParent = Call(ctx, base, triple_value_get, parentHolder);
    // Without an outer part nothing happens
    if (hasParent != 0)
    {
        const uint32_t parent = Call(ctx, base, triple_value_get, parentHolder);
        return CallMethod(ctx, base, parent, 120, second);
    }
    return 0;
})

// Takes a part out of the part of a menu that it stands in.
//   In:  r3 parent: the outer part {.., +28 its first child}
//        r4 child: the part {.., +16 its parent, .., +40 the next one, +52 the one before}
// (name unconfirmed)
H3_REPLACE_INT(8248BC60, widget_remove_child, {
    const uint32_t parent = ctx.r3.u32, child = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t before = Call(ctx, base, triple_value_get, child + 52);
    const uint32_t next = Call(ctx, base, triple_value_get, child + 40);
    // Its two neighbours are joined to each other
    if (before != 0)
        Call(ctx, base, triple_reset, before + 40, next);
    if (next != 0)
        Call(ctx, base, triple_reset, next + 52, before);
    const uint32_t firstHolder = parent + 28;
    const uint32_t firstChild = Call(ctx, base, triple_value_get, firstHolder);
    // It was the first one
    if (firstChild == child)
        Call(ctx, base, triple_reset, firstHolder, next);
    return Call(ctx, base, triple_reset, child + 16, 0u);
})

// Finds the first part in a part of a menu that can be lit; the inner ones are asked first.
//   In:  r3 widget: the part
//   Out: r3 = the part that can be lit, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248BF08, widget_find_first_to_light, {
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstChild = Call(ctx, base, triple_value_get, widget + 28);
    uint32_t found = 0;
    if (firstChild != 0)
    {
        for (uint32_t child = firstChild; child != 0; child = Call(ctx, base, triple_value_get, child + 40))
        {
            // The first one that was found counts
            if (found != 0)
                return found;
            // Not into other screens (kind 8). The search calls itself for each part
            if (Load32(child + 8) != 8)
                found = Call(ctx, base, widget_find_first_to_light, child);
        }
        if (found != 0)
            return found;
    }
    // Nothing inside: perhaps the part itself can be lit
    const uint32_t canBeLit = CallMethod(ctx, base, widget, 56);
    if (True(canBeLit))
        return widget;
    return found;
})

// Finds the nearest part of a kind that stands before a part of a menu.
//   In:  r3 widget: the part
//        r4 the kind
//   Out: r3 = that part, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248C0C8, widget_find_before_of_kind, {
    const uint32_t widget = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // +52 leads to the part before, inside of the same outer part. Go on to the front until one of the kind is found
    for (uint32_t before = Call(ctx, base, triple_value_get, widget + 52); before != 0; before = Call(ctx, base, triple_value_get, before + 52))
        if (Load32(before + 8) == kind)
            return before;
    return 0;
})

// Finds the button that stands before a part of a menu. If asked, the button must also take a movement, otherwise it doesn't count.
//   In:  r3 widget: the part
//        r4 mustAsk: 1 to ask it
//   Out: r3 = the button, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248C178, widget_find_before_and_ask, {
    const uint32_t widget = ctx.r3.u32, mustAsk = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // 5 is the kind "button"
    const uint32_t beforeOfKind = Call(ctx, base, widget_find_before_of_kind, widget, 5u);
    if (beforeOfKind == 0)
        return 0;
    if (!True(mustAsk))
        return beforeOfKind;
    // Function 5 of the button: which of its movements is number 5? kNone: it has none
    const uint32_t movement = CallMethod(ctx, base, beforeOfKind, 20, 5u);
    if (movement == kNone)
        return 0;
    return beforeOfKind;
})

// How many letters a long text has room for.
//   Out: r3 = 1024
// (name unconfirmed)
H3_REPLACE_INT(8248D528, long_text_get_room, {
    return 1024;
})

// Gives a part for long texts its text. If asked it changes the text with the fonts first, so that the pictures of buttons and other
// fill-ins stand in it.
//   In:  r3 part: the part {.., +4 bits, .., +92 the drawn text, .., +2140 the text}
//        r4 the text, or 0
//        r5 mustFillIn: 1 to fill in the pieces
//        r6 owner: for whom
// (name unconfirmed)
H3_REPLACE_INT(8248D538, long_text_set, {
    const uint32_t part = ctx.r3.u32, text = ctx.r4.u32, mustFillIn = ctx.r5.u32, owner = ctx.r6.u32;
    // Bits of the part
    constexpr uint32_t kIsTooLong = 8, kHasSymbols = 16, kMustDivide = 32;
    GuestFrame frame(ctx, base, 2096);
    const uint32_t bitsBefore = Load32(part + 4);
    Store32(part + 4, bitsBefore & ~(kIsTooLong | kHasSymbols));
    // No text
    if (text == 0 || Load16(text) == 0)
    {
        Store16(part + 2140, 0);
        Store16(part + 92, 0);
        Store32(part + 4, bitsBefore & ~(kIsTooLong | kHasSymbols | kMustDivide));
        return part;
    }
    const uint32_t ownText = part + 2140;
    if (!True(mustFillIn))
    {
        // The text is used as it is. There is room for 1024 letters
        Call(ctx, base, wchar_string_copy_1024, ownText, text);
        uint32_t length = 0;
        while (length < 1024 && Load16(text + length * 2) != 0)
            ++length;
        Store32(part + 4, Load32(part + 4) | (length == 1024 ? kIsTooLong : 0) | kMustDivide);
        return ownText;
    }
    // Fill in the pieces. +0 of the frame gets 1 if the text is too long then
    const uint32_t filledText = frame.Address(16), isTooLong = frame.Address(0);
    Call(ctx, base, text_draw_with_fonts, text, filledText, 1024u, isTooLong, owner);
    Call(ctx, base, wchar_string_copy_1024, ownText, filledText);
    Store32(part + 4, (Load32(part + 4) & ~kIsTooLong) | (Load8(isTooLong) != 0 ? kIsTooLong : 0));
    // Special letters are filled in only when it is drawn
    const uint32_t hasSymbols = Call(ctx, base, wide_text_has_symbols, filledText);
    Store32(part + 4, (Load32(part + 4) & ~kHasSymbols) | (True(hasSymbols) ? kHasSymbols : 0) | kMustDivide);
    return hasSymbols;
})

// Works out how a long text is divided into lines, if it changed since the last time.
//   In:  r3 part: the part {.., +4 bits, +12 the font, .., +92 the divided text, .., +2140 the text}
//        r4 owner: for whom
// (name unconfirmed)
H3_REPLACE_INT(8248D6C0, long_text_prepare, {
    constexpr uint32_t kEmptyHolder = 0x820010B0, kTextDividerFunctions = 0x8204AE58;
    const uint32_t part = ctx.r3.u32, owner = ctx.r4.u32;
    GuestFrame frame(ctx, base, 2352);
    const uint32_t ownText = part + 2140;
    const uint32_t length = Call(ctx, base, wide_text_get_length, ownText);
    if (int32_t(length) <= 0)
        return length;
    const uint32_t text = frame.Address(272);
    Call(ctx, base, ustrncpy, text, ownText, 1024u);
    uint32_t result = text;
    uint32_t mustDivide = 1;
    if ((Load32(part + 4) & 0x10) != 0)
    {
        // Fill in the special letters
        const uint32_t replaced = Call(ctx, base, text_replace_special_characters, owner, frame.Address(272), 1024u);
        result = replaced;
        mustDivide = (uint32_t(uint8_t(replaced)) != 0 ? 1u : 0u);
    }
    if (!True(mustDivide))
        return result;
    const uint32_t dividedText = part + 92;
    // The same as before: nothing to do
    const uint32_t difference = Call(ctx, base, game_wcsncmp, dividedText, frame.Address(272), 1024u);
    if (difference == 0)
        return 0;
    // Something that measures the text instead of drawing it
    Call(ctx, base, text_drawer_prepare, frame.Address(16));
    Store32(frame.Address(16), kTextDividerFunctions);
    Call(ctx, base, font_lock_holder_create, frame.Address(0));
    const uint32_t isDivided = Call(ctx, base, text_draw, frame.Address(16), frame.Address(0), frame.Address(272), Load32(part + 12));
    if (True(isDivided))
        Call(ctx, base, wchar_string_copy_1024, dividedText, frame.Address(272));
    Store32(frame.Address(0), kEmptyHolder);
    return Call(ctx, base, font_lock_release, frame.Address(4));
})

// The end of another small thing that belongs to a menu.
//   In:  r3 the thing
//        r4 flags: bit 0: also free its memory
// (name unconfirmed)
H3_REPLACE_INT(8248DFF8, menu_thing_end_3, {
    constexpr uint32_t kPlace = 0x8204FD54;
    const uint32_t thing = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(thing, kPlace);
    if ((flags & 1) != 0)
    {
        // Each menu thing is taken from the program's own heap, so it goes back there
        const uint32_t result = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, result, 0u, thing);
    }
    return thing;
})

// Does the screen with the players show those of the group, and nothing hinders it?
//   In:  r3 the screen
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8248E200, roster_screen_shows_others, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(screen + 6796) == 0)
        return 0;
    const uint32_t result = CallMethod(ctx, base, screen, 188);
    if (!True(result))
        return 1;
    return 0;
})

// A message that opens the screen with the players tells it what to show.
//   In:  r3 the message
//        r4 the screen
// (name unconfirmed)
H3_REPLACE_INT(8248E250, roster_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    Store8(screen + 6796, Load8(message + 60));
    return ctx.r3.u32;
})

// How many lines the list of players has.
//   In:  r3 the list
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8248E260, roster_get_line_count, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 14072);
})

// Fills the list of players again. Which players it takes depends on its kind: 1 and 2 those of the game, 3 and 4 those of the group.
//   In:  r3 list: the list {.., +268 its kind}
// (name unconfirmed)
H3_REPLACE_INT(8248E420, roster_refill, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Load32(list + 268);
    uint32_t answer = 0;
    // 3 and 4: the players of the group. Another kind has no list
    if (kind == 1 || kind == 2)
    {
        // 1 and 2: the players of the game
        const uint32_t isMultiplayer = Call(ctx, base, roster_kind_is_multiplayer, kind);
        return Call(ctx, base, roster_collect_lines, list, 0u, isMultiplayer);
    }
    answer = kind;
    if (kind == 3 || kind == 4)
        return Call(ctx, base, roster_collect_lines, list, 1u, 0u);
    return answer;
})

// Tells which columns the list of players has: 14 of them, by number. roster_get_number_2 and roster_get_text give what stands in them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = 0x10016, one of the columns
// (name unconfirmed)
H3_REPLACE_INT(8248EEB0, roster_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // Each column goes behind the last one, and the count grows by one. The original does this with a little helper each time
    Store32(countAt, 0);
    AddColumns(columns, countAt, { menu::kPlayerRowType });
    // The place of the player in the game
    AddColumns(columns, countAt, { menu::kPlayerIndex });
    // The place of the player among the network's players
    AddColumns(columns, countAt, { menu::kNetworkPlayerIndex, menu::kTeamColor });
    // 278 is a column with a yes or no
    AddColumns(columns, countAt, { names::kTeam, menu::kBaseColor });
    // Which controller, if they play at this console
    AddColumns(columns, countAt, { menu::kControllerIndex, menu::kVoiceOutput });
    // And the columns with texts
    AddColumns(columns, countAt, { menu::kConnectivityRating, names::kPlayerName });
    // Place, points, points of this round and the four letters of the service tag
    AddColumns(columns, countAt, { menu::kPlace, menu::kScore, menu::kRoundScore, menu::kServiceTag });
    return menu::kControllerIndex;
})

// Looks up a number in the list of players. The columns with texts are in roster_get_text.
//   In:  r3 list: the list {.., +272 the lines, 552 bytes each, .., +14072 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 numberAt: where to put the number
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8248F040, roster_get_number_2, {
    constexpr uint32_t kDead = 69;  // the game's number of the name "dead"
    constexpr uint32_t kLines = 272, kLineBytes = 552, kLineCount = 14072;
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // A line that doesn't exist has no numbers
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + kLineCount)))
        return 0;
    const uint32_t entry = list + kLines + line * kLineBytes;
    uint32_t number;
    switch (column)
    {
    case menu::kPlayerRowType: number = Load32(entry); break;
    case menu::kPlayerIndex: number = Load32(entry + 4); break;
    case menu::kNetworkPlayerIndex: number = Load32(entry + 8); break;
    case menu::kBaseColor: number = Load32(entry + 236); break;
    case menu::kTeamColor: number = Load32(entry + 240); break;
    case names::kTeam: number = Load8(entry + 244); break;
    case menu::kControllerIndex: number = Load32(entry + 248); break;
    case menu::kVoiceOutput: number = Load32(entry + 252); break;
    case menu::kConnectivityRating: number = Load32(entry + 256); break;
    // Two that the menus ask for, though roster_get_columns doesn't name them: is the player dead, or has the player left the game?
    case kDead: number = Load8(entry + 548); break;
    case names::kLeft: number = Load8(entry + 549); break;
    default: return 0;
    }
    Store32(numberAt, number);
    return 1;
})

// Looks up a text in the list of players.
//   In:  r3 the list, 552 bytes for each line
//        r4 line: which line
//        r5 column: which column
//        r6 textAt: where to put the text
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8248F198, roster_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 14072)))
        return 0;
    // The columns 0x103D1 and 0x105BF
    if (int32_t(column) > int32_t(menu::kPlace))
    {
        // The other columns of the line.
        if (column == menu::kScore)
        {
            const uint32_t lineOffset = line * 552;
            const uint32_t entry = lineOffset + list;
            Call(ctx, base, wchar_string_copy_1024, textAt, entry + 628);
            return 1;
        }
        if (column == menu::kRoundScore)
        {
            const uint32_t lineOffset = line * 552;
            const uint32_t entry = lineOffset + list;
            Call(ctx, base, wchar_string_copy_1024, textAt, entry + 724);
            return 1;
        }
    }
    // The other columns with texts
    else
    {
        if (column == menu::kPlace)
        {
            // One of the texts of the line.
            const uint32_t lineOffset = line * 552;
            const uint32_t entry = lineOffset + list;
            Call(ctx, base, wchar_string_copy_1024, textAt, entry + 532);
            return 1;
        }
        if (column == names::kPlayerName)
        {
            const uint32_t nameOffset = line * 552;
            const uint32_t entry = nameOffset + list;
            Call(ctx, base, wchar_string_copy_1024, textAt, entry + 314);
            return 1;
        }
        // One of the texts of the line.
        if (column == menu::kServiceTag)
        {
            const uint32_t lineOffset = line * 552;
            const uint32_t entry = lineOffset + list;
            Call(ctx, base, wchar_string_copy_1024, textAt, entry + 410);
            return 1;
        }
    }
    return 0;
})

// Gives the 30 bytes that say which player a line shows. Only lines of the kind 0 show a player.
//   In:  r3 the list, 552 bytes for each line
//        r4 line: which line
//        r5 idAt: where to put them
//   Out: r3 = 1 if there are some
// (name unconfirmed)
H3_REPLACE_INT(8248F250, roster_get_player_id, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, idAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Only for lines that exist
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 14072)))
        return 0;
    const uint32_t lineOffset = line * 552;
    const uint32_t lineEntry = lineOffset + list;
    if (Load32(lineEntry + 272) != 0)
        return 0;
    Call(ctx, base, memory_copy, idAt, lineEntry + 284, 30u);
    return 1;
})

// Compares the names of two lines of the list of players, to sort them.
//   In:  r3 first: the first line
//        r4 second: the second one
//   Out: r3 = less than 0, 0 or more than 0
// (name unconfirmed)
H3_REPLACE_INT(8248F4C8, roster_compare_names, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    return Call(ctx, base, game_wcscmp, first + 42, second + 42);
})

// Makes the list of players of the screen that shows them.
//   In:  r3 screen: the screen {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(8248F4D8, roster_screen_make_list, {
    constexpr uint32_t kPlace = 0x82001DE0;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 0x3700u);
    if (list == 0)
        return 0;
    const uint32_t controller = Call(ctx, base, widget_get_controller, screen);
    Store32(list, kPlace);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list + 268, 0);
    // 25 lines without a text
    for (uint32_t i = 0; i < 25; ++i)
    {
        const uint32_t at = list + 410 + i * 552;
        Store16(at - 96, 0);
        Store16(at, 0);
        Store16(at + 122, 0);
        Store16(at + 218, 0);
        Store16(at + 314, 0);
    }
    Store32(list + 14072, 0);
    Store32(list + 14076, controller);
    Call(ctx, base, memory_fill, list + 272, 0u, 0x35E8u);
    const uint32_t isReady = CallMethod(ctx, base, list, 4, menu::kScoreboard);
    // The screen keeps it
    return KeepList(ctx, base, screen, list, isReady);
})

// Opens the screen with the players. In a multiplayer game it shows those of the game, otherwise the group.
//   In:  r3 the screen
// (name unconfirmed)
H3_REPLACE_INT(8248F600, roster_screen_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t openResult = Call(ctx, base, screen_open_with_script, screen);
    // Is there a level, and is it more than the menu?
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isInGame = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    // In a multiplayer game (kind 2): 1 the players of the game, 2 the same in a film. Otherwise 3: the players of the group
    if (isInGame)
    {
        const uint32_t kind = Load32(game + 16) != 2 ? 3u : True(Call(ctx, base, game_is_playback)) ? 2u : 1u;
        Call(ctx, base, roster_screen_set_kind, screen, kind);
    }
    // +220: no part of the screen has the light yet. What +249 means isn't known
    Store8(screen + 220, 1);
    Store8(screen + 249, 0);
    return isInGame ? screen : openResult;
})

// Chooses which players the screen with the players shows.
//   In:  r3 the screen
//        r4 kind: 1 to 4
// (name unconfirmed)
H3_REPLACE_INT(8248F6C8, roster_screen_set_kind, {
    const uint32_t screen = ctx.r3.u32, kind = ctx.r4.u32;
    // Not without lists (+404 on, as many as +532 says)
    if (int32_t(Load32(screen + 532)) <= 0)
        return ctx.r3.u32;
    // Look for its list of players
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(screen + 532)); ++index)
    {
        const uint32_t at = screen + 404 + index * 4;
        if (Load32(Load32(at) + 4) != menu::kScoreboard)
            continue;
        const uint32_t list = Load32(((index + 101) << 2) + screen);
        if (list == 0)
            return ctx.r3.u32;
        // The screen and the list both remember which players they show
        Store32(screen + 6792, kind);
        Store32(list + 268, kind);
        return ctx.r3.u32;
    }
    return ctx.r3.u32;
})

// Keeps the screen with the players up to date: which parts are seen, and the help text below.
//   In:  r3 screen: the screen {.., +6792 which players it shows, +6796 a player is chosen}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(8248F730, roster_screen_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    // If a player is chosen but the screen takes no button (its function 47), a part of it has the light (+220). What +249 means isn't known
    const auto PartHasLight = [&] { return Load8(screen + 6796) != 0 && !True(CallMethod(ctx, base, screen, 188)); };
    Store8(screen + 220, PartHasLight() ? 0 : 1);
    Store8(screen + 249, PartHasLight() ? 1 : 0);
    // The message, the buttons and the lines
    Call(ctx, base, roster_screen_update_message, screen);
    Call(ctx, base, roster_screen_fill_lines, screen);
    Call(ctx, base, roster_screen_update_buttons, screen);
    const auto CanShowTeams = [&] {
        const uint32_t kind = Load32(screen + 6792), controller = Call(ctx, base, widget_get_controller, screen);
        return Call(ctx, base, roster_can_show_teams, screen, controller, kind);
    };
    const auto IsMultiplayer = [&] { return Call(ctx, base, roster_kind_is_multiplayer, Load32(screen + 6792)); };
    const auto ShowText = [&](uint32_t name, uint32_t isShown) {
        const uint32_t text = Call(ctx, base, widget_find_child, screen, widgets::kText, name);
        return text != 0 ? Call(ctx, base, widget_set_visible, text, isShown) : 0;
    };
    // Which of two texts for the points is shown
    Call(ctx, base, screen_change_shown_part, screen, 0u, True(CanShowTeams()) ? menu::kRoundScore : menu::kScore);
    // The list gets the light if nothing has it
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoreboard);
    if (list != 0 && !True(CallMethod(ctx, base, list, 60)))
        Call(ctx, base, list_go_to_data_line, screen, list, 0u, 0u, 0u);
    // Which texts are seen
    ShowText(menu::kScore, IsMultiplayer());
    ShowText(menu::kRoundScore, CanShowTeams());
    const uint32_t shown = ShowText(menu::kMessage, IsMultiplayer());
    // The title: 1 the players of the game, 2 the same in a film, 3 the players of the group, 4 the same in a film
    const uint32_t kind = Load32(screen + 6792);
    if (kind < 1 || kind > 4)
        return shown;
    const bool isGroup = kind >= 3, isFilm = (kind == 2 || kind == 4) && True(Call(ctx, base, roster_screen_shows_others, screen));
    const uint32_t title = isGroup ? (isFilm ? menu::kSessionFilm : menu::kSession) : (isFilm ? menu::kGameFilm : menu::kGame);
    return Call(ctx, base, widget_give_to_child, screen, names::kTitle, title);
})

// Writes the message of the game for a player into the screen with the players, such as who killed them.
//   In:  r3 the screen
// (name unconfirmed)
H3_REPLACE_INT(8248F9B8, roster_screen_update_message, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 544);
    // Only multiplayer games have such messages
    const uint32_t isMultiplayer = Call(ctx, base, roster_kind_is_multiplayer, Load32(screen + 6792));
    uint32_t last = 0;
    if (!True(isMultiplayer))
        return isMultiplayer;
    const uint32_t child = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kMessage);
    // The part that shows the message.
    if (child == 0)
        return 0;
    const uint32_t controller = Call(ctx, base, widget_get_controller, screen);
    // 255: the screen belongs to no single controller
    if (controller == 255)
    {
        uint32_t users = kConsoleUsers;
        uint32_t userPlayer = kUserPlayer;
        // It belongs to all: take the first user who has a player
        while (true)
        {
            const uint32_t playerB = SignedShort(userPlayer);
            if (playerB == kNone)
            {
                // 2512 bytes for each user; there are 4 of them
                const uint32_t nextUser = userPlayer + 2512;
                if (int32_t(nextUser) >= int32_t(users + 0x2742))
                    return playerB;
                userPlayer = nextUser;
                continue;
            }
            const uint32_t screenMessage2 = Call(ctx, base, player_get_screen_message, playerB, frame.Address(0), 0u, 0u);
            if (!True(screenMessage2))
                return screenMessage2;
            return CallMethod(ctx, base, child, 140, frame.Address(0));
        }
    }
    else
    {
        // The screen belongs to one user
        const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
        const uint32_t player = SignedShort(kUserPlayer + firstController * 2512);
        last = player;
        if (player != kNone)
        {
            const uint32_t screenMessage = Call(ctx, base, player_get_screen_message, player, frame.Address(0), 0u, 0u);
            last = screenMessage;
            if (True(screenMessage))
                return CallMethod(ctx, base, child, 140, frame.Address(0));
        }
    }
    return last;
})

// Moves a part of a menu and all parts in it.
//   In:  r3 the screen
//        r4 the part
//        r5 right: how far to the right
//        r6 down: how far down
// (name unconfirmed)
H3_REPLACE_INT(82490910, screen_move_part, {
    const uint32_t screen = ctx.r3.u32, part = ctx.r4.u32, right = ctx.r5.u32, down = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    Call(ctx, base, memory_copy, frame.Address(16), part + 80, 112u);
    // The parts in it
    // 112 bytes of settings: +48 and +52 are where the part stands
    const double oldRight = Real(frame.Address(64));
    StoreFloat(frame.Address(64), Single(ToReal(right) + oldRight));
    StoreFloat(frame.Address(68), Single(ToReal(down) + Real(frame.Address(68))));
    Call(ctx, base, menu_part_set_settings, part, frame.Address(16), 0u);
    const uint32_t firstChild = Call(ctx, base, triple_value_get, part + 28);
    if (firstChild == 0)
        return 0;
    // The function calls itself for each part inside
    for (uint32_t child = firstChild; child != 0; child = Call(ctx, base, triple_value_get, child + 40))
        Call(ctx, base, screen_move_part, screen, child, right, down);
    return ctx.r3.u32;
})

// A line of the list of players was pressed: opens the menu for that player.
//   In:  r3 the screen
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 list: the list on the screen
//        r7 data: the list of players
//   Out: r3 = 1 if a menu opened
// (name unconfirmed)
H3_REPLACE_INT(824909D0, roster_screen_press_line, {
    constexpr uint32_t kGetLineNumber = 20, kGetNumber = 44;  // methods of the list on the screen, and of the list of players
    constexpr uint32_t kPlayerBytes = 880;
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    // Only the list of players has a menu for a line
    if (listName != menu::kScoreboard)
        return 0;
    const uint32_t playerAt = frame.Address(0), memberAt = frame.Address(4);
    Store32(playerAt, kNone);
    Store32(memberAt, kNone);
    // One of the numbers of the line that has the light, or kNone
    const auto Number = [&](uint32_t what, uint32_t at) {
        const uint32_t line = CallMethod(ctx, base, list, kGetLineNumber);
        return True(CallMethod(ctx, base, data, kGetNumber, line, what, at)) ? Load32(at) : kNone;
    };
    // A player of the running game, or otherwise one of the group: each has a description of the player
    uint32_t description = 0;
    if (const uint32_t player = Number(menu::kPlayerIndex, playerAt); player != kNone)
        description = TlsElement(ctx, kPlayers, player, kPlayerBytes) + 8;
    else if (const uint32_t member = Number(menu::kNetworkPlayerIndex, memberAt); member != kNone)
        description = Call(ctx, base, network_session_get_player_entry, member);
    if (description == 0)
        return 0;
    const uint32_t isOpen =
        Call(ctx, base, roster_screen_open_player_menu, screen, Load32(event + menu_events::kController), description);
    return True(isOpen) ? isOpen : 0;
})

// Opens the menu with what can be done with a player: look at the profile, mute and so on.
//   In:  r3 the screen
//        r4 controller: whose controller
//        r5 player: the other player
//   Out: r3 = 1 if it opened
// (name unconfirmed)
H3_REPLACE_INT(82490B20, roster_screen_open_player_menu, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32, player = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t localPlayer = Call(ctx, base, session_find_local_player, controller);
    if (localPlayer == kNone)
        return 0;
    const uint32_t playerEntry = Call(ctx, base, network_session_get_player_entry, localPlayer);
    if (playerEntry != 0 && player != 0)
    {
        const uint32_t clamped = Call(ctx, base, output_user_count_clamped);
        const uint32_t chosen = int32_t(clamped) > 1 ? menu::kScoreboardPlayerSelectSplitscreen : menu::kScoreboardPlayerSelect;
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 360u);
        // Make the menu
        if (memory != 0)
        {
            const uint32_t above = Load32(screen + 64);
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            const uint32_t newPageMessage = Call(ctx, base, player_page_message_new, memory, chosen, controller, window, above, playerEntry,
                player);
            if (newPageMessage != 0)
            {
                Store32(newPageMessage + 48, Load32(screen + 200));
                Call(ctx, base, menu_message_post, newPageMessage);
                return 1;
            }
        }
    }
    else
    {
        // It isn't possible: only a sound
        Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
    }
    return 0;
})

// Does the list of players show those of a multiplayer game?
//   In:  r3 kind: the list's kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82490ED0, roster_kind_is_multiplayer, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (kind != 1 && kind != 2)
        return 0;
    const uint32_t isInProgress = Call(ctx, base, game_in_progress);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (True(isInProgress) && Load32(TlsSlot(ctx, kGame) + 16) == 2)
        return 1;
    return 0;
})

// Can the screen with the players show teams? Only in a game with more than one team; if this console has a player the player's team
// counts as well.
//   In:  r4 controller: the user
//        r5 kind: the list's kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82490F48, roster_can_show_teams, {
    const uint32_t controller = ctx.r4.u32, kind = ctx.r5.u32;
    // the rules of the match in the state of the game; +262 (byte) is how many teams there are
    constexpr uint32_t kControllers = 4, kMultiplayer = 2, kMatch = 568;
    GuestFrame frame(ctx, base, 32);
    // Are there teams? And does this list show players of the match?
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool hasTeams = Load32(game + 16) == kMultiplayer && int32_t(uint32_t(Load8(game + kMatch + 262))) > 1;
    const uint32_t canShow = hasTeams && True(Call(ctx, base, roster_kind_is_multiplayer, kind)) ? 1 : 0;
    if (controller >= kControllers)
        return canShow;
    const uint32_t player = SignedShort(kUserPlayer + controller * 2512);
    if (player == kNone)
        return canShow;
    // If two or more players share the screen there is no room for them
    const uint32_t parts = frame.Address(0), part = frame.Address(4);
    Store32(parts, 0);
    Store32(part, 0);
    Call(ctx, base, user_get_screen_parts, player, parts, part);
    return int32_t(Load32(parts)) <= 1 ? canShow : 0;
})

// A message that opens the question to boot a player tells it who both players are, 8 bytes each.
//   In:  r3 the message
//        r4 the screen
// (name unconfirmed)
H3_REPLACE_INT(82491250, boot_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    CopyBytes(screen + 6792, message + 60, 8);
    // The one who can be booted
    CopyBytes(screen + 6800, message + 68, 8);
    return ctx.r3.u32;
})

// Opens the question whether to throw a player who killed their own friend out of the game.
//   In:  r3 the screen
// (name unconfirmed)
H3_REPLACE_INT(82491318, boot_screen_open, {
    constexpr uint32_t kBetrayerNameWord = 0x8204EC90, kBootFillInName = 0x82491818;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    AddFillIn(ctx, base, screen, kBetrayerNameWord, kBootFillInName);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    // Remember for whom it is open
    if (!True(isPlayback))
    {
        Store8(kBootIsAsked + firstController, 1);
        Store32(kBootQuestionTime, 0);
    }
    return isPlayback;
})

// Closes the question whether to throw a player out, and remembers when.
//   In:  r3 screen: the screen {.., +6808 the player was thrown out}
// (name unconfirmed)
H3_REPLACE_INT(824913D8, boot_screen_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Closed without throwing anybody out: the time is kept, so that the question doesn't come again at once
    if (Load8(screen + 6808) == 0)
    {
        const uint32_t isPlayback = Call(ctx, base, game_is_playback);
        if (!True(isPlayback))
        {
            const uint32_t milliseconds = Call(ctx, base, system_milliseconds);
            Store32(kBootQuestionTime, milliseconds);
        }
    }
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    // This user isn't asked any more
    if (!True(isPlayback))
        Store8(kBootIsAsked + firstController, uint32_t(uint8_t(isPlayback)));
    return Call(ctx, base, screen_close_and_free, screen);
})

// The X button in the question whether to throw a player out asks once more to be certain.
//   In:  r3 the screen
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(82491460, boot_screen_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kX)
    {
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
        // Make the second question
        if (memory == 0)
            return 1;
        const uint32_t above = Load32(screen + 64);
        const uint32_t controller = Load32(event + menu_events::kController);
        const uint32_t window = Call(ctx, base, screen_get_window, screen);
        const uint32_t question = Call(ctx, base, question_request_construct, memory, controller, window, menu::kTopMost,
            questions::kConfirmBootBetrayer, above);
        if (question != 0)
        {
            Store32(question + 48, Load32(screen + 200));
            Call(ctx, base, menu_message_post, question);
        }
        return 1;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// The answer to the second question of the screen that throws a player out.
//   In:  r3 the screen
//        r4 the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(82491520, boot_screen_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(answer + 28) == questions::kConfirmBootBetrayer)
    {
        // Yes: throw the player out, and close the screen (its function 48)
        if (Load32(answer + 24) == 0)
        {
            Call(ctx, base, boot_screen_throw_out, screen);
            CallMethod(ctx, base, screen, 192, 0u, 1u);
        }
        return 1;
    }
    // Another question: one that leaves the game
    if (Load32(answer + 28) != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    if (Load32(answer + 24) == 0)
        Call(ctx, base, user_begin_sign_in_check, Load32(answer + 16));
    return 1;
})

// Throws the player out of the game who killed a friend. In a network game the leading console gets a message.
//   In:  r3 screen: the screen {.., +6792 who asks for it, 8 bytes, +6800 who has to go, 8 bytes}
// (name unconfirmed)
H3_REPLACE_INT(824915E0, boot_screen_throw_out, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kBootEventData = 0x82808E3C;
    constexpr uint32_t kAsker = 6792, kTraitor = 6800, kIsDone = 6808;                                          // on the screen
    constexpr uint32_t kEntrySize = 36, kEntryCount = 56, kEntries = 68, kViews = 0xB0A8, kBootPlayer = 27;     // in a table; in the world; an event
    GuestFrame frame(ctx, base, 48);
    // The handle of a player from their place in the table, or kNone if they are gone
    const auto HandleOf = [&](uint32_t place) {
        const uint32_t players = TlsSlot(ctx, kPlayers);
        if (place == kNone || int32_t(place) < 0 || int32_t(place) >= int32_t(Load32(players + kEntryCount)))
            return kNone;
        const uint32_t salt = Load16(Load32(players + kEntries) + place * Load32(players + kEntrySize));
        return salt != 0 ? salt << 16 | place : kNone;
    };
    // Are both still in the game?
    const uint32_t askerPlace = Call(ctx, base, lobby_find_player, screen + kAsker), traitorPlace = Call(ctx, base, lobby_find_player,
        screen + kTraitor);
    const uint32_t asker = HandleOf(askerPlace), traitor = HandleOf(traitorPlace);
    if (asker == kNone || traitor == kNone)
        return traitorPlace;
    const uint32_t mayBeBooted = Call(ctx, base, player_may_be_booted);
    if (!True(mayBeBooted))
        return mayBeBooted;
    // Remember when, and that there was one more
    uint32_t answer = Call(ctx, base, game_is_playback);
    if (!True(answer))
    {
        const uint32_t bootings = Call(ctx, base, game_state_read_at_60);
        Store32(kLastBooting, Call(ctx, base, system_milliseconds));
        answer = Call(ctx, base, game_state_write_at_60, bootings + 1);
    }
    // The host does it itself. All others ask the host
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        answer = Call(ctx, base, player_throw_out, traitor);
    }
    else
    {
        const uint32_t event = frame.Address(0), world = Load32(kSimulationWorld), kind = Load32(world + 8);
        Store32(event, traitor & 0xFFFF);
        Store32(event + 4, asker & 0xFFFF);
        if (kind == h3::native::simulation_world::kDistributedHost || kind == h3::native::simulation_world::kDistributedClient)
            answer = Call(ctx, base, event_make, Load32(world + 4) + kViews, kBootPlayer, 0u, 0u, kNone, 8u, event, Load32(kBootEventData));
    }
    Store8(screen + kIsDone, 1);
    return answer;
})

// Writes the name of the player who can be thrown out into a text.
//   In:  r3 screen: the screen {.., +6800 who it is, 8 bytes}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if the player was found
// (name unconfirmed)
H3_REPLACE_INT(82491818, boot_fill_in_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // A walk through the table of players: {+0 the player, +4 the table, +8 and +12 where it is}
    const uint32_t players = frame.Address(0);
    Store32(players + 12, kNone);
    Store32(players + 8, kNone);
    Store32(players + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, players)))
    {
        // +8 is the number of the player's account; +280 their name
        const uint32_t player = Load32(players);
        if (CompareBytes(player + 8, screen + 6800, 8) != 0)
            continue;
        CopyText(text, player + 280, size);
        return 1;
    }
    return 0;
})

// The physics' stand-ins for characters aren't used any more: the old level is over.
H3_REPLACE_INT(821031C0, havok_proxies_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kPhysicsProxies) + 41, 0);
    return ctx.r3.u32;
})

// Gives back the piece of the game's state in the thread's slot 416, that of the physics' stand-ins for characters.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(821032B8, slot_416_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kPhysicsProxies + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(821044D4, game_do_nothing_1, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82107FCC, game_do_nothing_2, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82108624, game_do_nothing_3, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8210EE1C, game_do_nothing_4, {
    return ctx.r3.u32;
})

// Does an object have a part that is in use, with a thing in it, and that isn't switched off?
//   In:  r3 the object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8210EE20, object_has_live_child_part, {
    const uint32_t object = ctx.r3.u32;
    const uint32_t data = Data(ctx, object);
    // +336: where the object's list of parts with a life of their own begins, seen from the object
    const uint32_t partOffset = SignedShort(data + 336);
    uint32_t yes = 1;
    const uint32_t liveParts = partOffset + data;
    // +69 it is in use, +52 the thing in it, +62 its highest bit: it is switched off
    if (Load8(liveParts + 69) == 0 || Load32(liveParts + 52) == kNone || Load16(liveParts + 62) >= 0x8000)
        yes = 0;
    return uint32_t(uint8_t(yes));
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82110CFC, game_do_nothing_5, {
    return ctx.r3.u32;
})

// Gives back the piece of the game's state in the thread's slot 288.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82112C48, slot_288_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kRecyclingVolumes + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Gives back the piece of the game's state in the thread's slot 316.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(821159E0, slot_316_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kImpactGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Gives a user a text in their display, or takes it away.
//   In:  r3 user: which user, 0 to 3
//        r4 the text, or 0 for none
// (name unconfirmed)
H3_REPLACE_INT(82118DD8, hud_set_user_text, {
    const uint32_t user = ctx.r3.u32, text = ctx.r4.u32;
    if (user > 3)
        return user;
    // 0x2880 bytes for each user: +3848 there is a text, +3850 the text, 256 letters
    const uint32_t display = TlsSlot(ctx, tls::kChudUserData) + user * 0x2880;
    Store8(display + 3848, text != 0 ? 1 : 0);
    if (text != 0)
        CopyText(display + 3850, text, 256);
    return user;
})

// Makes room for data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(821194C0, state_allocate_unnamed, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, campaign_metagame_take_state, handle, name, kPlace, size);
})

// Takes a flag of the level out of the arrows that show the way, for all users.
//   In:  r3 the team, or 0xFFFF
//        r4 the flag
// (name unconfirmed)
H3_REPLACE_INT(82491A20, hud_nav_points_remove_flag, {
    const uint32_t team = ctx.r3.u32, flag = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (int16_t(team) == -1 || int16_t(flag) == -1)
        return 0;
    // Each user has up to 16 arrows (the count is at +8060): the number of the flag, 2 bytes each, and a height
    for (uint32_t user = 0; user < 4; ++user)
    {
        const uint32_t countAt = TlsSlot(ctx, tls::kChudUserData) + user * 0x2880 + 8060, flags = countAt - 48, heights = countAt - 32;
        const auto Last = [&] { return Load32(countAt) - 1; };
        for (uint32_t arrow = 0; int32_t(arrow) < int32_t(Load32(countAt)); ++arrow)
        {
            if (SignedShort(flags + arrow * 2) != Signed16(flag))
                continue;
            // The last one takes its place
            if (int32_t(arrow) < int32_t(Last()))
            {
                Store16(flags + arrow * 2, Load16(flags + Last() * 2));
                StoreFloat(heights + arrow * 4, Real(heights + Last() * 4));
            }
            Store32(countAt, Last());
        }
    }
    return 0;
})

// Makes an entry for a file in a list of the menus: what is known about the file, and its name.
//   In:  r3 entry: the entry {functions, .., +8 kind, +12, +16 where the file is, +20 three bytes, +24 what is known about it, 376 bytes}
//        r4 kind: 2 a map, 3 rules, 5 a film, 0 a mission, or -1 for an empty entry
//        r5 name: its name
//        r6 description: its description, 128 letters at most
//        r7 fifth: kept at +12; what it means isn't known here
//        r8 place: where the file is, or -1
// (name unconfirmed)
H3_REPLACE_INT(82491D68, listed_file_construct, {
    const uint32_t entry = ctx.r3.u32, kind = ctx.r4.u32, name = ctx.r5.u32, description = ctx.r6.u32, fifth = ctx.r7.u32, place = ctx.r8.u32;
    constexpr uint32_t kListedFileFunctions = 0x82056C64;
    GuestFrame frame(ctx, base, 288);
    Store32(entry + 8, kind);
    Store8(entry + 20, 1);
    Store32(entry + 12, fifth);
    Store32(entry + 16, place);
    Store32(entry, kListedFileFunctions);
    Store8(entry + 21, 0);
    Store8(entry + 22, 0);
    // What is known about the file, with its description
    Call(ctx, base, saved_file_make_head, frame.Address(0), kNone, kNone, name, description, 0u, 0u);
    Call(ctx, base, stored_head_make_long, entry + 24, frame.Address(0));
    // The description once more, as the head has room for shorter letters only
    CopyText(entry + 64, description, 128);
    return entry;
})

// Gives a copy of what is known about a file in a list.
//   In:  r3 the question
//        r4 to: where to put it, 376 bytes
//   Out: r3 = where it was put
// (name unconfirmed)
H3_REPLACE_INT(82491E58, listed_file_copy_description, {
    const uint32_t question = ctx.r3.u32, to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, to, question + 24, 376u);
    return to;
})

// A message that opens a screen tells it which choice comes first, if the screen has none yet.
//   In:  r3 the message
//        r4 the screen
// (name unconfirmed)
H3_REPLACE_INT(82491E98, screen_message_set_choice, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    if (Load8(screen + 6788) != 0)
        return ctx.r3.u32;
    Store32(screen + 6792, Load32(message + 60));
    return ctx.r3.u32;
})

// Sets up a part of a menu that shows a picture from a file or from the internet. It begins as a part for texts and gets other functions.
//   In:  r3 the part
// (name unconfirmed)
H3_REPLACE_INT(82491EB0, picture_widget_create_2, {
    constexpr uint32_t kPictureWidgetFunctions = 0x8204EDD8;
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, text_widget_create, part);
    // No picture yet: +288 which one, +300 which file, the others belong to the loading
    Store32(part + 288, kNone);
    Store32(part, kPictureWidgetFunctions);
    Store32(part + 292, 0);
    Store32(part + 296, 0);
    Store32(part + 300, kNone);
    Store32(part + 304, 0);
    Store32(part + 308, 0);
    Store32(part + 312, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, part + 596, 0u, 256u);
    Call(ctx, base, memory_fill, part + 852, 0u, 256u);
    return part;
})

// Closes a part of a menu that shows a picture, and lets go of the picture.
//   In:  r3 the part
// (name unconfirmed)
H3_REPLACE_INT(82491F30, picture_widget_close, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, widget_close, part);
    return Call(ctx, base, picture_widget_drop, part);
})

// Looks up the number at +76 of the picture that a part of a menu shows.
//   In:  r3 the part
//   Out: r3 = the number, or 0 without a picture
// (name unconfirmed)
H3_REPLACE_INT(82492078, picture_widget_get_76, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, dynamic_picture_get, kDynamicPictures, Load32(part + 288));
    if (result != 0)
        return Load32(result + 76);
    return 0;
})

// Looks up the number at +80 of the picture that a part of a menu shows.
//   In:  r3 the part
//   Out: r3 = the number, or 0 without a picture
// (name unconfirmed)
H3_REPLACE_INT(824920C8, picture_widget_get_80, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, dynamic_picture_get, kDynamicPictures, Load32(part + 288));
    if (result != 0)
        return Load32(result + 80);
    return 0;
})

// Shows the same picture as another part of a menu does.
//   In:  r3 the part
//        r4 other: the other one
// (name unconfirmed)
H3_REPLACE_INT(82492550, picture_widget_show_same, {
    const uint32_t part = ctx.r3.u32, other = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, picture_widget_drop, part);
    const uint32_t picture = Load32(other + 288);
    if (picture == kNone)
        return 0;
    Store32(part + 288, picture);
    // One more uses the picture
    Call(ctx, base, lock_take, 20u);
    const uint32_t pictures = Load32(kDynamicPictures);
    if (int32_t(uint32_t(uint16_t(picture))) < int32_t(Load32(pictures + 56)))
    {
        const uint32_t entrySize = Load32(pictures + 36);
        const uint32_t table = Load32(pictures + 68);
        const uint32_t entryOffset = entrySize * uint32_t(uint16_t(picture));
        const uint32_t entry = entryOffset + table;
        const uint32_t salt = SignedShort(entry);
        if (salt != 0 && salt == uint32_t(int32_t(picture) >> 16))
            Store32(entry + 4, Load32(entry + 4) + 1);
    }
    // Now the other threads may use it again
    Call(ctx, base, lock_release, 20u);
    return 0;
})

// Works out how large the picture in a part of a menu has to be, in points of the screen.
//   In:  r3 the part
//        r4 widthAt: where to put the width
//        r5 heightAt: where to put the height
//   Out: r3 = 1 if it isn't empty
// (name unconfirmed)
H3_REPLACE_INT(82492608, picture_widget_get_size, {
    const uint32_t part = ctx.r3.u32, widthAt = ctx.r4.u32, heightAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Function 9 of the part gives its settings {+0 bits, .., +32 left, right, top and bottom}
    const uint32_t settings = CallMethod(ctx, base, part, 36);
    // Bit 8: the rectangle isn't fixed, so there is no size to give
    if ((Load32(settings) & 8) != 0)
        return 0;
    const double left = Real(settings + 32);
    const double right = Real(settings + 36);
    const double bottom = Real(settings + 44);
    const double top = Real(settings + 40);
    const double wide = Single(right - left);
    const uint32_t width = ToWhole(wide);
    // An empty rectangle has no size either
    if (int32_t(width) <= 0)
        return 0;
    const double high = Single(bottom - top);
    const uint32_t height = ToWhole(high);
    if (int32_t(height) <= 0)
        return 0;
    Store32(widthAt, width);
    Store32(heightAt, height);
    return 1;
})

// Shows the picture that belongs to a line of a list, such as that of a map. Without one the old picture goes away.
//   In:  r3 the part
//        r4 the list
//        r5 line: which line
// (name unconfirmed)
H3_REPLACE_INT(82492858, picture_widget_show_line, {
    const uint32_t part = ctx.r3.u32, list = ctx.r4.u32, line = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Function 5 of the list: how many lines it has. Function 11: a number of a line, here the number of the picture and what kind it is of
    const uint32_t kind = frame.Address(0), number = frame.Address(4);
    if (int32_t(line) >= 0 && int32_t(line) < int32_t(CallMethod(ctx, base, list, 20))
        && True(CallMethod(ctx, base, list, 44, line, menu::kMapId, number)) && True(CallMethod(ctx, base, list, 44, line, menu::kType, kind))
        && Load32(kind) < 3)
    {
        // The list counts its kinds of pictures in another way than picture_widget_choose_file
        constexpr uint32_t kKinds[3] = {3, 4, 2};
        return Call(ctx, base, picture_widget_choose_file, part, kKinds[Load32(kind)], Load32(number), 1u);
    }
    // There is none: take the old picture away
    const uint32_t pictureName = part + 596;
    Call(ctx, base, memory_fill, pictureName, 0u, 256u);
    return pictureName;
})

// Writes the name of the chosen film into a text.
//   In:  r5 text: where to write, 1024 letters
// (name unconfirmed)
H3_REPLACE_INT(82493478, fill_in_film_name, {
    constexpr uint32_t kLastFilmName = 0x83143542;
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t film = Call(ctx, base, active_session_get_rules);
    // The game keeps the last known name, for the time when there is no session any more
    if (film != 0)
        Call(ctx, base, wide_string_copy_256, kLastFilmName, film + 20);
    Call(ctx, base, wchar_string_copy_1024, text, kLastFilmName);
    return text;
})

// Writes the name of the chosen game list into a text.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(824934D8, fill_in_game_list_name, {
    constexpr uint32_t kLastGameList = 0x83143340;
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t gameListNumber = Call(ctx, base, session_get_game_list_number);
    // 0xFFFF: none is chosen. The last one is remembered for the description
    if (uint32_t(uint16_t(gameListNumber)) != 0xFFFF)
        Store16(kLastGameList, gameListNumber);
    const uint32_t gameList = Call(ctx, base, session_find_game_list, gameListNumber, frame.Address(0));
    if (!True(gameList))
        return gameList;
    Call(ctx, base, wchar_string_copy_1024, text, frame.Address(0));
    return text;
})

// Writes the description of the chosen game list into a text.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493538, fill_in_game_list_description, {
    constexpr uint32_t kLastGameList = 0x83143340;
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t gameListNumber = Call(ctx, base, session_get_game_list_number);
    // 0xFFFF: none is chosen. Otherwise it is remembered
    if (uint32_t(uint16_t(gameListNumber)) != 0xFFFF)
    {
        Store16(kLastGameList, gameListNumber);
        const uint32_t foundDescription = Call(ctx, base, playlist_find_description, gameListNumber);
        if (foundDescription == 0)
            return 0;
        Call(ctx, base, utf8_string_to_wide, foundDescription, text, 1024u);
        return foundDescription;
    }
    // None is chosen now: show the description of the last one
    const uint32_t foundDescriptionToo = Call(ctx, base, playlist_find_description, uint32_t(Load16(kLastGameList)));
    if (foundDescriptionToo == 0)
        return 0;
    Call(ctx, base, utf8_string_to_wide, foundDescriptionToo, text, 1024u);
    return foundDescriptionToo;
})

// Writes one of the menus' common texts into a text. It is the 173rd thing that can be filled in; which text that is, the menus' files say.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(824937A8, fill_in_shared_text_173, {
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Store16(text, 0);
    const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
    if (sharedGlobals == 0)
        return 0;
    // +28 is the list of the common texts
    const uint32_t textList = Load32(sharedGlobals + 28);
    if (textList == kNone)
        return textList;
    return Call(ctx, base, text_list_read, textList, names::kNormal, text);
})

// Writes the name of one of the four users of this console into a text.
//   In:  r4 letter: which fill-in: 58386 the first user, and so on
//        r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(824937F0, fill_in_user_name, {
    const uint32_t letter = ctx.r4.u32, text = ctx.r5.u32;
    uint32_t user = 0;
    // The numbers 58386 to 58389 stand for the users 0 to 3; any other one counts as the last user
    const uint32_t afterFirst = letter - 58386;
    if (afterFirst == 0)
    {
        user = 0;
    }
    else if (afterFirst == 1)
    {
        user = 1;
    }
    else if (afterFirst != 2)
        user = 3;
    else
        user = 2;
    // 2512 bytes for each user; the name stands at the beginning
    Call(ctx, base, wchar_string_copy_1024, text, user * 2512 + kUserName);
    return text;
})

// Writes the name under which one of the four users of this console is signed in into a text.
//   In:  r4 letter: which fill-in: 58412 the first user, and so on
//        r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493858, fill_in_signed_in_user_name, {
    const uint32_t letter = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Store16(frame.Address(0), 0);
    // The numbers 58412 to 58415 stand for the users 0 to 3
    const uint32_t user = std::min(letter - 58412, 3u);
    const uint32_t wideName = Call(ctx, base, user_get_wide_name, user, frame.Address(0));
    uint32_t last = wideName;
    if (True(wideName))
    {
        Call(ctx, base, wchar_string_copy_1024, text, frame.Address(0));
        last = text;
    }
    return last;
})

// Writes a text with a fixed form into a text; its numbers aren't filled in here.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(824939A8, fill_in_formatted, {
    constexpr uint32_t kPlace = 0x8204FD3C;
    const uint32_t text = ctx.r5.u32;
    return Call(ctx, base, wide_text_print_1024, text, kPlace, 0u);
})

// Writes the name of the player who has made the countdown before a match longer into a text.
//   In:  r5 where to write
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82493A70, fill_in_delaying_player_name, {
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t delaying = Call(ctx, base, countdown_get_delaying_player);
    // Nobody has done so: the text stays as it is
    if (delaying == kNone)
        return delaying;
    const uint32_t player = Call(ctx, base, squad_player_get, delaying);
    if (player == 0)
        return 0;
    Call(ctx, base, wchar_string_copy_1024, text, player + 200);
    return text;
})

// Writes the name of the first player on this console into a text; the last known one if there is none now.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493AC0, fill_in_first_player_name, {
    constexpr uint32_t kLastPlayerName = 0x83143942;
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstPlayerHere = Call(ctx, base, session_find_first_player_here);
    // +200 is the player's name. The game keeps it for the time when nobody is there
    if (firstPlayerHere != kNone)
    {
        const uint32_t player = Call(ctx, base, squad_player_get, firstPlayerHere);
        if (player != 0)
            Call(ctx, base, wide_string_copy_256, kLastPlayerName, player + 200);
    }
    Call(ctx, base, wchar_string_copy_1024, text, kLastPlayerName);
    return text;
})

// Writes a number into a text.
//   In:  r4 letter: which fill-in: for 58405 it is 42, for others 0
//        r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493CE8, fill_in_number, {
    constexpr uint32_t kNumberAsText = 0x82000C80;  // the format for a number
    const uint32_t letter = ctx.r4.u32, text = ctx.r5.u32;
    return Call(ctx, base, wide_text_print_1024, text, kNumberAsText, letter == 58405 ? 42u : 0u);
})

// Writes an empty text.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493D08, fill_in_nothing, {
    const uint32_t text = ctx.r5.u32;
    Store16(text, 0);
    return ctx.r3.u32;
})

// Writes a text about the rules of a multiplayer game into another text.
//   In:  r4 letter: which fill-in
//        r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493D18, fill_in_game_rule_text, {
    const uint32_t argument = ctx.r3.u32, letter = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return argument;
    if (letter == 0xE426)
        Call(ctx, base, round_time_get_text, frame.Address(0));
    Call(ctx, base, wchar_string_copy_1024, text, frame.Address(0));
    return text;
})

// Writes how many players there are into a text, as words: the texts 313 to 328 are for 1 to 16.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493D78, fill_in_player_count, {
    constexpr uint32_t kLastCount = 0x83143B44;
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    // The numbers of the texts for 0 to 16 players
    Store32(frame.Address(32), 312);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(16), 0);
    Store32(frame.Address(36), 313);
    Store32(frame.Address(40), 314);
    Store32(frame.Address(44), 315);
    Store32(frame.Address(48), 316);
    Store32(frame.Address(52), 317);
    Store32(frame.Address(56), 318);
    Store32(frame.Address(60), 319);
    Store32(frame.Address(64), 320);
    Store32(frame.Address(68), 321);
    Store32(frame.Address(72), 322);
    Store32(frame.Address(76), 323);
    Store32(frame.Address(80), 324);
    Store32(frame.Address(84), 325);
    Store32(frame.Address(88), 326);
    Store32(frame.Address(92), 327);
    Store32(frame.Address(96), 328);
    // How many there are here, and how many are known
    Call(ctx, base, other_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, frame.Address(16));
    const uint32_t mostPlayers = Load32(frame.Address(16));
    Store32(frame.Address(20), mostPlayers);
    const uint32_t playerCount = Call(ctx, base, session_get_player_count);
    Store32(frame.Address(16), playerCount);
    // The larger of the two counts
    const uint32_t larger = int32_t(playerCount) <= int32_t(mostPlayers) ? frame.Address(20) : frame.Address(16);
    const uint32_t count = Load32(larger);
    if (int32_t(count) > 0)
    {
        // There are texts up to 16
        const uint32_t shownCount = int32_t(count) >= 16 ? 16 : count;
        Store32(kLastCount, shownCount);
        return Call(ctx, base, string_id_get_text, Load32((shownCount << 2) + frame.Address(32)), text);
    }
    // Nobody now: use the last number
    return Call(ctx, base, string_id_get_text, Load32((Load32(kLastCount) << 2) + frame.Address(32)), text);
})

// Writes the name of the chosen map into a text.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493EC8, fill_in_map_name, {
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 896);
    Store32(frame.Address(4), kNone);
    Store32(frame.Address(0), kNone);
    Store16(text, 0);
    // Which campaign and which map have the players chosen?
    const uint32_t mapIds = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
    // Nothing chosen yet: the text stays empty
    if (Load32(frame.Address(4)) == kNone || Load32(frame.Address(0)) == kNone)
        return mapIds;
    const uint32_t isFound = Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(frame.Address(0)), frame.Address(16));
    if (!True(isFound))
        return isFound;
    Call(ctx, base, wchar_string_copy_1024, text, frame.Address(24));
    return text;
})

// Writes the description of the chosen map into a text.
//   In:  r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(82493F58, fill_in_map_description, {
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 896);
    Store32(frame.Address(4), kNone);
    Store32(frame.Address(0), kNone);
    Store16(text, 0);
    // Which campaign and which map have the players chosen?
    const uint32_t mapIds = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
    // Nothing chosen yet: the text stays empty
    if (Load32(frame.Address(4)) == kNone || Load32(frame.Address(0)) == kNone)
        return mapIds;
    const uint32_t isFound = Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(frame.Address(0)), frame.Address(16));
    if (!True(isFound))
        return isFound;
    Call(ctx, base, wchar_string_copy_1024, text, frame.Address(88));
    return text;
})

// Writes the special letter for the left or the right stick into a text. Which of the two it is depends on how the user has set the sticks.
//   In:  r3 first: the user to look for (handed on)
//        r4 letter: which fill-in: 0xE453 (moving) or 0xE454 (looking); which is which is a guess
//        r5 text: where to write
// (name unconfirmed)
H3_REPLACE_INT(824943B8, fill_in_stick_picture, {
    const uint32_t first = ctx.r3.u32, letter = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t user = Call(ctx, base, signed_in_user_find, first);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    // The user's settings, or the usual ones
    if (user == kNone)
        Call(ctx, base, buttons_set_usual, frame.Address(16));
    else
        Call(ctx, base, memory_copy, frame.Address(16), user * 52 + kButtonSettings, 52u);
    // Settings 0 and 2 are the usual way, 1 and 3 swap them
    if (letter == 0xE453)
    {
        const uint32_t sticks = SignedShort(frame.Address(52));
        // 0xE110 and 0xE111 are the letters whose pictures show the sticks
        if (sticks <= 3)
        {
            const uint32_t stickLetter = sticks != 0 && sticks != 2 ? 0xFFFFE111 : 0xFFFFE110;
            Store16(frame.Address(0), stickLetter);
        }
    }
    else if (letter == 0xE454)
    {
        const uint32_t sticksB = SignedShort(frame.Address(52));
        if (sticksB <= 3)
        {
            const uint32_t stickLetter = sticksB != 0 && sticksB != 2 ? 0xFFFFE110 : 0xFFFFE111;
            Store16(frame.Address(0), stickLetter);
        }
    }
    Call(ctx, base, wchar_string_copy_1024, text, frame.Address(0));
    return text;
})

// Fills in a message that the menus show to the player, from its description in the tags.
//   In:  r3 the message, 1060 bytes
//        r4 definition: its description
//        r5 the title, or 0
//        r6 the text, or 0
//        r7 controller: for whom
//        r8 sixth: kept at +16
//        r9 seventh: kept at +1
//        r10 eighth: kept at +1056
// (name unconfirmed)
H3_REPLACE_INT(82494598, player_message_fill, {
    constexpr uint32_t kNoText = 0x82000A74;
    const uint32_t message = ctx.r3.u32, definition = ctx.r4.u32, title = ctx.r5.u32, text = ctx.r6.u32, controller = ctx.r7.u32;
    const uint32_t sixth = ctx.r8.u32, seventh = ctx.r9.u32, eighth = ctx.r10.u32;
    GuestFrame frame(ctx, base, 64);
    // What the description says: {+0 its name, +4 bits, +5 and +6 (bytes) and +8 and +12 numbers}
    Store32(message + 4, Load32(definition));
    Store32(message + 8, Load8(definition + 5));
    Store32(message + 12, Load8(definition + 6));
    Store32(message + 20, Load32(definition + 8));
    const uint32_t lastNumber = Load32(definition + 12);
    Store32(message + 28, controller);
    Store32(message + 24, lastNumber);
    // Two bits of the description
    Store8(message + 2, uint32_t(Load8(definition + 4)) & 1);
    Store8(message + 3, (uint32_t(Load8(definition + 4)) >> 1) & 1);
    // The title and the text have room for 256 letters each
    const uint32_t shownTitle = title == 0 ? kNoText : title;
    Call(ctx, base, wide_string_copy_256, message + 32, shownTitle);
    const uint32_t shownText = text == 0 ? kNoText : text;
    const uint32_t textPlace = message + 544;
    Call(ctx, base, wide_string_copy_256, textPlace, shownText);
    Store8(message + 1, seventh);
    Store8(message + 1056, eighth);
    Store32(message + 16, sixth);
    // From now on this message is in use
    Store8(message, 1);
    return textPlace;
})

// After a new level was loaded, looks up the descriptions of all messages to the player again.
//   In:  r3 messages: 32 messages, 1060 bytes each
// (name unconfirmed)
H3_REPLACE_INT(82494650, player_messages_connect, {
    const uint32_t messages = ctx.r3.u32;
    constexpr uint32_t kDriveWasCleared = 0x828A1EAE, kMessageBytes = 1060;
    GuestFrame frame(ctx, base, 112);
    const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
    // All 32 messages. Only those that are in use (+0) matter
    for (uint32_t i = 0; sharedGlobals != 0 && i < 32; ++i)
    {
        const uint32_t message = messages + i * kMessageBytes;
        if (Load8(message) == 0)
            continue;
        // Look for the description by its name: 16 bytes for each
        const uint32_t count = Load32(sharedGlobals + 140), definitions = Load32(sharedGlobals + 144), name = Load32(message + 4);
        uint32_t which = 0;
        while (int32_t(which) < int32_t(count) && Load32(definitions + which * 16) != name)
            ++which;
        if (int32_t(which) >= int32_t(count))
            continue;
        // Fill the message in again with it. Its own title and text stay, if it has some
        const auto OwnText = [&](uint32_t text) { return int32_t(Call(ctx, base, ustrnlen_256, text)) > 0 ? text : 0; };
        const uint32_t shownText = OwnText(message + 544), shownTitle = OwnText(message + 32);
        Call(ctx, base, player_message_fill, message, definitions + which * 16, shownTitle, shownText, Load32(message + 28), Load32(message + 16),
            Load8(message + 1), Load8(message + 1056));
    }
    // A warning that is shown only once
    if (Load8(messages + 33924) != 0 || Load8(kDriveWasCleared) == 0)
        return ctx.r3.u32;
    const uint32_t shown = Call(ctx, base, player_message_show, messages, alerts::kUtilityDriveWasCleared, 0u, 0u, 255u, 0u, 1u);
    Store8(messages + 33924, 1);
    return shown;
})

// Gives the name of a group of game lists (hopper category): 0 to 4 have fixed texts, the others are in what the leading console sent.
//   In:  r3 choice: the number of the group
//        r4 textAt: where to write, 32 letters
//   Out: r3 = 1 if there is a name
// (name unconfirmed)
H3_REPLACE_INT(82494B00, session_get_choice_name, {
    const uint32_t choice = ctx.r3.u32, textAt = ctx.r4.u32;
    constexpr uint32_t kLetters = 32;
    GuestFrame frame(ctx, base, 2096);
    // The first five groups are the same for all and have fixed texts
    constexpr uint32_t kFixedTexts[] = {menu::kHopperCategoryRanked, menu::kHopperCategorySocial, menu::kHopperCategoryBeta,
        menu::kHopperCategoryNewbie, menu::kHopperCategoryCommunity};
    if (choice < 5)
    {
        const uint32_t text = frame.Address(16);
        Store16(text, 0);
        if (!True(Call(ctx, base, string_id_get_text, kFixedTexts[choice], text)))
            return 0;
        Call(ctx, base, ustrncpy, textAt, text, kLetters);
        return 1;
    }
    // The others belong to the lists that the internet server has sent. The console must be in a session with others (states 4 to 9) that has them
    if (Load8(kLifeCycle) == 0)
        return 0;
    const uint32_t session = Load32(kPartySession);
    const uint32_t state = Load32(session + 424440);
    if (state < 4 || state >= 10 || (Load32(session + 416384) & 1) == 0)
        return 0;
    // Look for it: +12 how many groups, +16 the groups, 36 bytes each {(2 bytes) its number, .., +4 its name}
    const uint32_t lists = session + 0x65A84, count = Load32(lists + 12);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t group = lists + 16 + i * 36;
        if (Load16(group) != choice)
            continue;
        Call(ctx, base, utf8_string_to_wide, group + 4, textAt, kLetters);
        return 1;
    }
    return 0;
})

// Chooses the text with the buttons for the screen with the players: what the A and X buttons do with the player who is chosen. While
// a game begins or ends, it says that instead.
//   In:  r3 screen: the screen {.., +6792 which players it shows}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82490108, roster_screen_update_buttons, {
    // The game's own names of these texts: button_key_empty, _a_select, _x_mute_a_select, _x_unmute_a_select, scoreboard_busy_start_game,
    // _end_game, _selecting_new_host, _connecting_new_host, back. And of the list and two of its columns
    enum : uint32_t { kNoButtons = menu::kButtonKeyEmpty, kSelect = menu::kButtonKeyASelect, kMute = menu::kButtonKeyXMuteASelect,
        kUnmute = menu::kButtonKeyXUnmuteASelect, kBack = names::kBack };
    enum : uint32_t { kGameBegins = menu::kScoreboardBusyStartGame, kGameEnds = menu::kScoreboardBusyEndGame,
        kChoosesHost = menu::kScoreboardBusySelectingNewHost, kConnectsToHost = menu::kScoreboardBusyConnectingNewHost };
    constexpr uint32_t kUserBytes = 2512, kPlayerBytes = 880;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t networkPlayerAt = frame.Address(0), playerAt = frame.Address(4);
    const auto Show = [&](uint32_t text) { return Call(ctx, base, screen_change_shown_part, screen, 1u, text); };

    // Is the game busy with something?
    Store32(playerAt, 0);
    if (True(Call(ctx, base, game_end_should_start, playerAt)))
    {
        switch (Load32(playerAt))
        {
        case 1: return Show(kGameBegins);
        case 2:
        case 5: return Show(kGameEnds);
        case 3: return Show(kChoosesHost);
        case 4: return Show(kConnectsToHost);
        default: return Show(kNoButtons);
        }
    }
    if (!True(Call(ctx, base, roster_screen_shows_others, screen)))
        return Show(kBack);

    // Which player is chosen? The line of the list says it in two ways
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoreboard);
    if (list == 0)
        return ctx.r3.u32;
    const uint32_t item = Call(ctx, base, list_widget_get_data, list);
    if (item == 0)
        return ctx.r3.u32;
    Store32(playerAt, kNone);
    Store32(networkPlayerAt, kNone);
    const auto GetColumn = [&](uint32_t column, uint32_t at)
    {
        const uint32_t functions = Load32(item);
        const uint32_t line = Call(ctx, base, menu_list_get_data_line, list);
        if (!True(CallIndirect(ctx, base, Load32(functions + 44), item, line, column, at)))
            Store32(at, kNone);
    };
    GetColumn(menu::kPlayerIndex, playerAt);
    GetColumn(menu::kNetworkPlayerIndex, networkPlayerAt);
    const uint32_t player = Load32(playerAt), networkPlayer = Load32(networkPlayerAt);
    if (player == kNone && networkPlayer == kNone)
        return Show(kNoButtons);

    // Their online account. The highest 16 bits say whether it is one of a guest
    const uint32_t record = player != kNone ? TlsElement(ctx, kPlayers, player, kPlayerBytes) : 0;
    if (record != 0)
        Call(ctx, base, player_get_account, record + 8);
    else
        Call(ctx, base, group_member_get_number, networkPlayer);
    const uint64_t account = ctx.r3.u64;
    const uint32_t kind = uint32_t(account >> 48);
    const bool isGuest = account != 0 && (kind & 0xF) == 9 && (kind & 0xC0) != 0;

    // Who looks at it? (A mistake in the original: it keeps only whether the number of their player isn't 0, and then uses this 0 or 1 as
    // the number itself)
    const uint32_t controller = Call(ctx, base, widget_get_controller, screen);
    const uint32_t own = controller <= 3 && Call(ctx, base, session_find_local_player, controller) != 0 ? 1 : 0;

    const uint32_t shown = Load32(screen + 6792);
    const uint32_t other = Load32(networkPlayerAt);
    if ((shown == 1 || shown == 3 || shown == 4) && other != kNone)
    {
        // Players of the network game: they can be muted, unless they are guests or sit at the console that runs the game
        const bool isAtHost = True(Call(ctx, base, squad_player_is_at_host, other));
        const uint32_t ownEntry = Call(ctx, base, network_session_get_player_entry, own);
        const uint32_t otherEntry = Call(ctx, base, network_session_get_player_entry, Load32(networkPlayerAt));
        if (controller > 3 || ownEntry == 0 || otherEntry == 0)
            return Show(kNoButtons);
        if (other == own || isGuest || isAtHost)
            return Show(kSelect);
        const bool isMuted = True(Call(ctx, base, network_user_has_mark, own, Load32(networkPlayerAt)));
        return Show(isMuted ? kUnmute : kMute);
    }
    // Others can only be looked at, by someone who is signed in
    if (account != 0 && !isGuest && controller <= 3 && True(Call(ctx, base, user_is_signed_in, kConsoleUsers + controller * kUserBytes)))
        return Show(kSelect);
    return Show(kNoButtons);
})

// Finds the online account of a player: first among those in the group's session, then among the players of the game.
//   In:  r3 address of the player's own number, 8 bytes
//   Out: r3 = the account (64 bits), or 0
// (name unconfirmed)
H3_REPLACE_INT64(82491158, player_get_account, {
    const uint32_t number = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t session = frame.Address(0);
    Store32(session, 0);
    if (True(Call(ctx, base, squad_session_is_ready, session)))
        if (const uint32_t member = Call(ctx, base, session_find_player_who_stays, number, Load32(session)); member != kNone)
        {
            Call(ctx, base, lobby_player_get_account, member);
            if (const uint64_t account = ctx.r3.u64; account != 0)
                return account;
        }

    // Go through all players {.., +8 their number, .., +144 their account}
    const uint32_t search = frame.Address(20), found = frame.Address(16);  // {the table, the last number, the last place}
    Store32(search + 8, kNone);
    Store32(search + 4, kNone);
    Store32(search, TlsSlot(ctx, kPlayers));
    while (true)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(found, player);
        if (player == 0)
            return uint64_t(0);
        if (std::memcmp(base + player + 8, base + number, 8) == 0)
            return Load64(player + 144);
    }
})
