// Functions for menus: numbers on the page with a player's results, storing changed rules, the report after a mission, the page that
// shows the search for matches, and saving pictures.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/random_seeds.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "interface/widget_kinds.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82085690, device_is_busy_with);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);
H3_GAME_FUNCTION(821BEC80, language_get_short_name);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821C2950, game_rules_copy_as_kind);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821E11F0, film_request_speed);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(82210E78, file_upload_begin);
H3_GAME_FUNCTION(82218B28, campaign_metagame_get_difficulty_multiplier);
H3_GAME_FUNCTION(82218BB0, campaign_metagame_get_skull_bonus);
H3_GAME_FUNCTION(82284128, stored_file_rename);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284BF0, content_file_set_description);
H3_GAME_FUNCTION(822AFE68, screenshot_file_header_make);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(823A27C0, party_session_is_host);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8246BA10, session_find_first_player_here);
H3_GAME_FUNCTION(8246C928, squad_player_get);
H3_GAME_FUNCTION(824796B0, lobby_count_all_players);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(824845F0, time_get_date_text);
H3_GAME_FUNCTION(82484760, time_print);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486A48, screen_set_text_of_part);
H3_GAME_FUNCTION(82486CA0, screen_get_constant);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(824ADA98, file_name_clean);
H3_GAME_FUNCTION(824CFF88, results_find_player);
H3_GAME_FUNCTION(824D42C0, rule_page_finish_storing);
H3_GAME_FUNCTION(824D4430, rule_page_continue_new_name);
H3_GAME_FUNCTION(824D4B18, rule_page_continue_moving);
H3_GAME_FUNCTION(824D5CB0, rule_page_use_rules);
H3_GAME_FUNCTION(824D6500, rule_page_can_store);
H3_GAME_FUNCTION(824D8FB0, report_page_write_multiplier);
H3_GAME_FUNCTION(824D9188, mission_get_multiplier);
H3_GAME_FUNCTION(824E0718, picture_store_page_make_name);
H3_GAME_FUNCTION(824E08D8, picture_store_page_make_description);
H3_GAME_FUNCTION(824E0A70, screen_picture_prepare);
H3_GAME_FUNCTION(824E0BE0, picture_store_page_make_small_picture);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(82580128, choice_find_value);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kWeaponTexts = 0x82021420;  // the names of the texts of the 61 kinds of weapons
    constexpr uint32_t kTextFormat = 0x8203E030;  // how a text is written
    constexpr uint32_t kPlaceSearchFunctions = 0x8203E204;  // the functions of the request for a place
    constexpr uint32_t kFileRequestFunctions = 0x82044674;  // the functions of the request for a file
    constexpr uint32_t kHintsFile = 0x8204527C;  // the name of the file with the hints
    constexpr uint32_t kSearchFormat = 0x8204E624;  // how a number of the search is written
    constexpr uint32_t kScreenFunctions = 0x8204E940;  // the functions of the simplest screen
    constexpr uint32_t kDecimalFormat = 0x820503CC;  // how a number with a point is written
    constexpr uint32_t kPlusFormat = 0x82054900;  // how a number with a plus is written
    constexpr uint32_t kTimesFormat = 0x82054908;  // how a count is written
    constexpr uint32_t kValueFormat = 0x82054DA0;  // how the number of a rule is written
    constexpr uint32_t kOfFormat = 0x82055720;  // how "one of so many" is written
    constexpr uint32_t kStorePictureWork = 0x824E0D30;  // the function that stores a picture
    constexpr uint32_t kPictureFence = 0x8315FBB0;  // shows when the graphics chip is done with it
}

// Writes the text "<kd-ratio/>": how many more enemies the player has killed in the last match than times the player has died.
//   In:  r3 screen: the page {.., +6800 the player's account}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D06A0, player_results_page_fill_kill_spread, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 576);
    // The statistics of the last match can only be read when they are complete
    const uint32_t isThere = Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0 ? 0u : 1u;
    const uint32_t results = True(isThere) && Load8(kStatisticsAreValid) != 0 ? kMatchStatistics : 0;
    uint32_t spread = 0;
    if (results != 0)
    {
        const uint32_t player = Call(ctx, base, results_find_player, results, screen + 6800);
        if (int16_t(player) != -1)
        {
            // 1,048 bytes for each player. The numbers are stored doubled (the lowest bit says that the number was changed): +16 kills,
            // +20 deaths
            const uint32_t playerOffset = Signed16(player) * 1048;
            const uint32_t playerResults = playerOffset + results;
            spread = (uint32_t(Load16(playerResults + 6016)) >> 1) - (uint32_t(Load16(playerResults + 6020)) >> 1);
        }
    }
    Store16(frame.Address(16), 0);
    // Only a number above 0 gets a sign, the plus
    if (!(ToReal(spread) > Real(kZero)))
    {
        const uint32_t numberText = frame.Address(16);
        Call(ctx, base, wide_text_print_256, numberText, kNumberFormat, spread);
        const uint32_t lettersOfNumber = capacity > 256 ? 256 : capacity;
        Call(ctx, base, ustrncpy, textAt, frame.Address(16), lettersOfNumber);
        return 1;
    }
    const uint32_t plusText = frame.Address(16);
    Call(ctx, base, wide_text_print_256, plusText, kPlusFormat, spread);
    const uint32_t lettersWithPlus = capacity > 256 ? 256 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(16), lettersWithPlus);
    return 1;
})

// Writes the text "<implement-name/>": the name of the weapon with which the player has killed most in the last match.
//   In:  r3 screen: the page {.., +7084 which of the 61 kinds of weapons}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D07B0, player_results_page_fill_implement_name, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2592);
    // The statistics of the last match can only be read when they are complete
    const uint32_t isThere = Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0 ? 0u : 1u;
    const uint32_t results = True(isThere) && Load8(kStatisticsAreValid) != 0 ? kMatchStatistics : 0;
    Store16(frame.Address(0), 0);
    if (results != 0)
    {
        const uint32_t weaponKind = Load32(screen + 7084);
        if (int32_t(weaponKind) >= 0 && int32_t(weaponKind) < 61)
        {
            const uint32_t settings = Call(ctx, base, user_interface_shared_globals_get);
            // +44 is the list of texts of the menus. Without it nothing is written
            if (settings != 0 && Load32(settings + 44) != kNone)
            {
                Store16(frame.Address(512), 0);
                const uint32_t isRead = Call(ctx, base, text_list_read, Load32(settings + 44), Load32(kWeaponTexts + (weaponKind << 2)),
                    frame.Address(512));
                if (True(isRead))
                    Call(ctx, base, wide_text_print_256, frame.Address(0), kTextFormat, frame.Address(512));
            }
        }
    }
    const uint32_t lettersMost = capacity > 256 ? 256 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(0), lettersMost);
    return 1;
})

