// Functions for menus: the objectives of the campaign, the terminals, the pause menu and the page with details of a group of players.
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
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208B790, network_game_get_number);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82095140, text_widen);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(821AB008, wide_text_append);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821B8B08, game_has_several_players);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BF810, texts_have_name);
H3_GAME_FUNCTION(821BF968, string_list_get_text);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821D6FE8, game_time_set_paused);
H3_GAME_FUNCTION(821E11F0, film_request_speed);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(823B0B28, session_get_player_limit);
H3_GAME_FUNCTION(823B0ED8, session_is_led_by_this_console);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823B59C0, short_choice_set_or_ask);
H3_GAME_FUNCTION(82402B40, nearby_game_get_by_index);
H3_GAME_FUNCTION(8246B330, squad_start_error_get);
H3_GAME_FUNCTION(8246B3B8, found_game_can_be_joined);
H3_GAME_FUNCTION(8246B750, lobby_get_privacy);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246DB58, lobby_find_player);
H3_GAME_FUNCTION(824820F8, menus_close_screen);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82484760, time_print);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485118, screen_dispose);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(82491EB0, picture_widget_create_2);
H3_GAME_FUNCTION(82495B10, objective_get_text_name);
H3_GAME_FUNCTION(82495C00, objective_get_second_text_name);
H3_GAME_FUNCTION(82495CF0, objectives_state_allocate);
H3_GAME_FUNCTION(82495F90, terminal_screen_type_text);
H3_GAME_FUNCTION(824964C0, terminal_screen_disturb_text);
H3_GAME_FUNCTION(82496C30, terminal_screen_set_mode);
H3_GAME_FUNCTION(82496FE8, terminal_has_page);
H3_GAME_FUNCTION(82497108, terminal_show_page);
H3_GAME_FUNCTION(824974C0, pause_message_create);
H3_GAME_FUNCTION(824982B8, pause_menu_choose_page);
H3_GAME_FUNCTION(824984B0, pause_menu_remove_old_pages);
H3_GAME_FUNCTION(82498B10, pause_get_first_line_text);
H3_GAME_FUNCTION(824991F8, squad_actions_choose);
H3_GAME_FUNCTION(82499740, squad_rules_list_begin);
H3_GAME_FUNCTION(8249B470, squad_page_fill_map_name);
H3_GAME_FUNCTION(8249D4B0, bitmap_get_sprite_bounds);
H3_GAME_FUNCTION(8249D7A8, screen_make_grid);
H3_GAME_FUNCTION(824E1958, list_widget_initialize);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824E8F78, player_list_construct);
H3_GAME_FUNCTION(824E9028, player_list_add_entry);
H3_GAME_FUNCTION(824EA728, player_list_widget_construct);
H3_GAME_FUNCTION(8257CF28, playlist_find_description);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);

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
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kTerminalPageCounts = 0x82024818;  // how many pages each state of a terminal has (2 bytes each)
    constexpr uint32_t kNoText = 0x820587A8;  // an empty text
    constexpr uint32_t kTerminalPages = 0x8272FE18;  // for each state of a terminal the names of its pages
}

// Gives the description of a group of game lists (hopper category): 0 to 4 have fixed texts, the others are in what the leading console sent.
//   In:  r3 choice: the number
//        r4 textAt: where to write, 256 letters
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82494CE0, session_get_choice_description, {
    const uint32_t choice = ctx.r3.u32, textAt = ctx.r4.u32;
    constexpr uint32_t kLetters = 256;
    GuestFrame frame(ctx, base, 2096);
    // The first five groups are the same for all and have fixed texts
    constexpr uint32_t kFixedTexts[] = {menu::kHopperCategoryRankedDescription, menu::kHopperCategorySocialDescription,
        menu::kHopperCategoryBetaDescription, menu::kHopperCategoryNewbieDescription, menu::kHopperCategoryCommunityDescription};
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
        // Without a description the text is empty
        const uint32_t description = Call(ctx, base, playlist_find_description, Load16(group));
        if (description != 0)
            Call(ctx, base, utf8_string_to_wide, description, textAt, kLetters);
        else
            CopyText(textAt, kNoText, kLetters);
        return 1;
    }
    return 0;
})

// Chooses a group of game lists for the group of players, if this console may do that.
//   In:  r3 choice: the number
//   Out: r3 = 1 if it was chosen
// (name unconfirmed)
H3_REPLACE_INT(824953B0, session_set_choice, {
    const uint32_t choice = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isLedByThisConsole = Call(ctx, base, session_is_led_by_this_console);
    if (!True(isLedByThisConsole))
        return 0;
    uint32_t session = 0;
    if (Load8(kLifeCycle) != 0)
    {
        const uint32_t groupSession = Load32(kPartySession);
        if (Load32(groupSession + 424440) != 0)
            session = groupSession;
    }
    // It is one of the shared settings of the session: the leader sets it, any other console would ask the leader
    Store16(frame.Address(0), choice);
    return Call(ctx, base, short_choice_set_or_ask, session + 0x66B58, frame.Address(0));
})

// Gives a number that the leading console told the group's session, if it is known.
//   Out: r3 = the number, or 0
// (name unconfirmed)
H3_REPLACE_INT(824954F8, session_get_known_number, {
    uint32_t session = 0;
    uint32_t hasSession = 0;
    if (Load8(kLifeCycle) != 0)
    {
        const uint32_t groupSession = Load32(kPartySession);
        if (Load32(groupSession + 424440) != 0)
        {
            session = groupSession;
            hasSession = 1;
        }
    }
    if (!True(hasSession))
        return 0;
    // The states 4 to 9: this console is in the session. Otherwise nothing is known
    const uint32_t state = Load32(session + 424440);
    if (state < 4 || state >= 10)
        return 0;
    // Bit 1: the leading console has sent this number
    if ((Load32(session + 421028) & 1) == 0)
        return 0;
    const uint32_t known = (Load32(session + 421028) & 1) != 0 ? session + 0x66CA8 : 0;
    return Load32(known);
})

// Writes the list of the campaign's objectives into a text, each with a sign: failed, not done yet, or done.
//   In:  r3 text: where to write, 256 letters
// (name unconfirmed)
H3_REPLACE_INT(82495888, objectives_write_list, {
    constexpr uint32_t kNewLine = 0x8204FD78;
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 656);
    const uint32_t scenarioTag = Load32(kScenario);
    const uint32_t textList = Load32(scenarioTag + 1660);
    Store16(text, 0);
    uint32_t result = text;
    if (textList != kNone)
    {
        uint32_t language = Load32(kConsoleLanguage);
        for (uint32_t index = 0; index < 10; ++index)
        {
            // There is room for ten of each kind. 0: the players don't know of it yet
            if (index > 9)
                continue;
            const uint32_t objectiveState = Load8(TlsSlot(ctx, tls::kCampaignObjectives) + index);
            if (Signed8(objectiveState) == 0)
                continue;
            Store16(frame.Address(32), 0);
            uint32_t sign = 0;
            // The sign in front of it
            // 2 not done yet: an empty box (letter 9744). 1 failed: a cross (0x2717). Any other: done, a box with a tick (9745)
            if (Signed8(objectiveState) == 2)
            {
                Store16(frame.Address(16), 9744);
                Store16(frame.Address(18), 32);
                Store16(frame.Address(20), 0);
                sign = frame.Address(16);
            }
            else if (Signed8(objectiveState) == 1)
            {
                Store16(frame.Address(0), 0x2717);
                Store16(frame.Address(2), 32);
                Store16(frame.Address(4), 0);
                sign = frame.Address(0);
            }
            else
            {
                Store16(frame.Address(8), 9745);
                Store16(frame.Address(10), 32);
                Store16(frame.Address(12), 0);
                sign = frame.Address(8);
            }
            Call(ctx, base, wide_text_append, text, sign, 256u);
            Store16(text + 510, 0);
            // The text of the objective, in the language of the console
            const uint32_t textName = Call(ctx, base, objective_get_text_name, index);
            if (language == kNone)
            {
                const uint32_t language_ = Call(ctx, base, XGetLanguage);
                const uint32_t known = Call(ctx, base, language_from_console, language_);
                Store32(kConsoleLanguage, known);
                language = known;
            }
            Call(ctx, base, string_list_get_text, textList, textName, language, frame.Address(32));
            // Add it to the text
            Call(ctx, base, wide_text_append, text, frame.Address(32), 256u);
            Store16(text + 510, 0);
            Call(ctx, base, wide_text_append, text, kNewLine, 256u);
            Store16(text + 510, 0);
            result = text;
        }
    }
    return result;
})

