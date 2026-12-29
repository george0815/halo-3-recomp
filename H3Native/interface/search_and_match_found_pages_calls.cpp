// Functions for the page that is seen while other players are searched, and for the page that is seen when a match is found, where the
// players vote on the map.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"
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
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(821AB008, wide_text_append);
H3_GAME_FUNCTION(821B6FA8, bit_count);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(8239E078, user_show_friends_page);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823A2A88, session_stop_waiting_after_match);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246BA10, session_find_first_player_here);
H3_GAME_FUNCTION(8246BD20, session_find_local_player);
H3_GAME_FUNCTION(8246C0C0, next_lobby_player_is_here);
H3_GAME_FUNCTION(8246C3B8, other_session_has_player);
H3_GAME_FUNCTION(8246C698, network_session_get_player_entry);
H3_GAME_FUNCTION(8246C928, squad_player_get);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484760, time_print);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(824954F8, session_get_known_number);
H3_GAME_FUNCTION(824955B0, match_statistics_update_2);
H3_GAME_FUNCTION(824CC938, player_page_message_new);
H3_GAME_FUNCTION(824DA840, search_page_show_state);
H3_GAME_FUNCTION(824DAB48, search_page_show_hint);
H3_GAME_FUNCTION(824DAE10, search_page_animate);
H3_GAME_FUNCTION(824DB0D0, search_page_update_bar);
H3_GAME_FUNCTION(824DC590, match_page_show_state);
H3_GAME_FUNCTION(824DCA88, match_page_count_down);
H3_GAME_FUNCTION(824E8F78, player_list_construct);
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
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
}

// Writes the text "<their-size-minimum/>": how many players at least another group must have.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6892 the number}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9638, search_page_fill_size_minimum, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    // (0: the page isn't there)
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    const uint32_t description = screen + 6792;
    if (description != 0)
    {
        const uint32_t state = Load32(screen + 6792);
        // 1: it searches, 2: players are gathered, 3: the match gets ready
        if ((state == 1 || state == 2 || state == 3))
        {
            Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(screen + 6892));
        }
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<their-size-range/>": how many players another group may have, from .. to.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6892 the least, +6896 the most}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r7 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D96E8, search_page_fill_size_range, {
    constexpr uint32_t kRangeFormat = 0x82055720;
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    const uint32_t description = screen + 6792;
    if (description != 0)
    {
        const uint32_t state = Load32(screen + 6792);
        // 1: it searches, 2: players are gathered, 3: the match gets ready
        if ((state == 1 || state == 2 || state == 3))
        {
            Call(ctx, base, wide_text_print_1024, frame.Address(0), kRangeFormat, Load32(screen + 6892), Load32(screen + 6896));
        }
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<their-size-dynamic/>": how many players another group may have, as a range, or as one number if both are the same.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6892 the least, +6896 the most}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r7 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D97A0, search_page_fill_size_dynamic, {
    constexpr uint32_t kRangeFormat = 0x82055720;
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    const uint32_t description = screen + 6792;
    if (description != 0)
    {
        const uint32_t state = Load32(screen + 6792);
        // 1: it searches, 2: players are gathered, 3: the match gets ready
        if ((state == 1 || state == 2 || state == 3))
        {
            const uint32_t most = Load32(screen + 6896);
            const uint32_t least = Load32(screen + 6892);
            // One size only: a single number
            if (least == most)
            {
                const uint32_t textOfOne = frame.Address(0);
                Call(ctx, base, wide_text_print_1024, textOfOne, kNumberFormat, least);
                const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
                if (int32_t(length) <= 0)
                    return 0;
                const uint32_t mostLetters = size > 1024 ? 1024 : size;
                Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
                return 1;
            }
            const uint32_t textOfRange = frame.Address(0);
            Call(ctx, base, wide_text_print_1024, textOfRange, kRangeFormat, least, most);
        }
    }
    const uint32_t length2 = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // Give the text back, unless it is empty.
    if (int32_t(length2) <= 0)
        return 0;
    const uint32_t mostLettersToo = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLettersToo);
    return 1;
})