// Writes the text "<headshots/>": how many enemies the player has killed with a shot into the head, with all weapons together.
//   In:  r3 screen: the page {.., +6800 the player's account}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D08C8, player_results_page_fill_headshots, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    // The statistics of the last match can only be read when they are complete
    const uint32_t isThere = Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0 ? 0u : 1u;
    const uint32_t results = True(isThere) && Load8(kStatisticsAreValid) != 0 ? kMatchStatistics : 0;
    uint32_t sum = 0;
    if (results != 0)
    {
        const uint32_t player = Call(ctx, base, results_find_player, results, screen + 6800);
        if (int16_t(player) != -1)
        {
            // The player's part has 12 bytes for each of the 61 kinds of weapons {+0 kills, .., +8 into the head}, from +318 on. The
            // numbers are stored doubled
            for (uint32_t weaponKind = 0; weaponKind < 61; ++weaponKind)
                sum = ((uint32_t(Load16(weaponKind * 12 + Signed16(player) * 1048 + results + 6000 + 326))) >> 1) + sum;
        }
    }
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, sum);
    const uint32_t lettersMost = capacity > 256 ? 256 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(0), lettersMost);
    return 1;
})

// Writes the text "<best-spree/>": how many enemies the player has killed at most in the last match without dying.
//   In:  r3 screen: the page {.., +6800 the player's account}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D09C8, player_results_page_fill_best_spree, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    // The statistics of the last match can only be read when they are complete
    const uint32_t isThere = Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0 ? 0u : 1u;
    const uint32_t results = True(isThere) && Load8(kStatisticsAreValid) != 0 ? kMatchStatistics : 0;
    uint32_t count = 0;
    if (results != 0)
    {
        const uint32_t player = Call(ctx, base, results_find_player, results, screen + 6800);
        if (int16_t(player) != -1)
            // 1,048 bytes for each player; the numbers are stored doubled (the lowest bit says that the number was changed)
            count = (uint32_t(Load16(Signed16(player) * 1048 + results + 6026))) >> 1;
    }
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, count);
    const uint32_t lettersMost = capacity > 256 ? 256 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(0), lettersMost);
    return 1;
})

// Writes the text "<implement-count/>": how many enemies the player has killed with that weapon.
//   In:  r3 screen: the page {.., +6800 the player's account, .., +7084 which of the 61 kinds of weapons}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D0AA0, player_results_page_fill_implement_kills, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    // The statistics of the last match can only be read when they are complete
    const uint32_t isThere = Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0 ? 0u : 1u;
    const uint32_t results = True(isThere) && Load8(kStatisticsAreValid) != 0 ? kMatchStatistics : 0;
    Store16(frame.Address(0), 0);
    if (results != 0)
    {
        const uint32_t weaponKind = Load32(screen + 7084);
        if (int32_t(weaponKind) >= 0 && int32_t(weaponKind) < 61)
        {
            const uint32_t player = Call(ctx, base, results_find_player, results, screen + 6800);
            if (int16_t(player) != -1)
                // The kills with this kind of weapon: 12 bytes for each kind, stored doubled
                Call(ctx, base, wide_text_print_256, frame.Address(0), kTimesFormat,
                    (uint32_t(Load16(weaponKind * 12 + Signed16(player) * 1048 + results + 6318))) >> 1);
        }
    }
    const uint32_t lettersMost = capacity > 256 ? 256 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(0), lettersMost);
    return 1;
})

// Writes the text "<rematch-timer/>": how many seconds are left until the next match begins, on the page after a match.
//   In:  r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D0E30, after_match_fill_rematch_timer, {
    const uint32_t textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2336);
    const uint32_t isMatchmaking = Call(ctx, base, life_cycle_is_matchmaking);
    if (!True(isMatchmaking))
        return 0;
    Call(ctx, base, session_describe_state, frame.Address(0));
    // What goes on just now {what, .., +84 the seconds that are left}. All pages use the same copy of it
    Call(ctx, base, memory_copy, kSearchDescription, frame.Address(0), 248u);
    // 5: the time after a match
    if (Load32(frame.Address(0)) != 5)
        return 0;
    const uint32_t seconds = Load32(frame.Address(84));
    Store16(frame.Address(256), 0);
    Call(ctx, base, wide_text_print_1024, frame.Address(256), kSearchFormat, seconds);
    const uint32_t lettersMost = capacity > 1024 ? 1024 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(256), lettersMost);
    return 1;
})

// Writes how many players are in the lobby now.
//   In:  r4 where to put the text; r5 how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D3198, lobby_get_number_text, {
    const uint32_t textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t playerCount = Call(ctx, base, lobby_count_all_players);
    Call(ctx, base, wide_text_print, textAt, capacity, kNumberFormat, playerCount);
    return 1;
})

// Takes a page for the rules apart, and gives its memory back if that is wanted. A request that still runs is stopped.
//   In:  r3 screen: the page
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(824D39E8, rule_name_page_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // 1 to 3: the online service is still being asked whether the name of the rules is allowed. Nobody waits for that any more
    const uint32_t requestState = Load16(screen + 9714);
    Store32(screen + 9708, kPlaceSearchFunctions);
    if (int16_t(requestState) == 1 || int16_t(requestState) == 2 || int16_t(requestState) == 3)
    {
        const uint32_t request = screen + 9708;
        Call(ctx, base, system_task_cancel, request);
    }
    // Only the simplest part of a page is left now
    Store32(screen, kScreenFunctions);
    Call(ctx, base, menu_delete_parts, screen);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, screen);
    }
    return screen;
})