// Writes the list of the campaign's second kind of objectives into a text, each with a sign, in the same way as objectives_write_list.
//   In:  r3 text: where to write, 256 letters
// (name unconfirmed)
H3_REPLACE_INT(824959C8, objectives_write_second_list, {
    constexpr uint32_t kNewLine = 0x8204FD78;
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 656);
    const uint32_t scenarioTag = Load32(kScenario);
    const uint32_t textList = Load32(scenarioTag + 1660);
    Store16(text, 0);
    uint32_t result = text;
    if (textList != kNone)
    {
        uint32_t language = Load32(kConsoleLanguage);
        for (uint32_t index = 0; index < 10; ++index)
        {
            // There is room for ten of each kind; these come behind the first ten. 0: the players don't know of it yet
            if (index > 9)
                continue;
            const uint32_t objectiveState = Load8(TlsSlot(ctx, tls::kCampaignObjectives) + index + 10);
            if (Signed8(objectiveState) == 0)
                continue;
            Store16(frame.Address(32), 0);
            uint32_t sign = 0;
            // The sign in front of it
            // 2 not done yet: an empty box (letter 9744). 1 failed: a cross (0x2717). Any other: done, a box with a tick (9745)
            if (Signed8(objectiveState) == 2)
            {
                Store16(frame.Address(16), 9744);
                Store16(frame.Address(18), 32);
                Store16(frame.Address(20), 0);
                sign = frame.Address(16);
            }
            else if (Signed8(objectiveState) == 1)
            {
                Store16(frame.Address(0), 0x2717);
                Store16(frame.Address(2), 32);
                Store16(frame.Address(4), 0);
                sign = frame.Address(0);
            }
            else
            {
                Store16(frame.Address(8), 9745);
                Store16(frame.Address(10), 32);
                Store16(frame.Address(12), 0);
                sign = frame.Address(8);
            }
            Call(ctx, base, wide_text_append, text, sign, 256u);
            Store16(text + 510, 0);
            // The text of the objective, in the language of the console
            const uint32_t secondTextName = Call(ctx, base, objective_get_second_text_name, index);
            if (language == kNone)
            {
                const uint32_t language_ = Call(ctx, base, XGetLanguage);
                const uint32_t known = Call(ctx, base, language_from_console, language_);
                Store32(kConsoleLanguage, known);
                language = known;
            }
            Call(ctx, base, string_list_get_text, textList, secondTextName, language, frame.Address(32));
            // Add it to the text
            Call(ctx, base, wide_text_append, text, frame.Address(32), 256u);
            Store16(text + 510, 0);
            Call(ctx, base, wide_text_append, text, kNewLine, 256u);
            Store16(text + 510, 0);
            result = text;
        }
    }
    return result;
})

// Gives the name of the text for one of the campaign's ten objectives.
//   In:  r3 objective: which one, 0 to 9
//   Out: r3 = the name, or 0
// (name unconfirmed)
H3_REPLACE_INT(82495B10, objective_get_text_name, {
    const uint32_t objective = ctx.r3.u32;
    // The original has a long chain of questions here; the names have no numbers in a row
    if (objective > 9)
        return 0;
    if (objective == 0)
        return menu::kPrimaryObjective1;
    if (objective == 1)
        return menu::kPrimaryObjective2;
    if (objective == 2)
        return menu::kPrimaryObjective3;
    if (objective == 3)
        return menu::kPrimaryObjective4;
    // The other ones
    if (objective == 4)
        return menu::kPrimaryObjective5;
    if (objective == 5)
        return menu::kPrimaryObjective6;
    if (objective == 6)
        return menu::kPrimaryObjective7;
    if (objective == 7)
        return menu::kPrimaryObjective8;
    if (objective == 8)
        return menu::kPrimaryObjective9;
    // kPrimaryObjective10
    return menu::kPrimaryObjective10;
})

// Gives the name of the text for one of the campaign's ten objectives of the second kind.
//   In:  r3 objective: which one, 0 to 9
//   Out: r3 = the name, or 0
// (name unconfirmed)
H3_REPLACE_INT(82495C00, objective_get_second_text_name, {
    const uint32_t objective = ctx.r3.u32;
    // The same chain as in objective_get_text_name
    if (objective > 9)
        return 0;
    if (objective == 0)
        return menu::kSecondaryObjective1;
    if (objective == 1)
        return menu::kSecondaryObjective2;
    if (objective == 2)
        return menu::kSecondaryObjective3;
    if (objective == 3)
        return menu::kSecondaryObjective4;
    // The other ones
    if (objective == 4)
        return menu::kSecondaryObjective5;
    if (objective == 5)
        return menu::kSecondaryObjective6;
    if (objective == 6)
        return menu::kSecondaryObjective7;
    if (objective == 7)
        return menu::kSecondaryObjective8;
    if (objective == 8)
        return menu::kSecondaryObjective9;
    // kSecondaryObjective10
    return menu::kSecondaryObjective10;
})

// Makes room for the campaign's objectives in the state of the game, and puts its address into the thread's slot 572.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82495CF0, objectives_state_allocate, {
    constexpr uint32_t kCampaignObjectivesSet = 0x82495878;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kCampaignObjectives, kCampaignObjectivesSet);
})

// Makes room for the campaign's objectives in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(82495D90, objectives_state_allocate_unnamed, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, objectives_state_allocate, handle, name, kPlace, size);
})

// Gives back the objectives' piece of the game's state.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82495DA8, objectives_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kCampaignObjectives + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Makes a text part for the screen of a terminal; the part 0x105BC shows a picture.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(82495DC8, terminal_screen_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == menu::kTerminalsImages)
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

// Keeps the screen of a terminal up to date. A terminal has three states: the first text, a disturbance, and the second text.
//   In:  r3 screen: the screen {.., +6800 state, +6804 how long it is open, +6806 how long the page is shown, +6808 begin, +6809 the
//          state is new, +6810 wait}
//        r4 the time
// (name unconfirmed)
H3_REPLACE_INT(824969F8, terminal_screen_update, {
    constexpr uint32_t kFadeSeconds = 0x820242D8;  // 2.0
    constexpr uint32_t kFirstText = 1, kDisturbance = 2, kSecondText = 3, kClose = 192, kLongest = 0x7FFFFFFF;
    constexpr int32_t kLargestCount = 32767;  // fits into 16 bits
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32, openTicksAt = screen + 6804, pageTicksAt = screen + 6806, waitAt = screen + 6810;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // The very first time: begin with the first state, and show the sign for the start button
    if (Load8(screen + 6808) != 0)
    {
        Call(ctx, base, terminal_screen_set_mode, screen, 0u);
        Store8(screen + 6808, 0);
        Store8(screen + 6817, 0);
        ShowPart(ctx, base, screen, widgets::kPicture, menu::kStartIcon, 1u);
    }
    const uint32_t state = Load32(screen + 6800);
    if (state == kFirstText || state == kSecondText)
    {
        // Wait a moment, then switch the text on
        if (const uint32_t wait = SignedShort(waitAt); int32_t(wait) > 0)
        {
            Store16(waitAt, wait - 1);
            if (wait == 1)
                Call(ctx, base, widget_set_visible, Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kMain), 1u);
        }
        // It becomes complete within 2 seconds: hand on how much of it can be seen, 0 to 1
        if (Short(waitAt) <= 0)
        {
            const double ticksPerSecond = double(Short(TlsSlot(ctx, kGameTime) + 4));
            const uint32_t fadeTicks = ToWhole(Single(Single(ticksPerSecond) * Real(kFadeSeconds) + Real(kHalf)));
            ctx.f1.f64 = ClampToUnit(Single(ToReal(SignedShort(pageTicksAt)) / ToReal(fadeTicks)));
            Call(ctx, base, terminal_screen_disturb_text, screen);
        }
    }
    else if (state == kDisturbance)
    {
        // The time counts from the moment at which the state began
        if (Load8(screen + 6809) != 0)
        {
            Store32(screen + 6820, time);
            Store8(screen + 6809, 0);
        }
        const uint32_t passed = time - Load32(screen + 6820);
        Call(ctx, base, terminal_screen_type_text, screen, passed > kLongest ? kLongest : passed);
    }

    // Count how many ticks the screen is open, and how many the page is shown
    if (Short(openTicksAt) < kLargestCount)
        Store16(openTicksAt, Load16(openTicksAt) + 1);
    if (Short(waitAt) <= 0 && Short(pageTicksAt) < kLargestCount)
        Store16(pageTicksAt, Load16(pageTicksAt) + 1);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    // Nobody uses the terminal any more: close it
    if (Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) == 0)
        CallMethod(ctx, base, screen, kClose, 0u, 1u);
    return ctx.r3.u32;
})

// Does a terminal have a page with this number? That depends on how difficult the game is.
//   In:  r3 screen: the terminal's screen {.., +6792 the terminal, .., +6800 state}
//        r4 page: the number of the page
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82496FE8, terminal_has_page, {
    const uint32_t screen = ctx.r3.u32, page = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (int16_t(page) < 0)
        return 0;
    const uint32_t state = Load32(screen + 6800);
    // Each state has its own number of pages
    if (int16_t(page) >= Short(kTerminalPageCounts + (state << 1)))
        return 0;
    const uint32_t definition = TagData(Load32(Data(ctx, Load32(screen + 6792))));
    // Only the campaign (kind 1) has several difficulties, 0 to 3; elsewhere it counts as 1
    const uint32_t difficulty = Load32(TlsSlot(ctx, kGame) + 16) == 1 ? SignedShort(TlsSlot(ctx, kGame) + 332) : 1;
    if (int16_t(difficulty) < 0 || int16_t(difficulty) >= 4)
        return 0;
    // The first text
    if (state == 1)
    {
        // 56 bytes of texts for each difficulty. A page exists if the list has a text with the page's name
        const uint32_t difficultyOffset = Signed16(difficulty) * 56;
        const uint32_t difficultyEntry = difficultyOffset + definition;
        const uint32_t textList = Load32(difficultyEntry + 508);
        if (textList != kNone)
        {
            const uint32_t isThere = Call(ctx, base, texts_have_name, textList,
                Load32(Load32(kTerminalPages + (state << 2)) + (Signed16(page) << 2)));
            return !True(isThere) ? 0u : 1u;
        }
    }
    // The second text
    else
    {
        if (state != 3)
            return 0;
        const uint32_t difficultyOffset = Signed16(difficulty) * 56;
        const uint32_t difficultyEntry = difficultyOffset + definition;
        const uint32_t textListB = Load32(difficultyEntry + 524);
        if (textListB != kNone)
        {
            const uint32_t isThere = Call(ctx, base, texts_have_name, textListB,
                Load32(Load32(kTerminalPages + (state << 2)) + (Signed16(page) << 2)));
            return !True(isThere) ? 0u : 1u;
        }
        return 0;
    }
    return 0;
})