// Writes the text "<hopper-name/>": the name of the playlist.
//   In:  r3 screen: the page: {.., +6796 the name}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9870, search_page_fill_hopper_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    // The name comes with the description of the search (+6792, 248 bytes)
    Call(ctx, base, wchar_string_copy_1024, frame.Address(0), screen + 6796);
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<current-players/>": how many players are there already.
//   In:  r3 screen: the page: {.., +6864 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D99B0, search_page_fill_current_players, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(screen + 6864));
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<games-found/>": how many matches the search has found.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6924 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9A38, search_page_fill_games_found, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 1: it searches still
    if (state == 1)
    {
        Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(screen + 6924));
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<possible-matches/>": how many of the matches that were found would fit.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6928 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9AC8, search_page_fill_possible_matches, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 1: it searches still
    if (state == 1)
    {
        Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(screen + 6928));
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<need-more-player-count/>": how many players must still come before the match can begin.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6864 how many are there, .., +6904 how many are needed}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9B58, search_page_fill_need_more_players, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 2: the players are gathered
    if (state == 2)
    {
        const int32_t more = int32_t(Load32(screen + 6904) - Load32(screen + 6864));
        Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, uint32_t(std::max(more, 0)));
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<give-up-timer-seconds/>": how long it still waits for more players.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6912 the time}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9BF0, search_page_fill_give_up_timer, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 2: the players are gathered
    if (state == 2)
        Call(ctx, base, time_print, Load32(screen + 6912), 2u, 0u, frame.Address(0));
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<want-more-player-count/>": how many players could still come before the match is full.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6864 how many are there, .., +6908 how many there should be}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9C78, search_page_fill_want_more_players, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 2: the players are gathered
    if (state == 2)
    {
        const int32_t more = int32_t(Load32(screen + 6908) - Load32(screen + 6864));
        Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, uint32_t(std::max(more, 0)));
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<search-preference/>": what matters most to the player who searches.
//   In:  r3 screen: the page: {.., +6872 1 the skill, 2 the connection, 3 the language}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D9D10, search_page_fill_search_preference, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    const uint32_t preference = Load32(screen + 6872);
    // What the player has chosen on the page for the preference: 1 skill, 2 connection, 3 language
    Store16(frame.Address(0), 0);
    // The function at +124 of a screen gives a text of its own by its name
    switch (preference)
    {
    case 1:
        CallMethod(ctx, base, screen, 124, menu::kSearchPreferenceSkill, frame.Address(0));
        break;
    case 2:
        CallMethod(ctx, base, screen, 124, menu::kSearchPreferenceConnection, frame.Address(0));
        break;
    case 3:
        CallMethod(ctx, base, screen, 124, menu::kSearchPreferenceLanguage, frame.Address(0));
        break;
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<party-leader/>": the name of the first player who plays at this console, if no match goes on.
//   In:  r3 screen: the page: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D9DC8, search_page_fill_party_leader, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    uint32_t wasFound = 0;
    if (screen != 0)
    {
        Store16(frame.Address(0), 0);
        const uint32_t isInSession = Call(ctx, base, session_is_active);
        if (True(isInSession))
        {
            const uint32_t firstPlayerHere = Call(ctx, base, session_find_first_player_here);
            if (firstPlayerHere != kNone)
            {
                // The name lies at +200 of what is known about a player
                const uint32_t player = Call(ctx, base, squad_player_get, firstPlayerHere);
                if (player != 0)
                {
                    Call(ctx, base, ustrncpy, text, player + 200, size);
                    wasFound = 1;
                }
            }
        }
        const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
        // No text at all if there is nothing to say
        if (int32_t(length) > 0)
        {
            const uint32_t mostLetters = size > 1024 ? 1024 : size;
            Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
            return 1;
        }
    }
    return wasFound;
})