// Keeps the page with the rules up to date, and goes on with storing them.
//   In:  r3 screen: the page: {.., +228 the shown part, .., +6792 the rules, .., +7404 the rules before, .., +8220 what it does, +8224,
//          +8228, .., +71012 since when the waiting window is there}
//        r4 time: to r10: only handed on
//   Out: r3 = whether the screen stays
// (name unconfirmed)
H3_REPLACE_INT(824D4150, rule_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t state = Load32(screen + 8220);
    // What the page does at the moment. 0: nothing, 1 to 3: it stores the rules, asks for a new name, or moves them. Anything else puts the old rules
    // back
    switch (state)
    {
    case 0:
    {
        // The window that tells that something is being stored stays for at least three seconds, so that one can read it
        const uint32_t waitWindow = Call(ctx, base, widget_find_child, screen, widgets::kScreen, menu::kInProgress);
        if (waitWindow != 0)
        {
            const uint32_t isClosing = CallMethod(ctx, base, waitWindow, 188);
            if (!True(isClosing))
            {
                const uint32_t now = Load32(kMenuTime);
                Barrier();
                if ((now - Load32(screen + 71012)) >= 3000)
                {
                    CallMethod(ctx, base, waitWindow, 192, 0u, 1u);
                    Store32(screen + 71012, 0);
                }
            }
        }
        break;
    }
    case 1:
        Call(ctx, base, rule_page_finish_storing, screen);
        break;
    case 2:
        Call(ctx, base, rule_page_continue_new_name, screen, time, third, fourth, fifth, sixth, seventh);
        break;
    case 3:
        Call(ctx, base, rule_page_continue_moving, screen, 0u, third, fourth, fifth, sixth, seventh);
        break;
    default:
        Call(ctx, base, game_rules_copy, screen + 6792, screen + 7404);
        Store32(screen + 8220, 0);
        Store32(screen + 8224, kNone);
        Store32(screen + 8228, 0);
        break;
    }
    const uint32_t shownPart = Load32(screen + 228);
    // Can they be stored?
    if (shownPart != 0)
    {
        const uint32_t canStore = Call(ctx, base, rule_page_can_store, Load32(screen + 6792));
        const uint32_t partName = True(canStore) ? menu::kButtonKeyGameOptionsPartyLeader : menu::kButtonKeyGameOptionsNonPartyLeader;
        // Only exchange the line with the buttons if another one is needed
        if (Load32(shownPart + 64) != partName)
            Call(ctx, base, screen_change_shown_part, screen, 1u, partName);
    }
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// Looks whether the rules were stored, tells it with a message if it failed, and closes the file.
//   In:  r3 screen: the page: {.., +6792 the rules, .., +7404 the rules before, .., +8220 what it does, .., +9188 the user, .., +70996
//          the work, +71000 1 = it worked, +71004 1 = finished, +71008 the file}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D42C0, rule_page_finish_storing, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t last = 0;
    uint32_t isStored = 0;
    uint32_t isOver = 0;
    if (Load32(screen + 70996) == kNone)
    {
        // The work couldn't even begin
        last = Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveGameVariantFailed, 0u, 0u, 255u, 0u, 1u);
        isOver = 1;
    }
    else
    {
        const uint32_t isFinished = Load32(screen + 71004);
        Barrier();
        // The writing is over.
        if (isFinished == 1)
        {
            const uint32_t hasWorked = Load32(screen + 71000);
            Barrier();
            // It worked: the next game uses these rules. If not, a message says so
            if (hasWorked == 1)
            {
                const uint32_t used = Call(ctx, base, rule_page_use_rules, screen);
                Store32(screen + 70996, kNone);
                last = used;
                isStored = 1;
            }
            else
            {
                const uint32_t shown = Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveGameVariantFailed, 0u, 0u, 255u, 0u, 1u);
                Store32(screen + 70996, kNone);
                last = shown;
            }
            isOver = 1;
        }
        else
        {
            // It is still being written.
            last = screen;
        }
    }
    if (True(isOver))
    {
        const uint32_t file = Load32(screen + 71008);
        Barrier();
        // Close the file.
        if (file != kNone)
        {
            const uint32_t user = Load32(screen + 9188);
            const uint32_t openFile = Load32(screen + 71008);
            Barrier();
            const uint32_t closed = Call(ctx, base, content_file_let_go, user * 672 + kStoredFiles, openFile, 0u);
            Barrier();
            const uint32_t fileAt = screen + 0x11560;
            Exchange(base, fileAt, kNone);
            last = closed;
        }
        Store32(screen + 8220, 0);
        Store32(screen + 8224, kNone);
        Store32(screen + 8228, 0);
        // From now on these are the rules "before": what the page compares with to see whether something was changed
        if (True(isStored))
            return Call(ctx, base, game_rules_copy_as_kind, screen + 7404, screen + 6792);
    }
    return last;
})

// Shows the window that tells that rules are being stored.
//   In:  r3 screen: the page: {.., +200, .., +71012 since when}
//        r4 user: which user
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D6468, rule_page_show_storing, {
    const uint32_t screen = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Take memory for it; without memory it is left out
    const uint32_t waitWindow = Call(ctx, base, menu_memory_allocate, 72u);
    if (waitWindow == 0)
        return 0;
    const uint32_t window = Call(ctx, base, screen_get_window, screen);
    Call(ctx, base, wait_window_request_construct, waitWindow, user, window, menu::kGameVariantSaveProgressTitle,
        menu::kGameVariantSaveProgressMessage);
    Store32(waitWindow + 48, Load32(screen + 200));
    const uint32_t screenName = Call(ctx, base, menu_message_post, waitWindow);
    // It has to stay for a while, so note when it came (rule_page_update looks at that)
    const uint32_t now = Load32(kMenuTime);
    Barrier();
    Store32(screen + 71012, now);
    return screenName;
})

// Writes the value of the lit rule: a number, or a text that belongs to it.
//   In:  r3 screen: the page {.., +216 the lit part, .., +220 (byte) 1 = the light is on the page itself}
//        r4 name: which value
//        r5 textAt: where to put the text
//        r6 capacity: how many letters fit there
//   Out: r3 = 1 if there is one
H3_REPLACE_INT(824D6568, rule_page_get_value_text, {
    const uint32_t screen = ctx.r3.u32, name = ctx.r4.u32, textAt = ctx.r5.u32, capacity = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2160);
    const uint32_t lit = Load32(screen + 216);
    if (Load8(screen + 220) != 0 || lit == 0)
        return 0;
    // Which line of the list is it?
    const uint32_t line = CallMethod(ctx, base, lit, 20, name, textAt, capacity);
    if (line == kNone)
        return 0;
    const uint32_t list = Call(ctx, base, widget_find_own_list, lit), data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    if (data == 0)
        return 0;
    if (True(CallMethod(ctx, base, data, 44, line, name, frame.Address(36))))
    {
        Call(ctx, base, wide_text_print, textAt, capacity, kValueFormat, Load32(frame.Address(36)));
        return 1;
    }
    // It isn't a number: then it is the name of a text, for which the page looks up the words
    if (!True(CallMethod(ctx, base, data, 52, line, name, frame.Address(32))))
        return 0;
    Store16(frame.Address(48), 0);
    if (!True(CallMethod(ctx, base, screen, 124, Load32(frame.Address(32)), frame.Address(48))))
        return 0;
    Call(ctx, base, ustrncpy, textAt, frame.Address(48), capacity);
    return 1;
})