// Shows a page of a terminal, and the signs that there is a page before or after it.
//   In:  r3 screen: the terminal's screen {.., +6792 the terminal, +6796 the page, +6800 state, .., +6824 the text}
//        r4 page: the number of the page
//   Out: r3 = 1 if there is such a page
// (name unconfirmed)
H3_REPLACE_INT(82497108, terminal_show_page, {
    // The states of a terminal: the first text, the disturbance, and the second text
    constexpr uint32_t kFirstText = 1, kDisturbance = 2, kSecondText = 3;
    constexpr uint32_t kDifficulties = 4, kDifficultyBytes = 56, kIsCampaign = 1, kNormal = 1, kSetText = 140;
    const uint32_t screen = ctx.r3.u32, page = Signed16(ctx.r4.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const auto State = [&] { return Load32(screen + 6800); };
    const auto Show = [&] {
        const uint32_t state = State();
        // Is there such a page in this state of the terminal?
        if (int32_t(page) < 0 || int32_t(page) >= Short(kTerminalPageCounts + state * 2))
            return false;
        // The texts of a terminal are others for each difficulty: three lists of texts, one for each state
        const uint32_t definition = TagData(Load32(Data(ctx, Load32(screen + 6792)))), game = TlsSlot(ctx, kGame);
        const uint32_t difficulty = Load32(game + 16) == kIsCampaign ? SignedShort(game + 332) : kNormal;
        if (difficulty >= kDifficulties || state < kFirstText || state > kSecondText)
            return false;
        const uint32_t listAt = state == kFirstText ? 508 : state == kDisturbance ? 548 : 524;
        const uint32_t texts = Load32(definition + difficulty * kDifficultyBytes + listAt);
        if (texts == kNone)
            return false;
        const uint32_t textName = Load32(Load32(kTerminalPages + state * 4) + page * 4), text = screen + 6824;
        if (!True(Call(ctx, base, texts_have_name, texts, textName)) || !True(Call(ctx, base, text_list_read, texts, textName, text)))
            return false;
        const uint32_t part =
            Call(ctx, base, widget_find_child, screen, widgets::kText, State() == kDisturbance ? menu::kErrorText0 : menu::kMain);
        if (part == 0)
            return false;
        // A sound, and the text
        if (const uint32_t sound = Load32(definition + 460); (State() == kFirstText || State() == kSecondText) && sound != kNone)
        {
            ctx.f1.f64 = Real(kOne);
            Call(ctx, base, sound_play_without_place, sound);
        }
        CallMethod(ctx, base, part, kSetText, text);
        Store16(screen + 6796, page);
        Store16(screen + 6806, 0);
        return true;
    };
    const bool isShown = Show();

    // The two signs below: is there another page, or is this the last one?
    const uint32_t nextSign = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kANext);
    const uint32_t doneSign = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kBDone);
    const uint32_t state = State();
    bool canGoOn = state == kFirstText, canFinish = false;
    if (state == kSecondText)
    {
        canGoOn = True(Call(ctx, base, terminal_has_page, screen, Signed16(Load16(screen + 6796) + 1)));
        canFinish = !canGoOn;
    }
    if (nextSign != 0)
        Call(ctx, base, widget_set_visible, nextSign, canGoOn ? 1u : 0u);
    if (doneSign != 0)
        Call(ctx, base, widget_set_visible, doneSign, canFinish ? 1u : 0u);
    return isShown ? 1 : 0;
})

// Turns the pages of a terminal: the A button goes to the next one, the X button back.
//   In:  r3 screen: the terminal's screen
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(82497388, terminal_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Not during the disturbance (state 2). 13: a button was pressed
    if (Load32(screen + 6800) != 2 && Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
    {
        const uint32_t button = Load32(event + menu_events::kButton);
        if (button != menu_events::kA)
        {
            // 0 is the A button, 2 the X button; any other one does what it does on all screens
            if (button != menu_events::kX)
            {
                Call(ctx, base, screen_press_button, screen, event);
                return 0;
            }
            Call(ctx, base, terminal_show_page, screen, Signed16(uint32_t(Load16(screen + 6796)) - 1));
            return 1;
        }
        Call(ctx, base, terminal_show_page, screen, Signed16(uint32_t(Load16(screen + 6796)) + 1));
        return 1;
    }
    Call(ctx, base, screen_press_button, screen, event);
    return 0;
})

// A message that opens a page of the pause menu tells it for whom it is, and what the camera saw.
//   In:  r3 the message
//        r4 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(82497418, pause_part_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double second = Real(message + 184);
    const double first = Real(message + 180);
    CopyBytes(screen + 6792, message + 60, 8);
    // The other player
    CopyBytes(screen + 6800, message + 68, 8);
    // What the camera saw, 92 bytes, and two fractions of the pause menu, both only handed on here
    Store64(screen + 6808, Load64(message + 80));
    const uint32_t result = Call(ctx, base, memory_copy, screen + 6816, message + 88, 92u);
    StoreFloat(screen + 6908, first);
    StoreFloat(screen + 6912, second);
    return result;
})

// Sets up the message that opens the pause menu.
//   In:  r3 message: the message {.., +60 pairs of numbers (page, list), +124 how many, +128 user, +136 8 bytes, +144 92 bytes}
//        r4 controller: whose controller
//        r7 user: who opens it, 8 bytes, or 0
//        r8 second: 8 bytes, or 0
//        r9 state: what the camera saw, 92 bytes, or 0
//        r10 pages: pairs of numbers, or 0; how many of them stands on the stack, at +84
// (name unconfirmed)
H3_REPLACE_INT(824974C0, pause_message_create, {
    const uint32_t message = ctx.r3.u32, controller = ctx.r4.u32, user = ctx.r7.u32, second = ctx.r8.u32, state = ctx.r9.u32, pages = ctx.r10.u32;
    constexpr uint32_t kPauseMessageFunctions = 0x8204FF70;
    constexpr uint32_t kMostPages = 8, kCameraBytes = 92;
    // The ninth argument
    const uint32_t pageCount = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, screen_request_construct, message, menu::kStartMenu, controller, 4u, menu::kTopMost);
    Store32(message, kPauseMessageFunctions);
    // Room for 8 pairs, none yet. Then those of the caller
    FillWords(message + 60, kNone, kMostPages * 2);
    Store32(message + 124, pageCount);
    if (pages != 0)
        Call(ctx, base, memory_copy, message + 60, pages, pageCount << 3);
    // Whatever the caller doesn't have becomes 0: the account of the user, the other 8 bytes, and what the camera saw
    if (user != 0)
        CopyBytes(message + 128, user, 8);
    else
        Store64(message + 128, 0);
    Store64(message + 136, second != 0 ? Load64(second) : 0);
    if (state != 0)
        Call(ctx, base, memory_copy, message + 144, state, kCameraBytes);
    else
        Call(ctx, base, memory_fill, message + 144, 0u, kCameraBytes);
    return message;
})

// The message that opens the pause menu tells it for whom it is and which pages it opens at once.
//   In:  r3 the message
//        r4 screen: the pause menu
// (name unconfirmed)
H3_REPLACE_INT(824975F8, pause_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The 8 bytes of the user who opened it
    CopyBytes(screen + 6800, message + 128, 8);
    Store64(screen + 6808, Load64(message + 136));
    const uint32_t copyResult = Call(ctx, base, memory_copy, screen + 6816, message + 144, 92u);
    if (int32_t(Load32(message + 124)) <= 0)
        return copyResult;
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(message + 124)); ++index)
    {
        // The pages: pairs of numbers
        const uint32_t page = message + 60 + index * 8;
        const uint32_t pageCount = Load32(screen + 6912);
        // Room for 7 pages; the ones behind them are left out
        if (int32_t(pageCount) >= 7)
            continue;
        Store32(screen + 6912, pageCount + 1);
        const uint32_t pageCountOffset = pageCount << 3;
        const uint32_t pagesOfScreen = screen + 6912;
        const uint32_t pageCountEntry = pageCountOffset + pagesOfScreen;
        Store32(pageCountEntry + 4, Load32(page));
        Store32(pageCountEntry + 8, Load32(page + 4));
    }
    return copyResult;
})

// Tells which columns the list of the pause menu has: what is meant (kTarget) and the line's text (kItem).
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824976C8, pause_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { menu::kTarget });
    // Each column goes behind the last one
    AddColumns(columns, countAt, { menu::kItem });
    return ctx.r3.u32;
})

// Gives the name of the text for a line of the pause menu.
//   In:  r4 line: which line
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82497708, pause_list_get_number, {
    const uint32_t line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // No line, no text
    if (line == kNone)
        return 0;
    if (column != menu::kTarget && column != menu::kItem)
        return 0;
    const uint32_t isInProgress = Call(ctx, base, game_in_progress);
    // Kind 3 is the main menu. There the first line has a text of its own (below)
    if (!True(isInProgress) || Load32(TlsSlot(ctx, kGame) + 16) != 3)
    {
        if (line < 1)
        {
            // The first line depends on what is played
            const uint32_t firstLineText = Call(ctx, base, pause_get_first_line_text);
            if (firstLineText != kNone)
            {
                Store32(numberAt, firstLineText);
                return 1;
            }
        }
        else if (line == 1)
        {
            Store32(numberAt, menu::kStartMenuSettings);
            return 1;
        }
    }
    // In the main menu
    else
    {
        if (line < 1)
        {
            Store32(numberAt, menu::kStartMenuHq);
            return 1;
        }
        if (line == 1)
        {
            Store32(numberAt, menu::kStartMenuSettings);
            return 1;
        }
    }
    return 0;
})

// Closes the pause menu; the game goes on.
//   In:  r3 screen: the pause menu
// (name unconfirmed)
H3_REPLACE_INT(82497A20, pause_menu_close, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_close_and_free, screen);
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    uint32_t last = isPlayback;
    // A film goes on as fast as before
    if (True(isPlayback))
    {
        ctx.f1.f64 = Real(screen + 6908);
        last = Call(ctx, base, film_request_speed);
    }
    // Bit 4: the game stands still because of this menu. 2 is the reason "pause menu"
    if (Load8(TlsSlot(ctx, kGameTime)) == 0)
        return last;
    if (((uint32_t(Load16(TlsSlot(ctx, kGameTime) + 2)) >> 2) & 1) == 0)
        return last;
    return Call(ctx, base, game_time_set_paused, 0u, 2u);
})