// Makes the sixteen pieces of text that the page for the search fills in: each has a name in the texts of the menu, such as "<hopper-name/>".
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824D9EE0, search_page_make_fill_ins, {
    constexpr uint32_t kTheirSkillMinimumWord = 0x82054338, kHopperNameWord = 0x82054430, kHopperPopulationWord = 0x8205444C,
        kSearchPreferenceWord = 0x82054474, kPartyLeaderWord = 0x820545A8,
        kCurrentPlayersWord = 0x820545C4, kTheirSkillRangeWord = 0x82055588, kTheirSkillDynamicWord = 0x820555B0,
            kTheirSizeMinimumWord = 0x820555DC, kTheirSizeRangeWord = 0x82055604,
        kTheirSizeDynamicWord = 0x82055628, kGamesFoundWord = 0x82055650, kPossibleMatchesWord = 0x8205566C, kNeedMorePlayerCountWord = 0x82055690,
            kWantMorePlayerCountWord = 0x820556C0,
        kGiveUpTimerSecondsWord = 0x820556F0, kFillSkillMinimum = 0x824D9498, kFillSkillRange = 0x824D94B0, kFillSkillDynamic = 0x824D9568,
        kFillSizeMinimum = 0x824D9638, kFillSizeRange = 0x824D96E8, kFillSizeDynamic = 0x824D97A0,
        kFillHopperName = 0x824D9870, kFillHopperPopulation = 0x824D98F0, kFillCurrentPlayers = 0x824D99B0,
        kFillGamesFound = 0x824D9A38, kFillPossibleMatches = 0x824D9AC8, kFillNeedMorePlayers = 0x824D9B58,
        kFillGiveUpTimer = 0x824D9BF0, kFillWantMorePlayers = 0x824D9C78, kFillSearchPreference = 0x824D9D10,
        kFillPartyLeader = 0x824D9DC8;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Each piece has 20 bytes: {functions, +4 its name in the texts, +8 0, +12 the page, +16 the function that writes it}.
    // Without memory the screen gets 0, and the text stays as it is
    AddFillIn(ctx, base, screen, kTheirSkillMinimumWord, kFillSkillMinimum);
    // From the least to the most, always two numbers
    AddFillIn(ctx, base, screen, kTheirSkillRangeWord, kFillSkillRange);
    // The same, but one number if both are the same
    AddFillIn(ctx, base, screen, kTheirSkillDynamicWord, kFillSkillDynamic);
    // How large the other groups may be, in the same three ways
    AddFillIn(ctx, base, screen, kTheirSizeMinimumWord, kFillSizeMinimum);
    AddFillIn(ctx, base, screen, kTheirSizeRangeWord, kFillSizeRange);
    AddFillIn(ctx, base, screen, kTheirSizeDynamicWord, kFillSizeDynamic);
    // The playlist
    AddFillIn(ctx, base, screen, kHopperNameWord, kFillHopperName);
    AddFillIn(ctx, base, screen, kHopperPopulationWord, kFillHopperPopulation);
    // How many players there are, and how many matches the search has found
    AddFillIn(ctx, base, screen, kCurrentPlayersWord, kFillCurrentPlayers);
    AddFillIn(ctx, base, screen, kGamesFoundWord, kFillGamesFound);
    // How many of those would fit
    AddFillIn(ctx, base, screen, kPossibleMatchesWord, kFillPossibleMatches);
    // How many more must come, how many more could come, and how long it waits for them
    AddFillIn(ctx, base, screen, kNeedMorePlayerCountWord, kFillNeedMorePlayers);
    AddFillIn(ctx, base, screen, kWantMorePlayerCountWord, kFillWantMorePlayers);
    AddFillIn(ctx, base, screen, kGiveUpTimerSecondsWord, kFillGiveUpTimer);
    // What matters most in the search
    AddFillIn(ctx, base, screen, kSearchPreferenceWord, kFillSearchPreference);
    // Who leads the group
    return AddFillIn(ctx, base, screen, kPartyLeaderWord, kFillPartyLeader);
})

// Opens the page that is seen while other players are searched. The place for the hints ("tips") holds a space at first.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824DA418, search_page_open, {
    constexpr uint32_t kOneSpace = 0x820587A8;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open_with_script, screen);
    const uint32_t tipsText = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kTips);
    // The function at +140 of a text gives it what it shows
    if (tipsText == 0)
        return 0;
    return CallMethod(ctx, base, tipsText, 140, kOneSpace);
})

// Makes the list with the players for the page for the search.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824DA478, search_page_make_list, {
    constexpr uint32_t kRosterFunctions = 0x82056468, kRosterHasName = 0x8205646C;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Without memory there is no list
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 6056u);
    if (list == 0)
        return 0;
    const uint32_t controller = Call(ctx, base, widget_get_controller, screen);
    Call(ctx, base, player_list_construct, list, controller);
    Store32(list, kRosterFunctions);
    // Is it the list for the name "roster"? Then it is one of the lists of the page (from +404 on), otherwise it is given back
    const uint32_t isRoster = CallIndirect(ctx, base, Load32(kRosterHasName), list, menu::kRoster);
    return KeepList(ctx, base, screen, list, isRoster);
})