// Writes the text "<rematch-timer/>": how many seconds are left until the next match begins, on the page with the report of a match. It shows one
// second less than there are, but never less than 0.
//   In:  r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D8920, report_page_fill_rematch_timer, {
    const uint32_t textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2336);
    const uint32_t isMatchmaking = Call(ctx, base, life_cycle_is_matchmaking);
    if (!True(isMatchmaking))
        return 0;
    Call(ctx, base, session_describe_state, frame.Address(0));
    // What goes on just now {what, .., +80 (byte) whether the time runs, +84 the seconds that are left}
    Call(ctx, base, memory_copy, kSearchDescription, frame.Address(0), 248u);
    // 5: the time after a match
    if (Load32(frame.Address(0)) != 5 || Load8(frame.Address(80)) == 0)
        return 0;
    const int32_t others = int32_t(Load32(frame.Address(84)) - 1);
    Store16(frame.Address(256), 0);
    Call(ctx, base, wide_text_print_1024, frame.Address(256), kSearchFormat, uint32_t(std::max(others, 0)));
    const uint32_t lettersMost = capacity > 1024 ? 1024 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(256), lettersMost);
    return 1;
})

// Writes the factor of the points for the difficulty of a mission.
//   In:  r3 screen: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 in the campaign
// (name unconfirmed)
H3_REPLACE_INT(824D90B8, report_page_get_difficulty_text, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        Call(ctx, base, campaign_metagame_get_difficulty_multiplier);
        const double factor = ctx.f1.f64;
        ctx.f1.f64 = factor;
        Call(ctx, base, report_page_write_multiplier, screen, 0u, textAt, capacity);
        return 1;
    }
    return 0;
})

// Writes the factor of the points for the skulls.
//   In:  r3 screen: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 in the campaign
// (name unconfirmed)
H3_REPLACE_INT(824D9118, report_page_get_skull_text, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        Call(ctx, base, campaign_metagame_get_skull_bonus);
        const double factor = ctx.f1.f64;
        ctx.f1.f64 = factor;
        Call(ctx, base, report_page_write_multiplier, screen, 0u, textAt, capacity);
        return 1;
    }
    return 0;
})

// Writes the whole factor of the points for a mission.
//   In:  r3 screen: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 in the campaign
// (name unconfirmed)
H3_REPLACE_INT(824D9270, report_page_get_factor_text, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return 0;
    Call(ctx, base, mission_get_multiplier);
    const double factor = ctx.f1.f64;
    ctx.f1.f64 = factor;
    Call(ctx, base, report_page_write_multiplier, screen, 0u, textAt, capacity);
    return 1;
})

// Writes the factor for the time together with the whole factor.
//   In:  r3 screen: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 in the campaign
// (name unconfirmed)
H3_REPLACE_INT(824D9350, report_page_get_time_text, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return 0;
    Call(ctx, base, mission_get_multiplier);
    const double factor = ctx.f1.f64;
    // Are points counted in this game (bit 1)? +9264 is the factor for the time
    const uint32_t metagame = TlsSlot(ctx, tls::kCampaignScore) != 0
        && (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 2) != 0 ? TlsSlot(ctx, tls::kCampaignScore) : 0;
    ctx.f1.f64 = Single(Real(metagame + 9264) * factor);
    Call(ctx, base, report_page_write_multiplier, screen, 0u, textAt, capacity);
    return 1;
})

// Writes how many players use the chosen list of games just now.
//   In:  r3 screen: the page: {.., +23304 which list, .., +23312 how many players}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is a text
// (name unconfirmed)
H3_REPLACE_INT(824D98F0, search_page_fill_hopper_population, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    if (screen == 0)
        return 0;
    Store16(frame.Address(0), 0);
    const uint32_t countedList = Load16(screen + 23304);
    int32_t players = 0;
    // The number counts only for the list that is chosen now
    if (countedList != 0xFFFF && countedList == uint32_t(uint16_t(Call(ctx, base, session_get_game_list_number))))
        players = int32_t(Load32(screen + 23312));
    Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, uint32_t(std::max(players, 0)));
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
    // No text at all without a page or a list
    if (int32_t(length) <= 0)
        return 0;
    const uint32_t lettersMost = capacity > 1024 ? 1024 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(0), lettersMost);
    return 1;
})

// Takes the page of the search for matches apart, and gives its memory back if that is wanted.
//   In:  r3 screen: the page
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(824D9E70, search_page_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The files that it has asked the online service for: the hints, and how many players there are in each list
    Store32(screen + 11200, kFileRequestFunctions);
    const uint32_t hintsRequest = screen + 0x2BC0;
    Call(ctx, base, wanted_file_end, hintsRequest);
    Store32(screen + 7040, kFileRequestFunctions);
    const uint32_t populationRequest = screen + 7040;
    Call(ctx, base, wanted_file_end, populationRequest);
    // Only the simplest part of a page is left now
    Store32(screen, kScreenFunctions);
    Call(ctx, base, menu_delete_parts, screen);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, screen);
    }
    return screen;
})

// Shows a hint during the search for matches. The leader chooses it by chance, all others show the same one.
//   In:  r3 screen: the page: {.., +11200 the request for the file, .., +23288 the hints, .., +23296 since when, +23300 which one}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824DAB48, search_page_show_hint, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2400);
    const uint32_t path = frame.Address(16), hintAt = frame.Address(0), sizeAt = frame.Address(0), fileAt = frame.Address(4),
                   text = frame.Address(288);
    // Which file it wants: {the path, 256 letters, +256 (2 numbers), +264 600, +268}. What the numbers mean isn't known for sure
    Store8(path, 0);
    Store32(path + 256, 0);
    Store32(path + 260, 0);
    Store32(path + 264, 600);
    Store32(path + 268, 0);
    Call(ctx, base, storage_format_path, path);
    // The file with the hints, in the language of the user
    uint32_t language = Load32(kConsoleLanguage);
    if (language == kNone)
    {
        const uint32_t consoleLanguage = Call(ctx, base, XGetLanguage);
        language = Call(ctx, base, language_from_console, consoleLanguage);
        Store32(kConsoleLanguage, language);
    }
    const uint32_t shortName = Call(ctx, base, language_get_short_name, language, 0u);
    Call(ctx, base, text_print_more_256, path, kHintsFile, shortName);
    Store32(path + 260, 2);
    Store32(path + 268, 1);
    const uint32_t request = screen + 0x2BC0;
    Call(ctx, base, wanted_file_set, request, path);
    // The session of the group, if there is one
    const auto Session = [&] { return Load32(kPartySession); };
    const auto HasSession = [&] { return Load8(kLifeCycle) != 0 && Load32(Session() + 424440) != 0; };
    if (True(Call(ctx, base, party_session_is_host)))
    {
        const uint32_t secondsForOne = Call(ctx, base, screen_get_constant, screen, menu::kTipCycleTime), now = Call(ctx, base, system_milliseconds);
        // It is time for the next hint: any of the first 32, but not the same again
        if (now > secondsForOne * 1000 + Load32(screen + 23296))
        {
            uint32_t hint = 0;
            do
            {
                hint = NextRandom(LocalRandomSeed()) >> 27;
            } while (hint == Load32(screen + 23300));
            Store32(hintAt, hint);
            // Its number goes to all consoles of the group through the shared state of the session
            if (HasSession() && True(Call(ctx, base, session_part_set_number, Session() + 0x67734, hintAt)))
            {
                Store32(screen + 23300, hint);
                Store32(screen + 23296, Call(ctx, base, system_milliseconds));
            }
        }
    }
    Store32(sizeAt, 0);
    Store32(fileAt, 0);
    const uint32_t fileState = Call(ctx, base, wanted_file_get_state, request, fileAt, sizeAt);
    if (fileState != 2 || Load32(fileAt) == 0)
    {
        // There is no file yet
        Store32(screen + 23288, 0);
        Store32(screen + 23292, 0);
    }
    else if (Load32(screen + 23284) != Load32(screen + 12876))
    {
        // It has come: unpack it
        Store32(screen + 23288, Call(ctx, base, network_message_unpack, Load32(fileAt), Load32(sizeAt), 0x6D6D7470u, 1u, 0u, screen + 0x5AFC));
    }
    // The hints: how many, then 256 bytes for each
    const uint32_t hints = Load32(screen + 23288);
    if (fileState != 2 || hints == 0 || int32_t(Load32(hints)) <= 0)
        return hints;
    // Which one the leader has chosen
    const uint32_t hintCount = Load32(hints);
    const uint32_t sharedHint = HasSession() && (Load32(Session() + 423772) & 1) != 0 ? Load32(Session() + 423776) : 0;
    Store16(text, 0);
    Call(ctx, base, utf8_string_to_wide, hints + 4 + Remainder(sharedHint, hintCount) * 256, text, 1024u);
    return Call(ctx, base, screen_set_text_of_part, screen, menu::kTips, text);
})