// Opens the pause menu: writes the name of the player who pauses, and shows the ring of light of their controller.
//   In:  r3 screen: the pause menu
// (name unconfirmed)
H3_REPLACE_INT(82497AA8, pause_menu_open_parts, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t namePart = Call(ctx, base, widget_find_child, screen, widgets::kText, names::kPlayerName);
    const uint32_t picturePart = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kRingOfLight);
    Call(ctx, base, screen_open_with_script, screen);
    const uint32_t pageResult = Call(ctx, base, pause_menu_choose_page, screen);
    uint32_t last = pageResult;
    // 2512 bytes for each user; the name stands at the beginning of the second table
    if (namePart != 0)
    {
        const uint32_t firstControllerOffset = firstController * 2512;
        last = CallMethod(ctx, base, namePart, 140, firstControllerOffset + kUserName);
    }
    // Which of the four users, from the place of the data
    if (picturePart == 0)
        return last;
    const uint32_t firstControllerOffset = firstController * 2512;
    const uint32_t user = firstControllerOffset + kConsoleUsers;
    // The picture has four pieces, one for each of the console's four controllers
    const uint32_t fromFirstUser = user - kConsoleUsers;
    Store32(picturePart + 204, uint32_t(int32_t(fromFirstUser) / 2512));
    return last;
})

// Makes the list of the pause menu.
//   In:  r3 screen: the screen {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(82497B58, pause_menu_make_list, {
    constexpr uint32_t kPauseListFunctions = 0x8204FF80, kPauseListBegin = 0x8204FF84;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 268u);
    if (list == 0)
        return 0;
    Store32(list + 4, 0);
    Store32(list, kPauseListFunctions);
    Store32(list + 264, 0);
    const uint32_t isReady = CallIndirect(ctx, base, Load32(kPauseListBegin), list, menu::kTopMenu);
    return KeepList(ctx, base, screen, list, isReady);
})

// The pause menu begins without an open page, and nothing is remembered.
//   In:  r3 screen: the pause menu
// (name unconfirmed)
H3_REPLACE_INT(82497C28, pause_menu_initialize, {
    const uint32_t screen = ctx.r3.u32;
    // +6980 the open page, +6984 (byte) another one is to be opened: +6988 its name and +6992 the line that gets the light;
    // +6912 how many pages the message asks for
    Store32(screen + 6980, kNone);
    Store32(screen + 6988, kNone);
    Store32(screen + 6992, kNone);
    Store8(screen + 6984, 0);
    Store32(screen + 6912, 0);
    return Call(ctx, base, screen_dispose, screen);
})

// Keeps the pause menu up to date: closes it if the player is gone or mustn't pause, and stops the game while one plays alone.
//   In:  r3 screen: the pause menu {.., +6792 the user, 8 bytes, .., +6997 it has to stop the game}
//        r4 the time
// (name unconfirmed)
H3_REPLACE_INT(82497DA8, pause_menu_update, {
    constexpr uint32_t kIsClosing = 184, kIsClosed = 188, kClose = 192;  // methods of a screen
    constexpr uint32_t kUserBytes = 2512, kForMenu = 2;
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Close = [&] { CallMethod(ctx, base, screen, kClose, 0u, 1u); };
    // A test version of the game whose conditions weren't accepted. The same question as in pause_menu_open_2
    if (Load8(kIsTestVersion) != 0 && (Load32(kTestVersionAllows) == 0 || Load8(kTestNoticeWasRead) == 0))
    {
        // Nobody may use the menu now: close it and tell why
        if (const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u); message != 0)
        {
            Call(ctx, base, screen_request_construct, message, menu::kAlphaLockedDown, 255u, 4u, menu::kTopMost);
            Call(ctx, base, menu_message_post, message);
        }
        Close();
    }
    else
    {
        const uint32_t user = kConsoleUsers + Call(ctx, base, widget_get_first_controller, screen) * kUserBytes;
        // Is it still the same user, and signed in? If not, the menu closes
        const uint32_t accountAt = frame.Address(0);
        Call(ctx, base, controller_get_account_number, user, accountAt);
        if (True(Call(ctx, base, user_is_present, user)) && Load64(accountAt) == Load64(screen + 6792))
        {
            Call(ctx, base, pause_menu_choose_page, screen);
            Call(ctx, base, pause_menu_remove_old_pages, screen);
        }
        else
            Close();
    }

    // Stop the game, but only if nobody else plays
    const auto CanStop = [&] {
        if (!True(Call(ctx, base, game_has_several_players)))
            return true;
        // 2 and 4: this console only follows the leading one, so it can't stop the game
        const int32_t role = Byte(TlsSlot(ctx, kGame) + 20);
        return role != 2 && role != 4 && int32_t(Call(ctx, base, network_game_get_number)) <= 1;
    };
    const auto IsPaused = [&] {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        return Load8(time) != 0 && (Load16(time + 2) & 4) != 0;
    };
    if (Load8(screen + 6997) != 0 && !True(CallMethod(ctx, base, screen, kIsClosing)) && !True(CallMethod(ctx, base, screen, kIsClosed))
        && !IsPaused() && CanStop())
    {
        Call(ctx, base, game_time_set_paused, 1u, kForMenu);
        Store8(screen + 6997, 0);
    }
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// Closes all pages of the pause menu but the one that is chosen, as soon as that one is there.
//   In:  r3 screen: the pause menu {.., +6980 the name of the chosen page}
// (name unconfirmed)
H3_REPLACE_INT(824984B0, pause_menu_remove_old_pages, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Which page is chosen?
    const uint32_t pageName = Load32(screen + 6980);
    if (pageName == kNone)
        return screen;
    const uint32_t page = Call(ctx, base, widget_find_child, screen, widgets::kScreen, pageName);
    if (page == 0)
        return 0;
    // Function 47: the page isn't ready yet, so the old one stays a little longer
    const auto IsBusy = [&](uint32_t which) { return CallMethod(ctx, base, which, 188); };
    const uint32_t isBusy = IsBusy(page);
    if (True(isBusy))
        return isBusy;
    // All others go away: function 48 closes a page, for the reason 6
    for (uint32_t other = Call(ctx, base, widget_find_child_by_type, screen, widgets::kScreen); other != 0;
        other = Call(ctx, base, widget_find_child_by_type_second_list, other, widgets::kScreen))
        if (other != page && !True(IsBusy(other)))
            CallMethod(ctx, base, other, 192, 0u, 6u);
    return ctx.r3.u32;
})

// Closes the pause menu with all its pages.
//   In:  r3 screen: the pause menu
//        r4 second: handed on to the pages
//        r5 reason: why, 0 for no animation
// (name unconfirmed)
H3_REPLACE_INT(824987E0, pause_menu_close_all, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32, reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Kind 8: whole screens, and so the pages. Those that are about to close anyway (function 47) are left alone
    const uint32_t childByType = Call(ctx, base, widget_find_child_by_type, screen, widgets::kScreen);
    if (childByType != 0)
    {
        // The pages first
        for (uint32_t page = childByType; page != 0; page = Call(ctx, base, widget_find_child_by_type_second_list, page, widgets::kScreen))
        {
            const uint32_t isClosing = CallMethod(ctx, base, page, 188);
            if (!True(isClosing))
                CallMethod(ctx, base, page, 192, second, reason);
        }
    }
    return Call(ctx, base, menus_close_screen, kMenus, screen, reason);
})

// Opens a page of the pause menu and closes the one that was open.
//   In:  r3 screen: the pause menu
//        r4 page: the name of the page
//        r5 reason: why it opens
//        r6 firstList: a list that shall be lit at once, or kNone
//        r7 firstLine: and which of its lines
//        f1 nearness, f2 turn: how near the camera is to the figure of the player, and how the figure is turned: only handed on
// (name unconfirmed)
H3_REPLACE_INT(82498880, pause_menu_open_page, {
    constexpr uint32_t kPageMessageFunctions = 0x8204FE98;
    const double turn = ctx.f2.f64;
    const double nearness = ctx.f1.f64;
    const uint32_t screen = ctx.r3.u32, page = ctx.r4.u32, reason = ctx.r5.u32, firstList = ctx.r6.u32, firstLine = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t oldName = Load32(screen + 6980);
    uint32_t oldPage = 0;
    if (oldName != kNone)
        oldPage = Call(ctx, base, widget_find_child, screen, widgets::kScreen, oldName);
    Store32(screen + 6980, page);
    // Take memory for it; without memory it is left out
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 192u);
    if (message == 0)
        return 0;
    const uint32_t above = Load32(screen + 64);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t window = Call(ctx, base, screen_get_window, screen);
    // The message that opens the page
    Call(ctx, base, screen_request_construct, message, page, firstController, window, above);
    Store32(message, kPageMessageFunctions);
    CopyBytes(message + 60, screen + 6792, 8);
    // It says for whom it is
    CopyBytes(message + 68, screen + 6800, 8);
    // And what the camera saw when the game was paused
    Store64(message + 80, Load64(screen + 6808));
    Call(ctx, base, memory_copy, message + 88, screen + 6816, 92u);
    StoreFloat(message + 180, nearness);
    StoreFloat(message + 184, turn);
    // The old one goes
    if (oldPage != 0)
        CallMethod(ctx, base, oldPage, 192, 0u, reason);
    Store32(message + 24, reason);
    Store32(message + 48, Load32(screen + 200));
    if (firstList != kNone)
    {
        Store32(message + 32, firstList);
        Store32(message + 36, firstLine);
    }
    return Call(ctx, base, menu_message_post, message);
})