// Keeps the page for the search up to date: how far it is, how many players there are, the picture and the help texts.
//   In:  r3 screen: the page {.., +6792 the state, 248 bytes, .., +23304 list of games, .., +23312 how many players use it}
//        r4 now: the time
// (name unconfirmed)
H3_REPLACE_INT(824DA550, search_page_update, {
    const uint32_t screen = ctx.r3.u32, now = ctx.r4.u32;
    enum State : uint32_t
    {
        kSearches = 1,
        kGathersPlayers = 2,
        kPreparesMatch = 3
    };
    GuestFrame frame(ctx, base, 320);
    const uint32_t playerList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kRoster);
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kSearchStage);
    // How many players use the playlist: only if the number was loaded for the one that is chosen now, and is more than 0
    const uint32_t listNumber = Load16(screen + 23304);
    uint32_t playersOnline = kNone;
    if (listNumber != 0xFFFF && listNumber == (Call(ctx, base, session_get_game_list_number) & 0xFFFF))
    {
        const uint32_t count = Load32(screen + 23312);
        if (int32_t(count) > 0)
            playersOnline = count;
    }
    // How far is the search? The page keeps the last of the three states
    Call(ctx, base, session_describe_state, frame.Address(0));
    Call(ctx, base, memory_copy, kSearchDescription, frame.Address(0), 248u);
    const uint32_t newState = Load32(frame.Address(0));
    if (newState == kSearches || newState == kGathersPlayers || newState == kPreparesMatch)
        Call(ctx, base, memory_copy, screen + 6792, frame.Address(0), 248u);
    if (playerList != 0)
        Store8(playerList + 323, 1);
    // The title and the texts, the hint, the signs, the bar for the time, and the statistics of the playlist
    Call(ctx, base, search_page_show_state, screen);
    Call(ctx, base, search_page_show_hint, screen);
    Call(ctx, base, search_page_animate, screen);
    Call(ctx, base, search_page_update_bar, screen, now);
    Call(ctx, base, match_statistics_update_2, screen + 7040, screen + 0x5B08, screen + 0x5B0C);
    const auto Show = [&](uint32_t kind, uint32_t name, bool isShown) {
        ShowPart(ctx, base, screen, kind, name, isShown);
    };
    Show(widgets::kGroup, menu::kSpinner, Load32(screen + 6792) == kPreparesMatch);
    // Some parts are seen only with more than one player
    Show(widgets::kText, menu::kPartyLeader, int32_t(Call(ctx, base, session_get_player_count)) > 1);
    Show(widgets::kPicture, menu::kPartyLeaderUnderline, int32_t(Call(ctx, base, session_get_player_count)) > 1);
    Call(ctx, base, widget_give_to_child, screen, menu::kHopperName, playersOnline == kNone ? menu::kHopperName : menu::kHopperWithPopulation);
    // One picture for each state
    if (picture != 0)
        Store32(picture + 204, Load32(screen + 6792));
    // The results of the last match, and the help text: with them or without
    const auto HasResults = [&] { return Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 && Load8(kStatisticsAreValid) != 0; };
    Show(widgets::kText, menu::kPostgameStats, HasResults());
    if (newState == kSearches || newState == kGathersPlayers)
        Call(ctx, base, screen_change_shown_part, screen, 1u, HasResults() ? menu::kMatchmakingSearchOnlineStats : menu::kMatchmakingSearchOnline);
    else if (newState == kPreparesMatch)
        Call(ctx, base, screen_change_shown_part, screen, 1u, menu::kMatchmakingSearchSettingUpMatch);
    return Call(ctx, base, screen_update_and_check_user, screen, now);
})