// Moves the signs of the search page: a sign lights up for each session that was looked at, or each player who was found.
//   In:  r3 screen: the page {.., +6792 what goes on (1 it searches, 2 players are gathered), .., +6920 how many consoles have answered, counted
//        up to 254 and then again from 0, .., +6932 how many games it has tried, counted up to 62 and then again from 0, .., +23316 what went on
//        before, +23320 the second number before, +23324 how often the first sign still lights up, +23328 the first number before, +23332 how
//        often the second sign still lights up}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824DAE10, search_page_animate, {
    constexpr uint32_t kSearching = 1, kGathering = 2, kLightUp = 30;
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const auto State = [screen] { return Load32(screen + 6792); };
    const auto Tried = [screen] { return Load32(screen + 6932); };
    const auto Answered = [screen] { return Load32(screen + 6920); };
    const uint32_t triedBeforeAt = screen + 23320, pingsLeftAt = screen + 23324, answeredBeforeAt = screen + 23328, pongsLeftAt = screen + 23332;
    if (State() == 0)
        return screen;
    // Something else goes on than before: begin to count anew from here
    if (State() != Load32(screen + 23316))
    {
        Store32(pingsLeftAt, 0);
        Store32(pongsLeftAt, 0);
        Store32(screen + 23316, State());
        Store32(triedBeforeAt, Tried());
        Store32(answeredBeforeAt, Answered());
    }
    // Two signs, called "ping" and "pong": the first one is for games that are tried, the second one for answers
    const auto Sign = [&](uint32_t name) { return Call(ctx, base, widget_find_child, screen, widgets::kGroup, name); };
    const auto Show = [&](uint32_t name, uint32_t wantedState) {
        const uint32_t isWanted = State() == wantedState ? 1 : 0;
        if (const uint32_t sign = Sign(name); sign != 0)
            Call(ctx, base, widget_set_visible, sign, isWanted);
    };
    // When a sign is at rest, all its parts with its name light up, and there is one time less to go
    const auto LightUp = [&](uint32_t name, uint32_t timesLeftAt) {
        const uint32_t sign = Sign(name);
        if (sign == 0)
            return;
        const uint32_t picture = Call(ctx, base, widget_find_child, sign, widgets::kPicture, name);
        // (The original looks only for the first sign whether it has a picture)
        if (picture == 0 && name == menu::kPing)
            return;
        // +104 has a bit for each animation that plays
        if ((Load64(picture + 104) & (1u << kLightUp)) != 0)
            return;
        for (uint32_t part = Call(ctx, base, triple_value_get, sign + 28); part != 0; part = Call(ctx, base, triple_value_get, part + 40))
            if (Load32(part + 64) == name)
                Call(ctx, base, widget_start_animation, part, kLightUp, kNone, 1u);
        Store32(timesLeftAt, Load32(timesLeftAt) - 1);
    };
    Show(menu::kPing, kSearching);
    Show(menu::kPong, kGathering);
    if (State() == kSearching)
    {
        // Each game that was tried is one more time. The number begins again at 0 after 62, so a smaller one means that it has gone once around
        const int32_t now = int32_t(Tried()), before = int32_t(Load32(triedBeforeAt));
        if (now != before)
            Store32(pingsLeftAt, Load32(pingsLeftAt) + uint32_t(now) - uint32_t(before) + (now < before ? 63 : 0));
        Store32(triedBeforeAt, uint32_t(now));
        if (int32_t(Load32(pingsLeftAt)) > 0)
            LightUp(menu::kPing, pingsLeftAt);
    }
    else if (State() == kGathering)
    {
        // This number begins again after 254. Then it is at most five times at once
        const int32_t now = int32_t(Answered()), before = int32_t(Load32(answeredBeforeAt));
        const uint32_t more = uint32_t(now) - uint32_t(before);
        if (now != before)
            Store32(pongsLeftAt, Load32(pongsLeftAt) + (now > before ? more : uint32_t(std::min(int32_t(more + 255), 5))));
        Store32(answeredBeforeAt, uint32_t(now));
        if (int32_t(Load32(pongsLeftAt)) > 0)
            LightUp(menu::kPong, pongsLeftAt);
    }
    return ctx.r3.u32;
})