// Gives the name of the text for the first line of the pause menu, depending on what is played.
//   Out: r3 = the name, or kNone if nothing is played
// (name unconfirmed)
H3_REPLACE_INT(82498B10, pause_get_first_line_text, {
    GuestFrame frame(ctx, base, 16);
    // Is there a level, and is it more than the menu?
    if (TlsSlot(ctx, kGame) == 0 || Load8(TlsSlot(ctx, kGame) + 63520) == 0 || Load8(TlsSlot(ctx, kGame)) != 0 || Load8(TlsSlot(ctx, kGame) + 1) == 0)
        return kNone;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return menu::kStartMenuGameSavedFilm;
    // 1 the campaign, 2 multiplayer. The level editor runs as a kind of multiplayer game, so it is asked first
    const uint32_t gameKind = Load32(TlsSlot(ctx, kGame) + 16);
    if (gameKind == 1)
        return menu::kStartMenuGameCampaign;
    const uint32_t isRunning = Call(ctx, base, forge_is_running);
    if (True(isRunning))
        return menu::kStartMenuGameEditor;
    if (gameKind == 2)
        return menu::kStartMenuGameMultiplayer;
    return kNone;
})

// Closes the pause menu if it is open. Scripts of the levels use this.
// (name unconfirmed)
H3_REPLACE_INT(82498D20, pause_menu_close_for_script, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t pauseMenu = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kStartMenu);
    if (pauseMenu == 0)
        return 0;
    // Function 47 says that it closes already, function 48 closes it
    const uint32_t isClosing = CallMethod(ctx, base, pauseMenu, 188, 4u, menu::kStartMenu);
    if (True(isClosing))
        return isClosing;
    return CallMethod(ctx, base, pauseMenu, 192, 1u, 1u);
})

// Opens the pause menu for a user, if that is allowed and it isn't open already.
//   In:  r3 controller: the user's controller
//        r4 user: who opens it, 8 bytes
//        r5 second: 8 bytes
//        r6 state: 92 bytes
//        r7 pages: which pages it opens at once
//        r8 pageCount: how many pages
//        r9 always: 1 to open it again even if this user has it open
//   Out: r3 = 1 if it was opened
// (name unconfirmed)
H3_REPLACE_INT(82498DA0, pause_menu_open_2, {
    const uint32_t controller = ctx.r3.u32, user = ctx.r4.u32, second = ctx.r5.u32, state = ctx.r6.u32, pages = ctx.r7.u32, pageCount = ctx.r8.u32;
    const uint32_t always = ctx.r9.u32;
    GuestFrame frame(ctx, base, 96);
    // A test version of the game that the service has locked doesn't let anybody pause
    if (Load8(kIsTestVersion) != 0 && (Load32(kTestVersionAllows) == 0 || Load8(kTestNoticeWasRead) == 0))
        return 0;
    // Is it open already?
    const uint32_t pauseMenu = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kStartMenu);
    uint32_t isSameUser = 0;
    if (pauseMenu != 0)
    {
        const uint32_t firstController = Call(ctx, base, widget_get_first_controller, pauseMenu);
        isSameUser = firstController != controller ? 0u : 1u;
    }
    if (True(isSameUser) && !True(always))
        return 0;
    if (pauseMenu != 0)
        CallMethod(ctx, base, pauseMenu, 192, 0u, 1u);
    // Send the message that opens it
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 240u);
    if (memory == 0)
        return 1;
    // The ninth argument goes onto the stack
    Store32(frame.Address(4), pageCount);
    const uint32_t newPauseMessage = Call(ctx, base, pause_message_create, memory, controller, 0u, 0u, user, second, state, pages);
    if (newPauseMessage != 0)
        Call(ctx, base, menu_message_post, newPauseMessage);
    return 1;
})

// How much memory the page with the players keeps.
//   Out: r3 = 0xF000 bytes
// (name unconfirmed)
H3_REPLACE_INT(82499198, squad_page_get_message_room, {
    return 0xF000;
})

// Gives the name of the text for a line of the list of what can be done with a player.
//   In:  r4 line: which line
//        r6 numberAt: where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824991A8, squad_actions_get_number, {
    const uint32_t line = ctx.r4.u32, numberAt = ctx.r6.u32;
    // 0 join, 1 invite, 2 can't invite, 3 and more: send a message
    if (line >= 1)
    {
        if (line != 1)
        {
            if (line >= 3)
            {
                Store32(numberAt, menu::kOptionMessage);
                return 1;
            }
            Store32(numberAt, menu::kOptionCantinvite);
            return 1;
        }
        // Line 1
        Store32(numberAt, menu::kOptionInvite);
        return 1;
    }
    Store32(numberAt, menu::kOptionJoin);
    return 1;
})

// Chooses what can be done with a player of another group: look at them, join them, invite them. What isn't possible is taken out of the list.
//   In:  r3 the list
//        r4 squad: what is known of the group
//        r5 controller: the user
//        r6 line: which player of the group
// (name unconfirmed)
H3_REPLACE_INT(824991F8, squad_actions_choose, {
    const uint32_t list = ctx.r3.u32, squad = ctx.r4.u32, controller = ctx.r5.u32, line = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    // Is this user signed in to the internet service?
    const bool isOnline = True(Call(ctx, base, console_is_online))
        && Load8(kSignedInCanGoOnline + controller * 72) != 0
        && Load8(kSignedInIsOnline + controller * 72) != 0;
    // 280 bytes for each player of the group {.., +320 who it is, .., +400 and +401: the account is known}. Is that player here already?
    const uint32_t entry = line * 280 + squad;
    const bool isHere = Call(ctx, base, lobby_find_player, entry + 320) != kNone;
    const bool canWrite = isOnline && Load8(entry + 400) != 0 && Load8(entry + 401) != 0;
    const bool canJoin = !isHere && True(Call(ctx, base, found_game_can_be_joined, squad));
    // To invite somebody there must be room in this group, and it must not be closed (3)
    const auto HasRoom = [&] {
        const uint32_t playerLimit = Call(ctx, base, session_get_player_limit), playerCount = Call(ctx, base, session_get_player_count);
        return int32_t(playerCount) < int32_t(playerLimit);
    };
    const bool canInvite = canWrite && True(Call(ctx, base, session_is_active)) && !isHere && Call(ctx, base, squad_start_error_get) == 0
        && HasRoom() && Call(ctx, base, network_session_get_class) == 2 && Call(ctx, base, lobby_get_privacy) != 3;
    CallMethod(ctx, base, list, 92);
    // Take out what isn't possible
    const auto Remove = [&](uint32_t option) { return CallMethod(ctx, base, list, 96, names::kName, option); };
    if (!canJoin)
        Remove(menu::kOptionJoin);
    if (!canInvite)
        Remove(menu::kOptionInvite);
    Remove(menu::kOptionCantinvite);
    if (!canWrite)
        Remove(menu::kOptionMessage);
    return ctx.r3.u32;
})

// Tells which columns the list of details has: the title (kName) and what it says (kValue).
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(82499410, squad_details_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kName });
    // Each column goes behind the last one
    AddColumns(columns, countAt, { names::kValue });
    return ctx.r3.u32;
})

// Gives the name of a text for one of the 15 details: the column 668 is its title, the other one what it says.
//   In:  r4 line: which detail
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82499448, squad_details_get_number, {
    const uint32_t line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // There are 15 details. The original asks for them one after the other
    if (line > 14)
        return 0;
    if (line == 0)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kPartyLeaderInfo);
            return 1;
        }
        Store32(numberAt, menu::kPartyLeaderHeading);
        return 1;
    }
    // What the group does
    if (line == 1)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kModeInfo);
            return 1;
        }
        Store32(numberAt, menu::kModeHeading);
        return 1;
    }
    // Two texts for each of them
    if (line == 2)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kStatusInfo);
            return 1;
        }
        Store32(numberAt, menu::kStatusHeading);
        return 1;
    }
    // Level and difficulty, for the campaign
    if (line == 3)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kLevelInfo);
            return 1;
        }
        Store32(numberAt, menu::kLevelHeading);
        return 1;
    }
    if (line == 4)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kDifficultyInfo);
            return 1;
        }
        Store32(numberAt, menu::kDifficultyHeading);
        return 1;
    }
    // A film
    if (line == 5)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kFilmInfo);
            return 1;
        }
        Store32(numberAt, menu::kFilmHeading);
        return 1;
    }
    // The next four
    if (line == 6)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kPlaylistInfo);
            return 1;
        }
        Store32(numberAt, menu::kPlaylistHeading);
        return 1;
    }
    // How long the match still takes, and the points
    if (line == 7)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kTimeRemainingInfo);
            return 1;
        }
        Store32(numberAt, menu::kTimeRemainingHeading);
        return 1;
    }
    if (line == 8)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kScoreToWinInfo);
            return 1;
        }
        Store32(numberAt, menu::kScoreToWinHeading);
        return 1;
    }
    if (line == 9)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kLeadingScoreInfo);
            return 1;
        }
        Store32(numberAt, menu::kLeadingScoreHeading);
        return 1;
    }
    // The last ones
    if (line == 10)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kGameInfo);
            return 1;
        }
        Store32(numberAt, menu::kGameHeading);
        return 1;
    }
    if (line == 11)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kGameVariantInfo);
            return 1;
        }
        Store32(numberAt, menu::kGameVariantHeading);
        return 1;
    }
    // The map, and the changed form of it
    if (line == 12)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kMapInfo);
            return 1;
        }
        Store32(numberAt, menu::kMapHeading);
        return 1;
    }
    if (line == 13)
    {
        if (column != names::kName)
        {
            Store32(numberAt, menu::kMapVariantInfo);
            return 1;
        }
        Store32(numberAt, menu::kMapVariantHeading);
        return 1;
    }
    if (column != names::kName)
    {
        Store32(numberAt, menu::kTeamsInfo);
        return 1;
    }
    Store32(numberAt, menu::kTeamsHeading);
    return 1;
})