// Writes how far the search is: a title, a text, the step, and what it looks for.
//   In:  r3 screen: the page {.., +6792 the state, .., +6868 the list is ranked, .., +6876 the numbers, .., +6912 the step}
// (name unconfirmed)
H3_REPLACE_INT(824DA840, search_page_show_state, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t numbers = screen + 6876;
    const auto Say = [&](uint32_t part, uint32_t textName) { Call(ctx, base, widget_give_to_child, screen, part, textName); };
    // What it looks for: in unranked lists players alone (+16: groups of one at least) or groups, in ranked ones also groups of different sizes (+24)
    const auto SayWhatFor = [&](uint32_t unrankedAny, uint32_t unrankedParty, uint32_t rankedAny, uint32_t rankedParty, uint32_t rankedMixed) {
        const bool isRanked = Load8(screen + 6868) != 0;
        if (isRanked && Load8(numbers + 24) != 0)
            Say(menu::kStatus, rankedMixed);
        else if (Load32(numbers + 16) == 1)
            Say(menu::kStatus, isRanked ? rankedAny : unrankedAny);
        else
            Say(menu::kStatus, isRanked ? rankedParty : unrankedParty);
    };
    switch (Load32(screen + 6792))
    {
    case 1:
    {
        // It looks for other groups. How strict it is: first only ideal matches, then a skill nearly the same, then anybody
        constexpr uint32_t kStages[] = {
            menu::kStatusSearchStageIdeal, menu::kStatusSearchStageCloseSkill, menu::kStatusSearchStageForAny, menu::kStatusSearchStageDesperation};
        Say(menu::kPlayersInGame, menu::kRosterStatusNeedMore);
        Say(names::kTitle, menu::kTitleSearchingForMatch);
        if (const uint32_t step = Load32(screen + 6912); step <= 3)
            Say(menu::kStatusSearchStage, kStages[step]);
        SayWhatFor(menu::kStatusSearchingTargetUnrankedAny, menu::kStatusSearchingTargetUnrankedParty, menu::kStatusSearchingTargetRankedAny,
            menu::kStatusSearchingTargetRankedParty, menu::kStatusSearchingTargetRankedMixed);
        break;
    }
    case 2:
        // Matches were found: now the players are gathered
        Say(menu::kPlayersInGame, menu::kRosterStatusNeedMore);
        Say(names::kTitle, menu::kTitlePlayersFound);
        Say(menu::kStatusSearchStage, menu::kStatusSearchStageWaitingForMorePlayers);
        SayWhatFor(menu::kStatusAssemblingSummaryUnrankedAny, menu::kStatusAssemblingSummaryUnrankedParty, menu::kStatusAssemblingSummaryRankedAny,
            menu::kStatusAssemblingSummaryRankedParty, menu::kStatusAssemblingSummaryRankedMixed);
        break;
    case 3:
        // The match begins
        Say(menu::kPlayersInGame, menu::kRosterStatusHaveEnough);
        Say(names::kTitle, menu::kTitleGameSetup);
        Say(menu::kStatusSearchStage, menu::kStatusSearchStageSettingUpMatch);
        Say(menu::kStatus, menu::kStatusSettingUpMatch);
        break;
    }
    // Both the text and the picture for the preference are only shown when the leader has chosen one
    uint32_t left = 0;
    for (const uint32_t kind : {widgets::kText, widgets::kPicture})
    {
        const bool isKnown = Call(ctx, base, session_get_known_number) != 0;
        left = Call(ctx, base, widget_find_child, screen, kind, menu::kSearchPreference);
        if (left != 0)
            left = Call(ctx, base, widget_set_visible, left, isKnown ? 1u : 0u);
    }
    return left;
})

// The answer to the question whether to stop the search or to leave.
//   In:  r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824DB1D0, search_page_handle_answer, {
    const uint32_t answer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const bool isYes = Load32(answer + 24) == 0;
    switch (Load32(answer + 28))
    {
    // The leader ends the search for everybody
    case questions::kMatchmakingBackOutLeader:
        if (isYes)
            Call(ctx, base, session_stop_waiting_after_match);
        return 1;
    // Whoever is not the leader leaves the group alone
    case questions::kMatchmakingBackOutMember:
        if (isYes)
            Call(ctx, base, network_request_leaving, 0u);
        return 1;
    // The player has to choose first where to store
    case questions::kNeedToSelectStorageDeviceToSave:
        if (isYes)
            Call(ctx, base, user_begin_sign_in_check, Load32(answer + 16));
        return 1;
    default:
        return 0;
    }
})