// Writes one of the texts about the search for matches: players, teams, sessions, times.
//   In:  r3 kind: which text: 0 to 2 the skill of the others (the least, both ends, or one number if both are the same), 3 to 5 the size of their
//        group (in the same way), 6 the name of the list of games, 7 how many players use that list, 8 how many are here, 9 games found, 10 games
//        that would fit, 11 how many more are needed, 12 how many more could come, 13 the seconds until it gives up, 14 what matters most in the
//        search, 15 the name of the leader
//        r4 screen: the page {.., +6792 what goes on (1 it searches, 2 players are gathered, 3 the match gets ready), +6796 the name of the list,
//        .., +6864 the players here, .., +6872 what matters most, +6876 the numbers of the search {.., +8 and +12 the skill, +16 and +20 the
//        size}, +6904 how many are needed, +6908 how many can come, +6912 the seconds, .., +6924 games found, +6928 those that would fit, ..,
//        +23304 the list, .., +23312 its players}
//        r5 textAt: where to put the text
//        r6 capacity: how many letters fit there
//   Out: r3 = 1 if there is a text
// (name unconfirmed)
H3_REPLACE_INT(824DB578, search_page_get_text, {
    const uint32_t kind = ctx.r3.u32, screen = ctx.r4.u32, textAt = ctx.r5.u32, capacity = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2096);
    uint32_t isWritten = 0;
    // The numbers of the search.
    if (screen != 0)
    {
        Store16(frame.Address(0), 0);
        uint32_t limits = 0;
        const uint32_t state = screen + 6792;
        if (state != 0)
        {
            const uint32_t stateNumber = Load32(screen + 6792);
            // The numbers of the search exist only while it goes on
            if (stateNumber == 1 || stateNumber == 2 || stateNumber == 3)
                limits = screen + 6876;
        }
        // How much larger one of two numbers is than what was found
        const auto HowManyMore = [&](uint32_t offset) {
            return uint32_t(std::max(int32_t(Load32(screen + offset) - Load32(screen + 6864)), 0));
        };
        switch (kind)
        {
        case 0:
            if (limits != 0)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(limits + 8));
            break;
        case 1:
            if (limits != 0)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kOfFormat, Load32(limits + 8), Load32(limits + 12));
            break;
        case 2:
            // The limits of what is searched.
            if (limits != 0)
            {
                const uint32_t mostSkill = Load32(limits + 12);
                const uint32_t leastSkill = Load32(limits + 8);
                if (leastSkill == mostSkill)
                {
                    const uint32_t oneNumber = frame.Address(0);
                    Call(ctx, base, wide_text_print_1024, oneNumber, kNumberFormat, leastSkill);
                }
                else
                {
                    const uint32_t bothEnds = frame.Address(0);
                    Call(ctx, base, wide_text_print_1024, bothEnds, kOfFormat, leastSkill, mostSkill);
                }
            }
            break;
        case 3:
            if (limits != 0)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(limits + 16));
            break;
        case 4:
            if (limits != 0)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kOfFormat, Load32(limits + 16), Load32(limits + 20));
            break;
        case 5:
            // The size of the group: both ends, or one number if they are the same
            if (limits != 0)
            {
                const uint32_t largest = Load32(limits + 20);
                const uint32_t smallest = Load32(limits + 16);
                if (smallest == largest)
                {
                    const uint32_t oneSize = frame.Address(0);
                    Call(ctx, base, wide_text_print_1024, oneSize, kNumberFormat, smallest);
                }
                else
                {
                    const uint32_t bothSizes = frame.Address(0);
                    Call(ctx, base, wide_text_print_1024, bothSizes, kOfFormat, smallest, largest);
                }
            }
            break;
        case 6:
            if (state != 0)
                Call(ctx, base, wchar_string_copy_1024, frame.Address(0), screen + 6796);
            break;
        case 7:
            // The list of games and the time.
            if (state != 0)
            {
                const uint32_t countedList = Load16(screen + 23304);
                int32_t players = 0;
                // The number counts only for the list that is chosen now
                if (countedList != 0xFFFF && countedList == uint32_t(uint16_t(Call(ctx, base, session_get_game_list_number))))
                    players = int32_t(Load32(screen + 23312));
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, uint32_t(std::max(players, 0)));
            }
            break;
        case 8:
            if (state != 0)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(screen + 6864));
            break;
        case 9:
            // How many games were found, and how many of them would fit: only while it searches
            if (Load32(screen + 6792) == 1)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(screen + 6924));
            break;
        case 10:
            if (Load32(screen + 6792) == 1)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, Load32(screen + 6928));
            break;
        case 11:
            // How many players are still missing: only while they are gathered
            if (Load32(screen + 6792) == 2)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, HowManyMore(6904));
            break;
        case 12:
            if (Load32(screen + 6792) == 2)
                Call(ctx, base, wide_text_print_1024, frame.Address(0), kNumberFormat, HowManyMore(6908));
            break;
        case 13:
            if (Load32(screen + 6792) == 2)
                Call(ctx, base, time_print, Load32(screen + 6912), 2u, 0u, frame.Address(0));
            break;
        case 14:
        {
            // 1 a similar skill, 2 a good connection, 3 the same language. 0 is nothing special, and has no text
            const uint32_t whatMattersMost = Load32(screen + 6872);
            switch (whatMattersMost)
            {
            case 1:
                CallMethod(ctx, base, screen, 124, menu::kSearchPreferenceSkill, frame.Address(0), capacity, 0u, 0u, 0u, limits);
                break;
            case 2:
                CallMethod(ctx, base, screen, 124, menu::kSearchPreferenceConnection, frame.Address(0), capacity, 0u, 0u, 0u, limits);
                break;
            case 3:
                CallMethod(ctx, base, screen, 124, menu::kSearchPreferenceLanguage, frame.Address(0), capacity, 0u, 0u, 0u, limits);
                break;
            }
            break;
        }
        default:
        {
            // The name of a player.
            const uint32_t isInSession = Call(ctx, base, session_is_active);
            if (True(isInSession))
            {
                // Only in a lobby: the first player at this console, whose name stands at +200
                const uint32_t firstPlayerHere = Call(ctx, base, session_find_first_player_here);
                if (firstPlayerHere != kNone)
                {
                    const uint32_t player = Call(ctx, base, squad_player_get, firstPlayerHere);
                    if (player != 0)
                    {
                        Call(ctx, base, ustrncpy, textAt, player + 200, capacity);
                        isWritten = 1;
                    }
                }
            }
            break;
        }
        }
        const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(0));
        // No numbers, no text
        if (int32_t(length) > 0)
        {
            const uint32_t lettersMost = capacity > 1024 ? 1024 : capacity;
            Call(ctx, base, ustrncpy, textAt, frame.Address(0), lettersMost);
            return 1;
        }
    }
    return isWritten;
})