// The message that opens the page with a group tells it which player and which group it is.
//   In:  r3 the message
//        r4 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(82499BE8, squad_page_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    Store32(screen + 6792, Load32(message + 60));
    return Call(ctx, base, memory_copy, screen + 6800, message + 64, 5064u);
})

// Makes the 19 pieces of text that the page with a group fills in, each with its own function.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(82499CB8, squad_page_make_fill_ins, {
    constexpr uint32_t kPlayerNameWord = 0x8204FFF0, kPartyJoinableWord = 0x8205000C, kPlayerCountWord = 0x8205002C,
        kPlayerMaxWord = 0x82050048,
        kPartyLeaderInfoWord = 0x82050060, kModeInfoWord = 0x82050088, kStatusInfoWord = 0x820500A0, kLevelInfoWord = 0x820500BC,
            kDifficultyInfoWord = 0x820500D4,
        kFilmInfoWord = 0x820500F8, kPlaylistInfoWord = 0x82050110, kTimeRemainingInfoWord = 0x82050130, kScoreToWinInfoWord = 0x8205015C,
            kLeadingScoreInfoWord = 0x82050184,
        kGameInfoWord = 0x820501AC, kGameVariantInfoWord = 0x820501C4, kMapInfoWord = 0x820501EC, kMapVariantInfoWord = 0x82050200,
            kTeamsInfoWord = 0x82050224,
        kSquadPageFillPlayerName = 0x8249AC40, kSquadPageFillCanJoin = 0x8249AC80, kSquadPageFillOpenPlaces = 0x8249ACF8,
        kSquadPageFillAllPlaces = 0x8249AD40, kSquadPageFillLeaderName = 0x8249ADA8, kSquadPageFillGameKind = 0x8249ADD8,
        kSquadPageFillState = 0x8249AF58, kSquadPageFillMapNameAgain = 0x8249B068, kSquadPageFillDifficulty = 0x8249B070,
        kSquadPageFillText7076 = 0x8249B190, kSquadPageFillText6978 = 0x8249B1C0, kSquadPageFillTime = 0x8249B270,
        kSquadPageFillNumber7112 = 0x8249B2E0, kSquadPageFillNumber7114 = 0x8249B320, kSquadPageFillLevelKind = 0x8249B360,
        kSquadPageFillText7000 = 0x8249B440, kSquadPageFillMapName = 0x8249B470, kSquadPageFillText7044 = 0x8249B528,
        kSquadPageFillNumber7110 = 0x8249B558;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Take memory for it; without memory it is left out
    AddFillIn(ctx, base, screen, kPlayerNameWord, kSquadPageFillPlayerName);
    // The second one; the others go the same way
    AddFillIn(ctx, base, screen, kPartyJoinableWord, kSquadPageFillCanJoin);
    // How many places are open
    AddFillIn(ctx, base, screen, kPlayerCountWord, kSquadPageFillOpenPlaces);
    // The fourth one
    AddFillIn(ctx, base, screen, kPlayerMaxWord, kSquadPageFillAllPlaces);
    AddFillIn(ctx, base, screen, kPartyLeaderInfoWord, kSquadPageFillLeaderName);
    // The sixth one
    AddFillIn(ctx, base, screen, kModeInfoWord, kSquadPageFillGameKind);
    AddFillIn(ctx, base, screen, kStatusInfoWord, kSquadPageFillState);
    // The eighth one
    AddFillIn(ctx, base, screen, kLevelInfoWord, kSquadPageFillMapNameAgain);
    AddFillIn(ctx, base, screen, kDifficultyInfoWord, kSquadPageFillDifficulty);
    // The tenth one
    AddFillIn(ctx, base, screen, kFilmInfoWord, kSquadPageFillText7076);
    AddFillIn(ctx, base, screen, kPlaylistInfoWord, kSquadPageFillText6978);
    // The twelfth one
    AddFillIn(ctx, base, screen, kTimeRemainingInfoWord, kSquadPageFillTime);
    AddFillIn(ctx, base, screen, kScoreToWinInfoWord, kSquadPageFillNumber7112);
    // The fourteenth one
    AddFillIn(ctx, base, screen, kLeadingScoreInfoWord, kSquadPageFillNumber7114);
    AddFillIn(ctx, base, screen, kGameInfoWord, kSquadPageFillLevelKind);
    // The sixteenth one
    AddFillIn(ctx, base, screen, kGameVariantInfoWord, kSquadPageFillText7000);
    AddFillIn(ctx, base, screen, kMapInfoWord, kSquadPageFillMapName);
    // The eighteenth one
    AddFillIn(ctx, base, screen, kMapVariantInfoWord, kSquadPageFillText7044);
    // The last one: how many teams there are
    return AddFillIn(ctx, base, screen, kTeamsInfoWord, kSquadPageFillNumber7110);
})

// Makes the lists of the page with a group: its players, what can be done, and the details.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(8249A3E8, squad_page_make_lists, {
    constexpr uint32_t kActionListFunctions = 0x82050288, kActionListBegin = 0x8205028C, kDetailListFunctions = 0x820502F8,
        kDetailListBegin = 0x820502FC, kPlayerListFunctions = 0x820563F0,
        kPlayerListBegin = 0x820563F4;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t playerList = Call(ctx, base, menu_memory_allocate, 6056u);
    if (playerList != 0)
    {
        Call(ctx, base, player_list_construct, playerList, kNone);
        Store32(playerList, kPlayerListFunctions);
        const uint32_t isReady = CallIndirect(ctx, base, Load32(kPlayerListBegin), playerList, menu::kRoster);
        if (True(isReady))
        {
            if (Short(screen + 7116) > 0)
            {
                // 280 bytes for each player of the group, and 272 bytes for what the server says about them
                // Ask the internet server for each player's data
                for (uint32_t index = 0, playerData = screen + 0x2E58; int32_t(index) < Short(screen + 7116); ++index, playerData += 272)
                {
                    const uint32_t player = screen + 7120 + index * 280;
                    Call(ctx, base, memory_copy, playerData, player + 8, 272u);
                    Store8(frame.Address(7), 0);
                    Call(ctx, base, player_list_add_entry, playerList, 0u, kNone, player, playerData, kNone, 0u, 0u);
                }
            }
            Store32(((Load32(screen + 532) + 101) << 2) + screen, playerList);
            Store32(screen + 532, Load32(screen + 532) + 1);
        }
        else
        {
            // It couldn't be filled: away with it. The same below
            CallMethod(ctx, base, playerList, 0, 0u);
            Call(ctx, base, menu_memory_free, playerList);
        }
    }
    // What can be done with the player
    const uint32_t actionList = Call(ctx, base, menu_memory_allocate, 268u);
    if (actionList != 0)
    {
        Store32(actionList + 4, 0);
        Store32(actionList + 264, 0);
        Store32(actionList, kActionListFunctions);
        const uint32_t isReady = CallIndirect(ctx, base, Load32(kActionListBegin), actionList, menu::kGameDetailsMenu);
        if (True(isReady))
        {
            Store32(((Load32(screen + 532) + 101) << 2) + screen, actionList);
            const uint32_t chosenIndex = Load32(screen + 6792);
            Store32(screen + 532, Load32(screen + 532) + 1);
            const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
            Call(ctx, base, squad_actions_choose, actionList, screen + 6800, firstController, chosenIndex);
        }
        else
        {
            CallMethod(ctx, base, actionList, 0, 0u);
            Call(ctx, base, menu_memory_free, actionList);
        }
    }
    // The details
    const uint32_t detailList = Call(ctx, base, menu_memory_allocate, 268u);
    uint32_t last = detailList;
    if (detailList == 0)
        return last;
    Store32(detailList + 4, 0);
    Store32(detailList + 264, 0);
    Store32(detailList, kDetailListFunctions);
    const uint32_t isReady = CallIndirect(ctx, base, Load32(kDetailListBegin), detailList, menu::kGameDetailsInfo);
    if (True(isReady))
    {
        Store32(((Load32(screen + 532) + 101) << 2) + screen, detailList);
        Store32(screen + 532, Load32(screen + 532) + 1);
        const uint32_t chosenPlayer = Load32(screen + 6792);
        const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
        return Call(ctx, base, squad_rules_list_begin, detailList, screen + 6800, firstController, chosenPlayer);
    }
    CallMethod(ctx, base, detailList, 0, 0u);
    return Call(ctx, base, menu_memory_free, detailList);
})

// Makes the part of the page with a group that shows a list; the players have a kind of their own.
//   In:  r4 definition: how the designers describe the part: {.., +20 which list it shows}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(8249A680, squad_page_make_list_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 20) == menu::kRoster)
    {
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 584u);
        if (memory == 0)
            return 0;
        return Call(ctx, base, player_list_widget_construct, memory, 0u);
    }
    const uint32_t memory2 = Call(ctx, base, menu_memory_allocate, 320u);
    if (memory2 != 0)
        return Call(ctx, base, list_widget_initialize, memory2);
    return 0;
})

// Gives the signs and colors of the chosen player to a picture on the page with a group.
//   In:  r3 screen: the page {.., +6792 which player, .., +7116 how many}
//        r4 part: the part that asks: {.., +64 its name}
//        r5 lookAt: where to put them, 8 bytes
//   Out: r3 = 1 if there is such a player
// (name unconfirmed)
H3_REPLACE_INT(8249ABC0, squad_page_get_player_look, {
    const uint32_t screen = ctx.r3.u32, part = ctx.r4.u32, lookAt = ctx.r5.u32;
    // Only this picture shows a player
    if (Load32(part + 64) != menu::kPartyLeaderEmblem)
        return 0;
    const uint32_t player = Load32(screen + 6792);
    if (int32_t(player) < 0 || int32_t(player) >= Short(screen + 7116))
        return 0;
    // 280 bytes for each player; +342 to +348 are the signs and colors of their emblem
    const uint32_t playerOffset = player * 280;
    const uint32_t firstPlayer = screen + 6824;
    const uint32_t playerEntry = playerOffset + firstPlayer;
    Store16(lookAt, Load16(playerEntry + 342));
    Store16(lookAt + 2, Load16(playerEntry + 344));
    Store16(lookAt + 4, Load16(playerEntry + 346));
    Store16(lookAt + 6, Load16(playerEntry + 348));
    return 1;
})