// A button was pressed on the page for the search: B asks whether to stop it.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824DB278, search_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    constexpr uint32_t kBackButton = 13;
    GuestFrame frame(ctx, base, 304);
    const uint32_t state = frame.Address(0);
    Call(ctx, base, session_describe_state, state);
    Call(ctx, base, memory_copy, kSearchDescription, state, 248u);
    // Only while it still searches (1 or 2)
    const bool isSearching = Load32(state) == 1 || Load32(state) == 2;
    if (isSearching && Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
    {
        const uint32_t button = Load32(event + menu_events::kButton);
        const auto Controller = [&] { return Load32(event + menu_events::kController); };
        const auto MenuKind = [&] { return Load32(screen + 64); };
        // B: ask whether to stop. The leader of the group stops the search, another one leaves the group
        if (button == menu_events::kB)
        {
            const uint32_t isHost = Call(ctx, base, network_session_is_host);
            const uint32_t question = True(isHost) ? questions::kMatchmakingBackOutLeader : questions::kMatchmakingBackOutMember;
            // Take memory for it; without memory it is left out
            const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
            if (memory == 0)
                return 1;
            const uint32_t menuKind = MenuKind(), controller = Controller(), window = Call(ctx, base, screen_get_window, screen);
            const uint32_t request = Call(ctx, base, question_request_construct, memory, controller, window, menuKind, question, menuKind);
            if (request != 0)
            {
                Store32(request + 48, Load32(screen + 200));
                Call(ctx, base, menu_message_post, request);
            }
            return 1;
        }
        // Y opens the page of the console with the friends of the user
        if (button == menu_events::kY && True(Call(ctx, base, console_is_online)))
            Call(ctx, base, user_show_friends_page, Controller());
        // The Back button opens the page with the statistics of the last match, if there are any
        if (button == kBackButton && Call(ctx, base, match_statistics_get) != 0)
        {
            const uint32_t memory = Call(ctx, base, menu_memory_allocate, 60u);
            if (memory == 0)
                return 1;
            const uint32_t menuKind = MenuKind(), window = Call(ctx, base, screen_get_window, screen);
            const uint32_t request = Call(ctx, base, screen_request_construct, memory, menu::kCarnageReport, 255u, window, menuKind);
            if (request != 0)
                Call(ctx, base, menu_message_post, request);
            return 1;
        }
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// A player in the list was pressed: opens the page with that player.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824DB438, search_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    // Only the list of the players
    if (listName != menu::kRoster)
        return 0;
    // Which line is chosen (function 5 of the list), and which player it stands for (function 11 of the data)
    const uint32_t playerAt = frame.Address(0);
    Store32(playerAt, kNone);
    const uint32_t chosenLine = CallMethod(ctx, base, listPart, 20);
    if (!True(CallMethod(ctx, base, data, 44, chosenLine, menu::kPlayerIndex, playerAt)))
        return 1;
    // Both must still be in the session. If not, only a sound says that nothing happens
    const uint32_t controller = Load32(event + 16);
    const uint32_t self = Call(ctx, base, network_session_get_player_entry, Call(ctx, base, session_find_local_player, controller));
    const uint32_t other = Call(ctx, base, network_session_get_player_entry, Load32(playerAt));
    if (self == 0 || other == 0)
    {
        Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
        return 1;
    }
    // Open the page about that player. Without memory for it, it is left out
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 360u);
    if (memory == 0)
        return 1;
    const uint32_t menuKind = Load32(screen + 64), window = Call(ctx, base, screen_get_window, screen);
    const uint32_t message = Call(ctx, base, player_page_message_new, memory, menu::kPlayerSelect, controller, window, menuKind, self, other);
    if (message != 0)
    {
        Store32(message + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, message);
    }
    return 1;
})

// Writes the text "<playlist-name/>": the name of the playlist from which the match comes.
//   In:  r3 screen: the page: {.., +6796 the name}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DB980, match_page_fill_playlist_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    // The name comes with the description of the match (+6792, 248 bytes)
    Call(ctx, base, wide_string_copy_256, frame.Address(0), screen + 6796);
    const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<current-players/>": how many players are there.