// Writes what an object of the level editor is set to: which side it belongs to, when it comes back, how much ammunition it has.
//   In:  r3 list: the list {.., +8 its data, +12 its page}
//        r4 line: which line
//        r5 name: which text
//        r6 textAt: where to put the text
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824DCCE8, object_rule_page_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, textAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    Store16(textAt, 0);
    if (line == kNone || name != names::kValue)
        return 0;
    // Which setting the line stands for (function 13 of the data)
    const uint32_t settingAt = frame.Address(0), placement = frame.Address(16);
    Store32(settingAt, kNone);
    if (!True(CallMethod(ctx, base, Load32(list + 8), 52, line, names::kName, settingAt)))
        return 0;
    // The page has a list for each setting with its choices {.., +6796 the object, .., +404 the lists of choices by their
    // settings, .., +532 how many}. It is searched for the one with this setting
    const uint32_t choices = FindList(Load32(list + 12), Load32(settingAt));
    if (choices == 0)
        return 0;
    // What the map says about the object, 84 bytes {.., +62 its bits, +63 its team, +64 spare magazines, channel or order, +65
    // how fast it comes back, .., +67 its shape, +68 radius or width, +72 length, +76 above, +80 below}
    Call(ctx, base, map_placement_construct, placement);
    Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, Load32(Load32(list + 12) + 6796), placement);
    const uint32_t setting = Load32(settingAt), bits = Load8(placement + 62);
    // Function 12 of the choices writes the text of one of them (668 is the name of the text)
    const auto WriteChoice = [&](uint32_t choice) {
        CallMethod(ctx, base, choices, 48, choice, 668u, textAt);
        return 1;
    };
    // Which of the choices has the number that the object has? If none has, the text stays empty
    const auto WriteChoiceOf = [&](uint32_t number) {
        const uint32_t choice = Call(ctx, base, choice_find_value, setting, number);
        if (choice != kNone)
            return WriteChoice(choice);
        Store16(textAt, 0);
        return 1;
    };
    // The sizes of its area are numbers with a point, and have no list of choices
    const auto WriteSize = [&](uint32_t offset) {
        Call(ctx, base, wide_text_print_1024, textAt, kDecimalFormat, h3::native::Whole{std::bit_cast<uint64_t>(Real(placement + offset))});
        return 1;
    };
    switch (setting)
    {
    case menu::kRespawnRate:
        return WriteChoiceOf(Load8(placement + 65));
    case menu::kSpareClips:
    case menu::kTeleporterChannel:
    case menu::kSpawnOrder:
        return WriteChoiceOf(Load8(placement + 64));
    // Bit 1 means that it is NOT there at the beginning
    case menu::kOnMapAtStart:
        return WriteChoice((bits & 2) != 0 ? 0 : 1);
    // Bit 2: in games where both teams do the same, bit 3: with attackers and defenders. Both or none: always
    case menu::kSymmetry:
    {
        const bool isInEvenGames = (bits & 4) != 0, isInUnevenGames = (bits & 8) != 0;
        return WriteChoice(isInEvenGames == isInUnevenGames ? 0 : isInEvenGames ? 1 : 2);
    }
    case menu::kTeamAffiliation:
        return WriteChoice(Load8(placement + 63));
    case menu::kShapeType:
        return WriteChoice(Call(ctx, base, choice_find_value, setting, Signed8(Load8(placement + 67))));
    case menu::kShapeRadius:
    case menu::kShapeWidth:
        return WriteSize(68);
    case menu::kShapeDepth:
        return WriteSize(72);
    case menu::kShapeTop:
        return WriteSize(76);
    case menu::kShapeBottom:
        return WriteSize(80);
    // (Another place writes how many of the object there are)
    default:
        return 1;
    }
})

// Writes the present date.
//   In:  r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is a text
// (name unconfirmed)
H3_REPLACE_INT(824DFA10, date_get_text_now, {
    const uint32_t textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2096);
    Store16(frame.Address(16), 0);
    // Seconds as a number with 64 bits
    Call(ctx, base, time_get_seconds, frame.Address(0));
    Call(ctx, base, time_get_date_text, h3::native::Whole{Load64(frame.Address(0))}, frame.Address(16));
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(16));
    // (It stays without text if the console doesn't know the time)
    if (int32_t(length) > 0)
    {
        Call(ctx, base, ustrncpy, textAt, frame.Address(16), capacity);
        return 1;
    }
    return 0;
})