// Writes the name of the chosen player.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249AC40, squad_page_fill_player_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, ustrncpy, text, Load32(screen + 6792) * 280 + screen + 7328, size);
    return 1;
})

// Writes whether one can join the group.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249AC80, squad_page_fill_can_join, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    // The screen itself reads its texts (function 31)
    Store16(frame.Address(0), 0);
    const uint32_t canBeJoined = Call(ctx, base, found_game_can_be_joined, screen + 6800);
    if (True(canBeJoined))
    {
        CallMethod(ctx, base, screen, 124, menu::kJoinableYes, frame.Address(0));
        // Yes. Below: no
        Call(ctx, base, ustrncpy, text, frame.Address(0), size);
        return 1;
    }
    CallMethod(ctx, base, screen, 124, menu::kJoinableNo, frame.Address(0));
    Call(ctx, base, ustrncpy, text, frame.Address(0), size);
    return 1;
})

// Writes how many can still join the group: the sum of two numbers, the open places for everybody and for invited players.
//   In:  r3 screen: the page {.., +6966 and +6968 the numbers}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249ACF8, squad_page_fill_open_places, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Which of the two is which isn't known
    const uint32_t second = Load16(screen + 6968);
    const uint32_t first = Load16(screen + 6966);
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, Signed16(second + first));
    return 1;
})

// Writes how many players the group can have: the sum of four numbers of places.
//   In:  r3 screen: the page {.., +6962 to +6968 the numbers}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249AD40, squad_page_fill_all_places, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // +6962 and +6964 are taken, +6966 and +6968 open (see squad_page_fill_open_places). +6962 is added as it is, the others
    // with a sign
    const uint32_t third = SignedShort(screen + 6966);
    const uint32_t fourth = SignedShort(screen + 6968);
    const uint32_t second = SignedShort(screen + 6964);
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, Signed16(fourth + third + second + uint32_t(Load16(screen + 6962))));
    return 1;
})

// Writes the name of the group's first player.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249ADA8, squad_page_fill_leader_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, ustrncpy, text, screen + 7328, size);
    return 1;
})

// Writes what kind of game the group is about to play.
//   In:  r3 screen: the page {.., +6970 the kind}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(8249ADD8, squad_page_fill_game_kind, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t kind = SignedShort(screen + 6970);
    // All texts are in the menus' common list (+28). Without it, nothing is written
    if (kind > 4)
    {
        // 0 the campaign
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, names::kUnknown, frame.Address(0));
        }
    }
    // Each kind has its own text
    else if (kind == 0)
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, menu::kCampaign, frame.Address(0));
        }
    }
    else if (kind == 1)
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, menu::kMatchmaking, frame.Address(0));
        }
    }
    // The other kinds
    else if (kind == 2)
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, menu::kCustomGame, frame.Address(0));
        }
    }
    else if (kind != 3)
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, menu::kTheater, frame.Address(0));
        }
    }
    else
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, menu::kMapeditor, frame.Address(0));
        }
    }
    // Give the text back
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    if (int32_t(length) <= 0)
        return 0;
    Call(ctx, base, ustrncpy, text, frame.Address(0), size);
    return 1;
})

// Writes what the group is doing just now; the screen itself knows the texts.
//   In:  r3 screen: the page {.., +6970 the kind of game, +6972 what the group does}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(8249AF58, squad_page_fill_state, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t state = SignedShort(screen + 6972);
    Store16(frame.Address(0), 0);
    // 0 the group is about to leave, 1 looks for a match, 2 waits in the lobby, 3 plays, 4 looks at the results
    if (state <= 4)
    {
        uint32_t textName = 0;
        uint32_t room = 0;
        // Function 31 of a screen reads one of its texts
        uint32_t readText = 0;
        // Each state has its own text
        if (state == 0)
        {
            textName = menu::kStatusInfoLeaving;
            room = frame.Address(0);
            readText = Load32(Load32(screen) + 124);
        }
        else if (state == 1)
        {
            textName = menu::kStatusInfoMatchmaking;
            room = frame.Address(0);
            readText = Load32(Load32(screen) + 124);
        }
        else if (state == 2)
        {
            textName = menu::kStatusInfoInPregameLobby;
            room = frame.Address(0);
            readText = Load32(Load32(screen) + 124);
        }
        else if (state != 3)
        {
            textName = menu::kStatusInfoInPostgameLobby;
            room = frame.Address(0);
            readText = Load32(Load32(screen) + 124);
        }
        else
        {
            // The game has begun: what it is depends on its kind, 3 the level editor, 4 a film
            const uint32_t kind = SignedShort(screen + 6970);
            if (kind != 3)
            {
                if (kind != 4)
                    textName = menu::kStatusInfoGameInProgress;
                else
                    textName = menu::kStatusInfoWatchingAFilm;
                readText = Load32(Load32(screen) + 124);
            }
            else
            {
                textName = menu::kStatusInfoEditingMap;
                readText = Load32(Load32(screen) + 124);
            }
            room = frame.Address(0);
        }
        CallIndirect(ctx, base, readText, screen, textName, room);
    }
    // Give the text back
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    if (int32_t(length) <= 0)
        return 0;
    Call(ctx, base, ustrncpy, text, frame.Address(0), size);
    return 1;
})

// Writes the name of the map.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(8249B068, squad_page_fill_map_name_again, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, squad_page_fill_map_name, screen, text, size);
})

// Writes how difficult the group's game is.
//   In:  r3 screen: the page {.., +7036 how difficult}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(8249B070, squad_page_fill_difficulty, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t difficulty = Load32(screen + 7036);
    // Shouldn't happen: it is shown as "normal". All texts are in the menus' common list (+28)
    if (difficulty > 3)
    {
        // 0 easy, 1 normal, 2 heroic, 3 legendary
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, names::kNormal, frame.Address(0));
        }
    }
    // Each has its own text
    else if (difficulty == 0)
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, names::kEasy, frame.Address(0));
        }
    }
    else if (difficulty == 1)
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, names::kNormal, frame.Address(0));
        }
    }
    // The most difficult one
    else if (difficulty != 2)
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, names::kLegendary, frame.Address(0));
        }
    }
    else
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, names::kHeroic, frame.Address(0));
        }
    }
    // Give the text back
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    if (int32_t(length) <= 0)
        return 0;
    Call(ctx, base, ustrncpy, text, frame.Address(0), size);
    return 1;
})

// Writes the text at +7076 of the page.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249B190, squad_page_fill_text_7076, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, ustrncpy, text, screen + 7076, size);
    return 1;
})

// Writes the text at +6978 of the page, or a fixed one if that is empty.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249B1C0, squad_page_fill_text_6978, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    // Letters of one byte become letters of two
    Call(ctx, base, text_widen, screen + 6978, text, size);
    if (size != 0 && Load16(text) != 0)
        return 1;
    // It is empty: take the fixed text (function 31 of a page looks it up), if there is one
    Store16(frame.Address(0), 0);
    CallMethod(ctx, base, screen, 124, menu::kPlaylistUnknown, frame.Address(0), 0u, 0u, 0u, 0u, 0u);
    if (int32_t(Call(ctx, base, wide_text_get_length, frame.Address(0))) > 0)
        Call(ctx, base, ustrncpy, text, frame.Address(0), size);
    return 1;
})

// Writes a time that belongs to the group.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(8249B270, squad_page_fill_time, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    // +11604 the time, in seconds
    const uint32_t seconds = Load32(screen + 11604);
    Store16(frame.Address(0), 0);
    const uint32_t isWritten = Call(ctx, base, time_print, seconds, 1u, 0u, frame.Address(0));
    if (!True(isWritten))
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the number at +7112 of the page.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249B2E0, squad_page_fill_number_7112, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Only the number is used; the other arguments are what the original left in the registers
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, SignedShort(screen + 7112));
    return 1;
})

// Writes the number at +7114 of the page.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249B320, squad_page_fill_number_7114, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Only the number is used; the other arguments are what the original left in the registers
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, SignedShort(screen + 7114));
    return 1;
})

// Writes the name of the campaign's level, or a common text for a map of another kind.
//   In:  r3 screen: the page {.., +6996 which level, .., +7032 which map}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(8249B360, squad_page_fill_level_kind, {
    constexpr uint32_t kBeforeLevelNames = 0x82033614;
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t map = Load32(screen + 7032);
    Store16(frame.Address(0), 0);
    // With a map of its own it is a game together
    if (map == kNone)
    {
        // One of the ten levels
        const uint32_t level = Load32(screen + 6996);
        if (int32_t(level) < 1 || int32_t(level) > 10)
            Store16(frame.Address(0), 0);
        else if (level <= 10)
            Call(ctx, base, string_id_get_text, Load32(kBeforeLevelNames + (level << 2)), frame.Address(0));
        else
            Call(ctx, base, string_id_get_text, names::kUnknown, frame.Address(0));
    }
    else
    {
        Store16(frame.Address(0), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, menu::kCoop, frame.Address(0));
        }
    }
    // Give the text back
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    if (int32_t(length) <= 0)
        return 0;
    Call(ctx, base, ustrncpy, text, frame.Address(0), size);
    return 1;
})

// Writes the text at +7000 of the page.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249B440, squad_page_fill_text_7000, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, ustrncpy, text, screen + 7000, size);
    return 1;
})