//   In:  r3 screen: the page: {.., +6864 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DBA00, match_page_fill_current_players, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, Load32(screen + 6864));
    const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<current-veto-count/>": how many players want another match.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6884 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DBA88, match_page_fill_veto_count, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 4: a match was put together, and the players vote
    if (state == 4)
    {
        Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, Load32(screen + 6884));
    }
    const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<max-veto-count/>": how many votes are needed for another match.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6888 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DBB18, match_page_fill_most_vetoes, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 4: a match was put together, and the players vote
    if (state == 4)
    {
        Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, Load32(screen + 6888));
    }
    const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<local-veto-indicators/>": one sign for each player at this console who wants another match. Without any it is a space.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6900 one bit for each player who voted so}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DBBA8, match_page_fill_veto_signs, {
    constexpr uint32_t kOneSpace = 0x820587A8;
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2624);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 4: a match was put together, and the players vote
    if (state == 4)
    {
        const uint32_t functions = Load32(screen);
        Store16(frame.Address(512), 0);
        // The sign is a text of the page
        const uint32_t hasSign = CallIndirect(ctx, base, Load32(functions + 124), screen, 13u, frame.Address(512));
        if (True(hasSign))
        {
            // Each player of the match who plays at this console and has voted
            for (uint32_t player = 0; player < 16; ++player)
            {
                const uint32_t hasPlayer = Call(ctx, base, other_session_has_player, player);
                if (!True(hasPlayer))
                    continue;
                const uint32_t isHere = Call(ctx, base, next_lobby_player_is_here, player);
                if (True(isHere) && (ShiftBit(player) & Load32(screen + 6900)) != 0)
                {
                    Call(ctx, base, wide_text_append, frame.Address(0), frame.Address(512), 256u);
                    Store16(frame.Address(510), 0);
                }
            }
        }
        const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
        if (length == 0)
        {
            Call(ctx, base, wide_text_append, frame.Address(0), kOneSpace, 256u);
            Store16(frame.Address(510), 0);
        }
    }
    const uint32_t length2 = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // Give the text back, unless it is empty.
    if (int32_t(length2) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the texts "<veto-countdown-seconds/>" and "<game-start-countdown-seconds/>": how long until the vote is over, or the match begins.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6880 the seconds, one too many}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DBCD8, match_page_fill_countdown_seconds, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 4: a match was put together, and the players vote
    if (state == 4)
    {
        const int32_t seconds = int32_t(Load32(screen + 6880) - 1);
        Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, uint32_t(std::max(seconds, 0)));
    }
    const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<map-load-progress-percentage/>": how much of the map is loaded.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6876 how much, 0 to 100}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: whatever they hold; the function for texts keeps all registers
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DBD70, match_page_fill_load_progress, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (screen == 0)
        return 0;
    const uint32_t state = Load32(screen + 6792);
    Store16(frame.Address(0), 0);
    // 4: a match was put together, and the players vote
    if (state == 4)
    {
        Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, Load32(screen + 6876));
    }
    const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<game-variant-name/>": the name of the rules of the match.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6976 the name}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DBE00, match_page_fill_game_variant_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    // 4: a match was put together, and the players vote
    if (Load32(screen + 6792) == 4)
        Call(ctx, base, wide_string_copy_256, frame.Address(0), screen + 6976);
    const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // No text at all if there is nothing to say
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<map-variant-name/>": the name that a player gave the map, or the one of the level.
//   In:  r3 screen: the page: {.., +6792 what goes on, .., +6904 which level, +6908 the name of the changed map}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DBE88, match_page_fill_map_variant_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1408);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    // 4: a match was put together, and the players vote
    if (Load32(screen + 6792) == 4)
    {
        // The name that came with the match, or that of the game's own map.
        if (Load16(screen + 6908) != 0)
        {
            Call(ctx, base, wide_string_copy_256, frame.Address(0), screen + 6908);
            const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
            if (int32_t(length) <= 0)
                return 0;
            const uint32_t mostLetters = size > 256 ? 256 : size;
            Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
            return 1;
        }
        // Look for the level among all that are there
        const uint32_t isKnown = Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(screen + 6904), frame.Address(512));
        if (True(isKnown))
        {
            Call(ctx, base, wide_string_copy_256, frame.Address(0), frame.Address(520));
            const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
            if (int32_t(length) <= 0)
                return 0;
            const uint32_t mostLettersToo = size > 256 ? 256 : size;
            Call(ctx, base, ustrncpy, text, frame.Address(0), mostLettersToo);
            return 1;
        }
        Store16(frame.Address(0), 0);
    }
    const uint32_t length3 = Call(ctx, base, ustrnlen_256, frame.Address(0));
    // Give the text back, unless it is empty.
    if (int32_t(length3) <= 0)
        return 0;
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<party-leader/>": the name of the first player who plays at this console, if no match goes on.
//   In:  r3 screen: the page: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824DBF58, match_page_fill_party_leader, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    uint32_t wasFound = 0;
    if (screen != 0)
    {
        Store16(frame.Address(0), 0);
        const uint32_t isInSession = Call(ctx, base, session_is_active);
        if (True(isInSession))
        {
            const uint32_t firstPlayerHere = Call(ctx, base, session_find_first_player_here);
            if (firstPlayerHere != kNone)
            {
                // The name lies at +200 of what is known about a player
                const uint32_t player = Call(ctx, base, squad_player_get, firstPlayerHere);
                if (player != 0)
                {
                    Call(ctx, base, ustrncpy, text, player + 200, size);
                    wasFound = 1;
                }
            }
        }
        const uint32_t length = Call(ctx, base, ustrnlen_256, frame.Address(0));
        // No text at all if there is nothing to say
        if (int32_t(length) > 0)
        {
            const uint32_t mostLetters = size > 256 ? 256 : size;
            Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
            return 1;
        }
    }
    return wasFound;
})