// Goes on with saving a picture, a step at each call: takes it, makes it small, asks for a name and a description, and stores it in the
// background.
//   In:  r3 page: the page {.., +200 its number, .., +6792 the step, +6796 the user, +6800 the console's page for writing {.., +6 (2 bytes) its
//        state: 1 to 3 it is still open, 4 a text was written, +8 the user, +12 bits, +16 the text, .., +1680 letters at most}, .., +7060 the
//        name, +7092 the description, .., +7348 where the file is, .., +7620 the work, +7624 1 = finished, +7628 1 = it worked, +7632 the
//        file, +7636 since when the waiting window is there}
//        r4 time: the time of the menus
//   Out: r3 = whether the page stays
// (name unconfirmed)
H3_REPLACE_INT(824DFCC8, picture_store_page_update, {
    enum Step : uint32_t { kTakePicture, kWaitForChip, kNothing, kAskForName, kWaitForName, kAskForDescription, kWaitForDescription, kStore,
                           kWaitForStore };
    constexpr uint32_t kNameLetters = 16, kDescriptionLetters = 128, kStoredListBytes = 672;
    constexpr uint32_t kBytesAroundPicture = 345;  // 328 before it and 17 behind it
    constexpr uint32_t kShortestWait = 1500;       // thousandths of a second
    const uint32_t page = ctx.r3.u32, time = ctx.r4.u32, name = page + 7060, description = page + 7092;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 9040);
    const auto SetStep = [page](uint32_t step) { Store32(page + 6792, step); };
    const auto User = [page] { return Load32(page + 6796); };
    const auto Keyboard = [page] { return Load32(page + 6800); };
    const auto IsWriting = [&] { return Short(Keyboard() + 6) >= 1 && Short(Keyboard() + 6) <= 3; };
    // The user has closed the console's page for writing
    const auto HasWritten = [&] { return Load32(Keyboard() + 8) < 4 && !IsWriting(); };
    const auto EndWriting = [&](uint32_t nextStep) {
        const uint32_t keyboard = Keyboard();
        SetStep(nextStep);
        CallMethod(ctx, base, keyboard, 28);
        Store32(Keyboard() + 8, kNone);
    };
    // Opens the console's page for writing with a title and an explanation, if no other one is open
    const auto BeginWriting = [&](uint32_t titleName, uint32_t explanationName, uint32_t title, uint32_t explanation,
                                  h3::native::GuestFunction makeFirstText, uint32_t text, uint32_t mostLetters) {
        if (IsWriting() || Load8(kGuideIsOpen) != 0)
            return false;
        Store16(title, 0);
        Store16(explanation, 0);
        if (!True(CallMethod(ctx, base, page, 124, titleName, title)) || !True(CallMethod(ctx, base, page, 124, explanationName, explanation)))
            return false;
        Call(ctx, base, makeFirstText, page);
        Store32(Keyboard() + 8, User());
        Call(ctx, base, keyboard_task_set_text, Keyboard(), text);
        Call(ctx, base, keyboard_task_set_title, Keyboard(), title);
        Call(ctx, base, keyboard_task_set_description, Keyboard(), explanation);
        Store32(Keyboard() + 1680, mostLetters);
        Store32(Keyboard() + 12, 0x4000);
        return True(Call(ctx, base, shared_places_add, Keyboard()));
    };
    const auto SayThatItFailed = [&] {
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveScreenshotFailed, 0u, 0u, User(), 0u, 1u);
        SetStep(kNothing);
    };

    switch (Load32(page + 6792))
    {
    case kTakePicture:
    {
        // A television with a wide picture (+12) gets a wide one, an old one a picture of 4 to 3. The film stands still meanwhile
        const bool isWide = Load32(Call(ctx, base, video_mode_get) + 12) != 0;
        if (!True(Call(ctx, base, screen_picture_prepare, kStoredPicture, isWide ? 1920u : 1536u, isWide ? 1080u : 1152u)))
            break;
        if (True(Call(ctx, base, game_is_playback_not_3)))
        {
            ctx.f1.f64 = Real(kZero);
            Call(ctx, base, film_request_speed);
        }
        SetStep(kWaitForChip);
        break;
    }
    case kWaitForChip:
    {
        // The graphics chip is done with it: make the small picture
        const uint32_t fence = Load32(kPictureFence);
        Barrier();
        if (fence != 0 && Call(ctx, base, device_is_busy_with, fence) != 1)
        {
            Call(ctx, base, picture_store_page_make_small_picture);
            SetStep(kNothing);
        }
        break;
    }
    case kNothing:
        if (const uint32_t waitWindow = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kInProgress); waitWindow != 0)
            CallMethod(ctx, base, waitWindow, 192, 0u, 1u);
        break;
    case kAskForName:
        if (BeginWriting(menu::kScreenshotTitleKeyboardName, menu::kScreenshotTitleKeyboardDescription, frame.Address(800), frame.Address(4896),
                picture_store_page_make_name, name, kNameLetters))
            SetStep(kWaitForName);
        break;
    case kWaitForName:
        if (HasWritten())
        {
            // Without a name it is over. Take out what must not stand in the name of a file, then give the stored file this name
            const uint32_t newName = frame.Address(288);
            bool isRenamed = false;
            if (Load16(Keyboard() + 6) == 4)
            {
                Call(ctx, base, wide_string_copy_256, newName, Keyboard() + 16);
                Call(ctx, base, file_name_clean, newName);
                const uint32_t files = kStoredFiles + Call(ctx, base, widget_get_first_controller, page) * kStoredListBytes;
                isRenamed = True(Call(ctx, base, allocation_is_live, files))
                    && True(Call(ctx, base, stored_file_rename, files, Load32(Keyboard() + 8), newName, 14u));
                if (isRenamed)
                    Call(ctx, base, ustrncpy, name, newName, kNameLetters);
            }
            EndWriting(isRenamed ? kAskForDescription : kNothing);
        }
        break;
    case kAskForDescription:
        if (BeginWriting(menu::kScreenshotDescriptionKeyboardName, menu::kScreenshotDescriptionKeyboardDescription, frame.Address(2848),
                frame.Address(6944), picture_store_page_make_description, description, kDescriptionLetters))
            SetStep(kWaitForDescription);
        break;
    case kWaitForDescription:
        if (HasWritten())
        {
            // Without a description it asks for the name once more
            const bool isThere = Load16(Keyboard() + 6) == 4;
            if (isThere)
                CopyText(description, Keyboard() + 16, kDescriptionLetters);
            EndWriting(isThere ? kStore : kAskForName);
        }
        break;
    case kStore:
    {
        if (Load32(Load32(kNetworkHelper) + 3020) != 0)
            break;
        // Open the window that waits
        if (const uint32_t request = Call(ctx, base, menu_memory_allocate, 72u); request != 0)
        {
            const uint32_t window = Call(ctx, base, screen_get_window, page);
            Call(ctx, base, wait_window_request_construct, request, User(), window, menu::kScreenshotSaveProgressTitle,
                menu::kScreenshotSaveProgressMessage);
            Store32(request + 48, Load32(page + 200));
            Call(ctx, base, menu_message_post, request);
        }
        // What the work has to know: {0, +4 the user, +8 the name, +12 the file in memory, +16 its size, +20 where it is, +24 gets the file,
        // +28 gets whether it worked}
        const uint32_t task = frame.Address(0);
        Call(ctx, base, memory_fill, task, 0u, 288u);
        const uint32_t user = User();
        Store32(task, 0);
        Store32(task + 4, user);
        Store32(task + 8, name);
        uint32_t file = 0;
        if (Load8(kPackedPictureIsThere) != 0)
        {
            file = Load32(kSmallPicture);
            const uint32_t bytes = Load32(kPackedPictureSize);
            Call(ctx, base, screenshot_file_header_make, file, bytes, user, 13u, name, description,
                h3::native::Whole{uint64_t(int64_t(int32_t(bytes)))});  // the same number once more, with 64 bits
        }
        Store32(task + 12, file);
        Store32(task + 16, Load8(kPackedPictureIsThere) != 0 ? Load32(kPackedPictureSize) + kBytesAroundPicture : 0);
        Store32(task + 20, page + 7348);
        Store32(task + 24, page + 7632);
        Store32(task + 28, page + 7628);
        // Another thread does it, so the menu goes on meanwhile
        const uint32_t work = Call(ctx, base, file_work_add, 5u, task, 8u, kStorePictureWork, page + 7624, 1u);
        Store32(page + 7620, work);
        if (work != kNone)
            SetStep(kWaitForStore);
        else
            SayThatItFailed();
        break;
    }
    case kWaitForStore:
    {
        const uint32_t now = Load32(kMenuTime);
        Barrier();
        // The waiting window stays for at least one and a half seconds
        if (now - Load32(page + 7636) <= kShortestWait)
            break;
        const uint32_t isFinished = Load32(page + 7624);
        Barrier();
        if (isFinished == 0)
            break;
        Store32(page + 7620, kNone);
        const uint32_t hasWorked = Load32(page + 7628);
        Barrier();
        if (hasWorked == 0)
            SayThatItFailed();
        else
        {
            // It is stored: note the description, and offer to send it to the players' file share
            const uint32_t files = kStoredFiles + User() * kStoredListBytes;
            if (True(Call(ctx, base, allocation_is_live, files)))
                Call(ctx, base, content_file_set_description, files, Load32(page + 7632), Load32(kSmallPicture) + 64);
            Call(ctx, base, file_upload_begin, Load32(kNetworkHelper), User(), Load32(page + 7632), page + 7348);
        }
        CallMethod(ctx, base, page, 192, 0u, 1u);
        break;
    }
    }
    return Call(ctx, base, screen_update_and_check_user, page, time);
})