// Writes the name of the map that the group plays.
//   In:  r3 screen: the page {.., +6996 which level, .., +7032 which kind, .., +7040 which map}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(8249B470, squad_page_fill_map_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2944);
    const uint32_t kindOfMap = Load32(screen + 7032);
    Store16(frame.Address(864), 0);
    // Look up the map's description: 864 bytes, +8 the name
    if (kindOfMap != kNone)
    {
        const uint32_t isFound = Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(screen + 7040), frame.Address(0));
        if (True(isFound))
            Call(ctx, base, wchar_string_copy_1024, frame.Address(864), frame.Address(8));
    }
    else
    {
        // The campaign's levels are in a list of their own
        const uint32_t level = Load32(screen + 6996);
        if (int32_t(level) >= 1 && int32_t(level) <= 10)
        {
            const uint32_t isFound = Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(screen + 7040), frame.Address(0));
            if (True(isFound))
                Call(ctx, base, wchar_string_copy_1024, frame.Address(864), frame.Address(8));
        }
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(864));
    if (int32_t(length) <= 0)
        return 0;
    Call(ctx, base, ustrncpy, text, frame.Address(864), size);
    return 1;
})

// Writes the text at +7044 of the page.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249B528, squad_page_fill_text_7044, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, ustrncpy, text, screen + 7044, size);
    return 1;
})

// Writes how many teams the group's game has, or "none".
//   In:  r3 screen: the page {.., +7108 (byte) are there teams, +7110 (2 bytes) how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r7 fifth: the rest is only handed on
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(8249B558, squad_page_fill_number_7110, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2112);
    const uint32_t hasTeams = Load8(screen + 7108);
    Store16(frame.Address(32), 0);
    // The text for "no teams" is in the menus' common list (+28)
    if (hasTeams == 0)
    {
        Store16(frame.Address(32), 0);
        const uint32_t sharedGlobals = Call(ctx, base, user_interface_shared_globals_get);
        if (sharedGlobals != 0)
        {
            const uint32_t texts = Load32(sharedGlobals + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, menu::kTeamsInfoNone, frame.Address(32));
        }
        const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(32));
        // Without the list nothing is written
        if (int32_t(length) <= 0)
            return 0;
        Call(ctx, base, ustrncpy, text, frame.Address(32), size);
        return 1;
    }
    // Otherwise the number
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, SignedShort(screen + 7110));
    return 1;
})

// Prepares a picture of the display, such as the view through a telescope, to be drawn in the middle of its place.
//   In:  r3 user: for which user
//        r4 sprite: which piece of the picture
//        r5 widget: what is prepared: {middle, .., +12 colors, .., +44 the picture, .., +52 its place}
// (name unconfirmed)
H3_REPLACE_INT(824A07D0, hud_prepare_full_picture, {
    const uint32_t user = ctx.r3.u32, sprite = ctx.r4.u32, widget = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t stateEntry = Call(ctx, base, output_user_find_state_entry, user);
    const uint32_t pictures = Load32(kDisplaySettings);
    const uint32_t pictureSets = Load32(pictures + 4);
    uint32_t picture = 0;
    // In the campaign it is always the same picture
    // 520 bytes for each kind of display
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        picture = Load32(pictures + 88);
    }
    else
    {
        const uint32_t stateEntryOffset = stateEntry * 520;
        const uint32_t stateEntryEntry = stateEntryOffset + pictureSets;
        picture = Load32(stateEntryEntry + 376);
    }
    Call(ctx, base, bitmap_get_sprite_bounds, picture, sprite, 0u, frame.Address(48));
    StoreFloat(frame.Address(20), Real(frame.Address(80)));
    StoreFloat(frame.Address(28), Real(frame.Address(84)));
    const uint32_t right = Load32(frame.Address(68));
    const uint32_t top = Load32(frame.Address(72));
    const uint32_t bottom = Load32(frame.Address(76));
    const double oneToo = Real(kOne);
    const double nothing = Real(kZero);
    Store32(frame.Address(32), Load32(frame.Address(64)));
    StoreFloat(frame.Address(16), nothing);
    Store32(frame.Address(36), right);
    StoreFloat(frame.Address(24), nothing);
    Store32(frame.Address(40), top);
    Store32(frame.Address(44), bottom);
    ctx.f1.f64 = oneToo;
    ctx.f2.f64 = oneToo;
    // Where the corners are
    Call(ctx, base, screen_make_grid, frame.Address(16), frame.Address(16), frame.Address(32), widget, 0u, 0u, 0u);
    const double left = Real(widget + 52);
    const double rightEdge = Real(widget + 56);
    const double topEdge = Real(widget + 60);
    const double bottomEdge = Real(widget + 64);
    const double half = Real(kHalf);
    // The usual settings
    StoreFloat(widget + 16, half);
    StoreFloat(widget + 8, nothing);
    Store32(widget + 44, kNone);
    StoreFloat(widget + 12, oneToo);
    StoreFloat(widget + 20, nothing);
    Store32(widget + 48, 3);
    StoreFloat(widget + 24, nothing);
    StoreFloat(widget + 28, nothing);
    StoreFloat(widget + 32, nothing);
    StoreFloat(widget + 36, nothing);
    StoreFloat(widget + 40, nothing);
    // The middle of its place
    StoreFloat(widget, Single(Single(rightEdge - left) * half + left));
    StoreFloat(widget + 4, Single(Single(bottomEdge - topEdge) * half + topEdge));
    // The picture itself
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
    {
        const uint32_t stateEntryOffset = stateEntry * 520;
        const uint32_t stateEntryEntry = stateEntryOffset + pictureSets;
        const uint32_t textureAt = widget + 44;
        const uint32_t room = frame.Address(0);
        return Call(ctx, base, bitmap_get_image_texture, Load32(stateEntryEntry + 376), 0u, textureAt, room, 0u);
    }
    const uint32_t textureAt2 = widget + 44;
    const uint32_t room = frame.Address(0);
    return Call(ctx, base, bitmap_get_image_texture, Load32(pictures + 88), 0u, textureAt2, room, 0u);
})

// Finds the next group of players in the list from the internet server.
//   In:  r3 squad: the last one, or kNone for the first
//   Out: r3 = its number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(824A0B18, server_squads_get_next, {
    const uint32_t squad = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kNearbyIsReady) == 0)
        return kNone;
    // Begin behind the last one
    const uint32_t first = squad != kNone ? squad + 1 : 0;
    const uint32_t count = Load32(kNearbyCount);
    // Leave out numbers that belong to no group any more
    for (uint32_t index = first; int32_t(index) < int32_t(count); ++index)
        if (Call(ctx, base, nearby_game_get_by_index, index) != 0)
            return index;
    return kNone;
})

// Gives the description of a group in the list from the internet server, if it has from 1 to 16 players or none.
//   In:  r3 squad: which one
//   Out: r3 = the address of the description, or 0
// (name unconfirmed)
H3_REPLACE_INT(824A0BA0, server_squad_get_description, {
    const uint32_t squad = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // +372 how many players, +56 the description
    if (Load8(kNearbyIsReady) == 0)
        return 0;
    const uint32_t byIndex = Call(ctx, base, nearby_game_get_by_index, squad);
    if (byIndex == 0)
        return 0;
    const uint32_t playerCount = SignedShort(byIndex + 372);
    if (!(uint32_t(std::countl_zero(playerCount)) == 0 || int32_t(playerCount) > 16))
        return byIndex + 56;
    return 0;
})

// Asks a list of a menu how many lines it has.
//   In:  r3 the list
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824A0C78, list_call_20, {
    const uint32_t list = ctx.r3.u32;
    return CallMethod(ctx, base, list, 20);
})

// Finds the line of a list whose name (the column kName) is the given one.
//   In:  r4 only handed on
//        r5 the name
//   Out: r3 = the line, or kNone
// (name unconfirmed)
H3_REPLACE_INT(824A0C88, list_find_line_by_name, {
    const uint32_t list = ctx.r3.u32, second = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Function 6 of the list gives its first line, function 7 the next one, function 13 a number of a line
    const uint32_t firstLine = CallMethod(ctx, base, list, 24, second, name);
    if (firstLine == kNone)
        return kNone;
    for (uint32_t line = firstLine; line != kNone; line = CallMethod(ctx, base, list, 28, line))
    {
        const uint32_t functions = Load32(list);
        // Has this line a name at all, and is it the right one?
        Store32(frame.Address(0), kNone);
        const uint32_t hasName = CallIndirect(ctx, base, Load32(functions + 52), list, line, names::kName, frame.Address(0));
        if (True(hasName) && Load32(frame.Address(0)) == name)
            return line;
    }
    return kNone;
})

// A list that keeps its lines in a table begins with an empty table.
//   In:  r3 list: the list {.., +4 its name, +8 the table}
//        r4 name: its name
//   Out: r3 = 1 if it has a table
// (name unconfirmed)
H3_REPLACE_INT(824A0D98, stored_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t table = Load32(list + 8);
    // Mark the table (+41) as in use, and throw away what is in it
    if (table == 0)
        return 0;
    Store8(table + 41, 1);
    Call(ctx, base, piece_store_reset, table);
    Store32(list + 4, name);
    return 1;
})

// The end of a list that keeps its lines in a table.
//   In:  r3 list: the list {.., +8 the table}
// (name unconfirmed)
H3_REPLACE_INT(824A0DF8, stored_list_end, {
    constexpr uint32_t kListFunctions = 0x82050428, kStoredListFunctions = 0x82050498;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t table = Load32(list + 8);
    // While an object goes away, it gets the functions of each kind that it was built from, the last one first
    Store32(list, kStoredListFunctions);
    uint32_t last = table;
    // Give the table's memory back
    if (table != 0)
    {
        const uint32_t disposed = Call(ctx, base, data_dispose, table);
        Store32(list + 8, 0);
        last = disposed;
    }
    Store32(list, kListFunctions);
    return last;
})