// Makes the eleven pieces of text that the page for a found match fills in: each has a name in the texts of the menu.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824DC000, match_page_make_fill_ins, {
    constexpr uint32_t kPartyLeaderWord = 0x820545A8, kCurrentPlayersWord = 0x820545C4, kPlaylistNameWord = 0x820557F8,
        kVetoCountdownSecondsWord = 0x82055818, kCurrentVetoCountWord = 0x82055848,
        kMaxVetoCountWord = 0x82055870, kLocalVetoIndicatorsWord = 0x82055890, kGameStartCountdownSecondsWord = 0x820558C0,
            kMapLoadProgressPercentageWord = 0x820558FC,
            kGameVariantNameWord = 0x82055938, kMapVariantNameWord = 0x82055960, kFillPlaylistName = 0x824DB980, kFillCurrentPlayers = 0x824DBA00,
        kFillVetoCount = 0x824DBA88, kFillMostVetoes = 0x824DBB18, kFillVetoSigns = 0x824DBBA8,
        kFillCountdownSeconds = 0x824DBCD8, kFillLoadProgress = 0x824DBD70, kFillGameVariantName = 0x824DBE00,
        kFillMapVariantName = 0x824DBE88, kFillPartyLeader = 0x824DBF58;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Each piece has 20 bytes: {functions, +4 its name in the texts, +8 0, +12 the page, +16 the function that writes it}.
    // Without memory the screen gets 0, and the text stays as it is
    AddFillIn(ctx, base, screen, kPlaylistNameWord, kFillPlaylistName);
    // How many players there are
    AddFillIn(ctx, base, screen, kCurrentPlayersWord, kFillCurrentPlayers);
    // The vote: how long it goes on, how many want another match, how many are needed, and a sign for each vote of this console
    AddFillIn(ctx, base, screen, kVetoCountdownSecondsWord, kFillCountdownSeconds);
    AddFillIn(ctx, base, screen, kCurrentVetoCountWord, kFillVetoCount);
    AddFillIn(ctx, base, screen, kMaxVetoCountWord, kFillMostVetoes);
    AddFillIn(ctx, base, screen, kLocalVetoIndicatorsWord, kFillVetoSigns);
    // The start: how long until then (the same function as above), and how much of the map is loaded
    AddFillIn(ctx, base, screen, kGameStartCountdownSecondsWord, kFillCountdownSeconds);
    AddFillIn(ctx, base, screen, kMapLoadProgressPercentageWord, kFillLoadProgress);
    // What is played: the rules and the map
    AddFillIn(ctx, base, screen, kGameVariantNameWord, kFillGameVariantName);
    // The map, under the name that a player gave it
    AddFillIn(ctx, base, screen, kMapVariantNameWord, kFillMapVariantName);
    // Who leads the group
    return AddFillIn(ctx, base, screen, kPartyLeaderWord, kFillPartyLeader);
})

// Opens the page for a found match, with a sound.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824DC3A8, match_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open_with_script, screen);
    return Call(ctx, base, menu_play_sound, 17u, Load32(screen + 364));
})

// Keeps the page for a found match up to date: the votes, the seconds, the players. A sound is heard for each new vote.
//   In:  r3 screen: the page {.., +6792 the state, 248 bytes, .., +6876 the seconds, .., +6900 the votes, .., +7048 how many votes there
//          were}
//        r4 now: the time
// (name unconfirmed)
H3_REPLACE_INT(824DC3E0, match_page_update, {
    const uint32_t screen = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t playerList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kRoster), state = frame.Address(0);
    // What is the state? 4: a match was found
    constexpr uint32_t kIsFound = 4;
    Call(ctx, base, session_describe_state, state);
    Call(ctx, base, memory_copy, kSearchDescription, state, 248u);
    if (Load32(state) == kIsFound)
        Call(ctx, base, memory_copy, screen + 6792, state, 248u);
    if (playerList != 0)
        Store8(playerList + 323, 1);
    Call(ctx, base, match_page_show_state, screen);
    Call(ctx, base, match_page_count_down, screen);
    // The clock runs down
    const uint32_t clock = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kPrecaching);
    if (clock != 0)
    {
        const uint32_t secondsLeft = Load32(screen + 6792) == kIsFound ? Load32(screen + 6876) : 0;
        if (secondsLeft != 0)
            Call(ctx, base, widget_start_animation, clock, 30u, now - secondsLeft * 10, 1u);
        Call(ctx, base, widget_set_visible, clock, secondsLeft != 0 ? 1u : 0u);
    }
    // One more has voted
    const uint32_t votes = Load32(screen + 6792) == kIsFound ? Call(ctx, base, bit_count, Load32(screen + 6900)) : 0;
    if (Load32(screen + 6792) == kIsFound && int32_t(votes) > int32_t(Load32(screen + 7048)))
        Call(ctx, base, menu_play_sound, 5u, Load32(screen + 364));
    Store32(screen + 7048, votes);
    // Two parts are seen only with more than one player
    const auto ShowWithOthers = [&](uint32_t kind, uint32_t name) {
        const uint32_t hasOthers = int32_t(Call(ctx, base, session_get_player_count)) > 1 ? 1u : 0u,
                       part = Call(ctx, base, widget_find_child, screen, kind, name);
        if (part != 0)
            Call(ctx, base, widget_set_visible, part, hasOthers);
    };
    ShowWithOthers(widgets::kText, menu::kPartyLeader);
    ShowWithOthers(widgets::kPicture, menu::kPartyLeaderUnderline);
    return Call(ctx, base, screen_update_and_check_user, screen, now);
})
