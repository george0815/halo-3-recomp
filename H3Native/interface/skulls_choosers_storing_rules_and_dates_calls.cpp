// Functions for the menus: the page with the skulls, the lobbies' texts, the page for choosing maps and rules, a player's list of
// actions, the pages for the rules and how these are stored, dates as text, and the player's figure in the menu.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace menu_events = h3::native::interface::menu_events;  // what a page is told: directions and buttons
namespace menu_pages = h3::native::menu_pages;  // small helpers that several pages share
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer
namespace saves = h3::native::saves;  // the game's own names of texts about stored files

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208B050, user_account_can_go_online);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(8208BFE0, game_is_begun);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(8218B4D0, real_argb_color_to_pixel32);
H3_GAME_FUNCTION(8219E8C8, vector3d_normalize_in_place);
H3_GAME_FUNCTION(8219F2F0, session_start_data_clear_second);
H3_GAME_FUNCTION(8219F8A0, shared_state_set_next_game);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821C27C0, game_variant_make_check_sum);
H3_GAME_FUNCTION(821C2950, game_rules_copy_as_kind);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821C2AC0, game_rules_are_same);
H3_GAME_FUNCTION(821C3138, setting_get_value_kind);
H3_GAME_FUNCTION(821C3B28, rules_get_setting_value);
H3_GAME_FUNCTION(821C6298, rules_set_setting_value);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7CA8, stored_file_open_for_writing);
H3_GAME_FUNCTION(821E7E70, stored_file_delete_begin);
H3_GAME_FUNCTION(821E8578, rules_kind_to_stored_kind);
H3_GAME_FUNCTION(821E8618, rules_kind_to_picture);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821E9AE0, stored_head_make_long);
H3_GAME_FUNCTION(821EADA8, save_texts_set);
H3_GAME_FUNCTION(821EAE38, save_texts_clear);
H3_GAME_FUNCTION(821EB020, stored_file_make_name_free);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(822283F0, stored_file_search_begin);
H3_GAME_FUNCTION(82243820, rules_are_valid);
H3_GAME_FUNCTION(822438B0, rules_are_valid_after_packing);
H3_GAME_FUNCTION(82243AD8, built_in_rules_count);
H3_GAME_FUNCTION(82243FB8, built_in_rules_get_texts);
H3_GAME_FUNCTION(82265878, game_names_copy);
H3_GAME_FUNCTION(82265A38, record_set_description);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(82284128, stored_file_rename);
H3_GAME_FUNCTION(822841F8, content_catalogue_find_by_name);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284A10, content_file_is_broken);
H3_GAME_FUNCTION(82284AA0, content_file_is_new);
H3_GAME_FUNCTION(82284B30, content_file_get_description);
H3_GAME_FUNCTION(82284D70, content_file_get_place);
H3_GAME_FUNCTION(82284E08, stored_file_get_path_by_number);
H3_GAME_FUNCTION(822BC0E8, multiplayer_globals_get_game_engine_settings);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231C6F8, object_set_change_color);
H3_GAME_FUNCTION(8239D920, object_get_change_colors);
H3_GAME_FUNCTION(8239DCE8, text_request_set);
H3_GAME_FUNCTION(8239EBC8, keyboard_task_begin);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823B0B28, session_get_player_limit);
H3_GAME_FUNCTION(823B1B00, lobby_set_gold_skulls);
H3_GAME_FUNCTION(823B1BD8, lobby_set_silver_skulls);
H3_GAME_FUNCTION(823B1CB0, lobby_set_scoring);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(823B5238, active_session_get_film);
H3_GAME_FUNCTION(823C00D0, user_is_friend);
H3_GAME_FUNCTION(823C04B0, network_user_has_mark);
H3_GAME_FUNCTION(8244D4B0, texture_camera_set_view);
H3_GAME_FUNCTION(8246B698, lobby_host_may_change);
H3_GAME_FUNCTION(8246B830, lobby_find_player_who_stays);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246BA10, session_find_first_player_here);
H3_GAME_FUNCTION(8246C170, squad_player_is_at_host);
H3_GAME_FUNCTION(8246C470, network_session_has_player);
H3_GAME_FUNCTION(8246C928, squad_player_get);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246D358, lobby_save_rules);
H3_GAME_FUNCTION(8246D740, lobby_get_difficulty);
H3_GAME_FUNCTION(8246D7F8, lobby_get_gold_skulls);
H3_GAME_FUNCTION(8246D8B0, lobby_get_silver_skulls);
H3_GAME_FUNCTION(8246D968, lobby_get_scoring);
H3_GAME_FUNCTION(8246DB58, lobby_find_player);
H3_GAME_FUNCTION(8246DBB8, group_session_is_kind_2);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(82479DE0, session_has_teams);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82483608, menu_get_text);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82483A10, menu_find_player_figure);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82484760, time_print);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(824896B0, menu_forget_places);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B420, widget_describe_drawing);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82499030, pause_menu_open_files_of_player);
H3_GAME_FUNCTION(824A0BA0, server_squad_get_description);
H3_GAME_FUNCTION(824A1BB0, lobby_get_choice_text);
H3_GAME_FUNCTION(824A1F10, lobby_choose_thing);
H3_GAME_FUNCTION(824ADA98, file_name_clean);
H3_GAME_FUNCTION(824C1EC0, users_get_gold_skulls);
H3_GAME_FUNCTION(824C1F50, users_get_silver_skulls);
H3_GAME_FUNCTION(824C2A30, screen_ask_about_save);
H3_GAME_FUNCTION(824C2DC0, skull_page_go_to);
H3_GAME_FUNCTION(824C93D0, chooser_show_group);
H3_GAME_FUNCTION(824CA320, chooser_get_lit_group);
H3_GAME_FUNCTION(824CA378, chooser_is_first_group);
H3_GAME_FUNCTION(824D36C0, rule_page_message_new);
H3_GAME_FUNCTION(824D3F48, rule_page_make_file);
H3_GAME_FUNCTION(824D4A40, rule_page_store_new);
H3_GAME_FUNCTION(824D5A10, rule_page_can_open_line);
H3_GAME_FUNCTION(824D5D90, rule_page_choose_stored_rules);
H3_GAME_FUNCTION(824D60B8, rule_page_begin_storing_again);
H3_GAME_FUNCTION(824D6208, rule_page_begin_new_name);
H3_GAME_FUNCTION(824D6468, rule_page_show_storing);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2D20, list_widget_choose_data_line);
H3_GAME_FUNCTION(824E2F58, list_widget_open_inner_list);
H3_GAME_FUNCTION(824E7F98, player_figure_show_user);
H3_GAME_FUNCTION(824E8238, player_figure_get_camera);
H3_GAME_FUNCTION(824E82B0, player_figure_move);
H3_GAME_FUNCTION(824E8ED8, screen_is_main_page);
H3_GAME_FUNCTION(824EB608, difficulty_get_texts);
H3_GAME_FUNCTION(824ECE70, rules_file_entry_make);
H3_GAME_FUNCTION(824ED960, game_file_copy);
H3_GAME_FUNCTION(824F0F90, lobby_screen_update);
H3_GAME_FUNCTION(824F2BC8, session_get_rules_if_lobby);
H3_GAME_FUNCTION(824F4198, rules_menu_get_definition);
H3_GAME_FUNCTION(824F4260, rules_get_value_entry);
H3_GAME_FUNCTION(824F4400, rules_get_own_setting);
H3_GAME_FUNCTION(824F47A0, rules_menu_find_setting);
H3_GAME_FUNCTION(824F4908, rules_menu_find_group);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258FE98, localtime64_s);
H3_GAME_FUNCTION(8259F080, XGetLanguage);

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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNoText = 0x82000A74;  // an empty text
    constexpr uint32_t kNumberForm = 0x82000C80;  // "%d"
    constexpr uint32_t kFullTurn = 0x82000CA8;  // 360 degrees
    constexpr uint32_t kSmallest = 0x8202490C;  // 0.0001: below this a range counts as empty
    constexpr uint32_t kDegreesToRadians = 0x82024FD4;  // 0.017453292: a degree in radians
    constexpr uint32_t kRadiansToDegrees = 0x8202867C;  // 57.29578: a radian in degrees
    constexpr uint32_t kNearest = 0x820334A8;  // 0.01: the camera never gets nearer
    constexpr uint32_t kRulesTexts = 0x82033614;  // the names of the texts for the 11 kinds of rules
    constexpr uint32_t kHoursMinutesSeconds = 0x82050378;  // "%02d:%02d:%02d"
    constexpr uint32_t kHoursMinutes = 0x82050398;  // "%02d:%02d"
    constexpr uint32_t kSourceFile = 0x82054D20;  // the name of the source file, which goes with the memory
    constexpr uint32_t kAnimationEnd = 0x82058AF8;  // 999: how long the animation of the bar is

    // Fills a list of skulls: {.., +268 for each skull: 0 not found (the menu shows a lock), 1 on, 2 off}.
    //   found, turnedOn: one bit for each skull
    void FillSkulls(uint32_t list, uint32_t skulls, uint32_t found, uint32_t turnedOn)
    {
        for (uint32_t skull = 0; skull < skulls; ++skull)
        {
            const uint32_t bit = ShiftBit(skull);
            Store32(list + 268 + skull * 4, (found & bit) == 0 ? 0 : (turnedOn & bit) != 0 ? 1 : 2);
        }
    }
}

// Fills the list for the menu with the gold skulls: which ones the users here have found, and which are on.
//   In:  r3 the list, see FillSkulls
//   Out: r3 = nothing of use
H3_REPLACE_INT(824C1FE0, gold_skull_list_fill, {
    const uint32_t list = ctx.r3.u32;
    constexpr uint32_t kGoldSkulls = 9;
    GuestFrame frame(ctx, base, 16);
    const uint32_t found = Call(ctx, base, users_get_gold_skulls), turnedOn = Call(ctx, base, lobby_get_gold_skulls);
    FillSkulls(list, kGoldSkulls, found, turnedOn);
    return turnedOn;
})

// Fills the list for the menu with the silver skulls: which ones the users here have found, and which are on.
//   In:  r3 the list, see FillSkulls
//   Out: r3 = nothing of use
H3_REPLACE_INT(824C2278, silver_skull_list_fill, {
    const uint32_t list = ctx.r3.u32;
    constexpr uint32_t kSilverSkulls = 5;
    GuestFrame frame(ctx, base, 16);
    const uint32_t found = Call(ctx, base, users_get_silver_skulls), turnedOn = Call(ctx, base, lobby_get_silver_skulls);
    FillSkulls(list, kSilverSkulls, found, turnedOn);
    return turnedOn;
})

// Opens the page for the campaign's settings, and lights the way of counting points that the lobby has chosen.
//   In:  r3 screen: the page
//   Out: r3 = nothing of use
H3_REPLACE_INT(824C24A0, skull_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    Call(ctx, base, skull_page_go_to, screen, 1u, 0u);
    // The list for the way of counting, and its lines
    const uint32_t scoringList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoringOption);
    uint32_t choices = 0;
    if (scoringList != 0)
        choices = Call(ctx, base, list_widget_get_data, scoringList);
    // Which way has the lobby? Light that line, if there is such a one
    const uint32_t scoring = Call(ctx, base, lobby_get_scoring);
    uint32_t leftover = scoring;
    if (scoringList != 0 && choices != 0 && int32_t(scoring) >= 0)
    {
        const uint32_t lineCount = CallMethod(ctx, base, choices, 20);
        leftover = lineCount;
        if (int32_t(scoring) < int32_t(lineCount))
            return Call(ctx, base, list_widget_choose_data_line, scoringList, scoring, 0u);
    }
    return leftover;
})

// Keeps the page for the campaign's settings up to date. Skulls that are off or not found yet have a sign that is shown; at the choice
// for counting points the line of the lobby is lit.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
//   Out: r3 = nothing of use
H3_REPLACE_INT(824C26C0, skull_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    constexpr uint32_t kGetNumber = 20, kGetCount = 20, kGetValue = 44;  // functions of a line, and of a list's data
    constexpr uint32_t kNotFound = 0, kIsOff = 2;                       // states of a skull
    GuestFrame frame(ctx, base, 80);
    const uint32_t value = frame.Address(0);
    const uint32_t goldList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kPrimarySkulls);
    const uint32_t silverList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSecondarySkulls);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    const uint32_t goldSkulls = goldList != 0 ? Call(ctx, base, list_widget_get_data, goldList) : 0;
    const uint32_t silverSkulls = silverList != 0 ? Call(ctx, base, list_widget_get_data, silverList) : 0;
    // Asks for the state of the skull in each line; one without a state counts as off
    const auto ShowSkulls = [&](uint32_t list, uint32_t skulls, uint32_t stateName) {
        if (list == 0 || skulls == 0)
            return;
        for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0;
            line = Call(ctx, base, widget_get_next_line, line, 1u))
        {
            const bool hasState = True(CallMethod(ctx, base, skulls, kGetValue, CallMethod(ctx, base, line, kGetNumber), stateName, value));
            const bool isOff = !hasState || Load32(value) == kIsOff || Load32(value) == kNotFound;
            Call(ctx, base, widget_set_alternative_look, line, isOff ? 1u : 0u);
        }
    };
    ShowSkulls(goldList, goldSkulls, menu::kPrimarySkullState);
    ShowSkulls(silverList, silverSkulls, menu::kSecondarySkullState);

    // How points are counted: the line that shows it, and the list with the choices, which opens when the user presses it
    const uint32_t shown = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoringOption);
    const uint32_t choices = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSpinner);
    uint32_t lines = 0;
    if (shown != 0)
    {
        // Its lines are found by a key that the list has at +284
        Store32(value, kNone);
        const uint32_t page = Call(ctx, base, widget_find_own_screen, shown);
        lines = page != 0 ? Call(ctx, base, ui_find_child_by_key, page, Load32(shown + 284), value) : 0;
    }
    // While the list is open the line follows its light; afterwards it is what the lobby has
    const uint32_t scoring = Call(ctx, base, lobby_get_scoring);
    if (choices != 0 && Load8(choices + 12) != 0)
        return Call(ctx, base, list_widget_choose_data_line, shown, Call(ctx, base, menu_list_get_data_line, choices), 0u);
    if (shown == 0 || lines == 0 || int32_t(scoring) < 0)
        return scoring;
    const uint32_t count = CallMethod(ctx, base, lines, kGetCount);
    return int32_t(scoring) < int32_t(count) ? Call(ctx, base, list_widget_choose_data_line, shown, scoring, 0u) : count;
})

// A line was chosen on the page for the campaign's settings: how points are counted, or a skull, which goes on or off. If a game is
// stored that would be lost, the user is asked first.
//   In:  r3 screen: the page {.., +216 the part that has the light, +220 1 if none has, .., +364 its sounds}
//        r4 event: the event {.., +16 which controller}
//        r5 list: in which list: "campaign_settings", "spinner", "primary_skulls" or "secondary_skulls"
//        r6 the line
//   Out: r3 = 1 if it is dealt with
// (name unconfirmed)
H3_REPLACE_INT(824C2AF8, skull_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, list = ctx.r5.u32, line = ctx.r6.u32;
    constexpr uint32_t kGetCount = 20, kGetNumber = 20, kClose = 108;  // functions of a list's data, of a line, and of a list
    GuestFrame frame(ctx, base, 48);
    // Is there a stored game that would be lost? Then the user is asked, and the answer does the rest
    const auto IsAsked = [&] {
        return True(Call(ctx, base, screen_ask_about_save, screen, Load32(event + menu_events::kController)));
    };
    // A skull. Only one that a user here has found can be turned on or off; otherwise there is a sound for "no"
    const auto PressSkull = [&](uint32_t number, uint32_t skulls, uint32_t found, const auto& getSkulls, const auto& setSkulls) {
        if (number >= skulls)
            return 0u;
        const uint32_t bit = ShiftBit(number);
        if ((bit & found) == 0)
        {
            Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
            return 0u;
        }
        if (!True(Call(ctx, base, screen_ask_about_save, screen, Load32(event + menu_events::kController))))
            Call(ctx, base, setSkulls, Call(ctx, base, getSkulls) ^ bit);
        return 1u;
    };
    switch (list)
    {
    case menu::kCampaignSettings:
    {
        // The line about points: open its choices, with the light on the one that counts now
        if (IsAsked())
            return 1;
        if (const uint32_t choices = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSpinner); choices != 0)
        {
            const uint32_t data = Call(ctx, base, list_widget_get_data, choices);
            const int32_t scoring = int32_t(Call(ctx, base, lobby_get_scoring));
            if (scoring >= 0 && scoring < int32_t(CallMethod(ctx, base, data, kGetCount)))
                Call(ctx, base, list_widget_choose_data_line, choices, uint32_t(scoring), 0u);
        }
        return 1;
    }
    case menu::kSpinner:
    {
        // One of these choices: tell the lobby, show it, and close the choices
        if (IsAsked())
            return 1;
        // What has the light?
        const uint32_t lit = Load8(screen + 220) == 0 ? Load32(screen + 216) : 0;
        const uint32_t openList = lit != 0 && Load32(lit + 8) == widgets::kLine ? lit : 0;
        const int32_t choice = int16_t(CallMethod(ctx, base, line, kGetNumber));
        if (choice >= 0 && choice < 3)
            Call(ctx, base, lobby_set_scoring, uint32_t(choice));
        if (const uint32_t shown = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoringOption); shown != 0)
            Call(ctx, base, list_widget_choose_data_line, shown, uint32_t(choice), 0u);
        if (openList != 0)
            CallMethod(ctx, base, openList, kClose);
        return 1;
    }
    case menu::kPrimarySkulls:
    {
        const uint32_t gold = CallMethod(ctx, base, line, kGetNumber, event, list), found = Call(ctx, base, users_get_gold_skulls);
        return PressSkull(gold, 9, found, lobby_get_gold_skulls, lobby_set_gold_skulls);
    }
    case menu::kSecondarySkulls:
    {
        // The first silver one is left out of the list
        const uint32_t silver = CallMethod(ctx, base, line, kGetNumber, event, list), found = Call(ctx, base, users_get_silver_skulls);
        return PressSkull(silver + 1, 5, found, lobby_get_silver_skulls, lobby_set_silver_skulls);
    }
    default:
        return 0;
    }
})

// Fills the name of the difficulty into a text of the campaign's lobby.
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1
H3_REPLACE_INT(824C5588, campaign_lobby_get_difficulty_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6176);
    // Three empty texts: the result, the name, and the description
    Store16(frame.Address(0), 0);
    Store16(frame.Address(2048), 0);
    Store16(frame.Address(4096), 0);
    const uint32_t difficulty = Call(ctx, base, lobby_get_difficulty);
    const uint32_t hasText = Call(ctx, base, difficulty_get_texts, difficulty, frame.Address(2048), frame.Address(4096));
    if (True(hasText))
        Call(ctx, base, wchar_string_copy_1024, frame.Address(0), frame.Address(2048));
    // At most 1024 letters, and never more than the caller has room for
    const uint32_t room = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), room);
    return 1;
})

// Keeps the lobby for own games up to date, and shows the picture of the rules.
//   In:  r3 screen: the lobby
//        r4 time: the time
//   Out: r3 = nothing of use
H3_REPLACE_INT(824C6530, custom_lobby_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, lobby_screen_update, screen, time);
    const uint32_t isInSession = Call(ctx, base, session_is_active);
    if (!True(isInSession))
        return isInSession;
    const uint32_t kind = Call(ctx, base, session_get_menu_state);
    // 2 is the lobby for own games
    if (kind != 2)
        return kind;
    // The picture depends on the kind of the rules
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kGametypeImage);
    const uint32_t rules = Call(ctx, base, session_get_rules_if_lobby);
    if (picture == 0)
        return rules;
    if (rules == 0)
        return 0;
    // +204 says which of its pictures is shown; the first word of the rules is their kind
    Store32(picture + 204, Load32(rules));
    return rules;
})

// Fills the name of the rules into a text of the lobby for films, if a film is chosen.
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 without a film
H3_REPLACE_INT(824C7338, film_lobby_get_rules_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t film = Call(ctx, base, active_session_get_film);
    if (film == 0)
        return 0;
    const uint32_t filmKind = Load32(film);
    // 0: no film is chosen; 6: it can't be used
    if (filmKind == 0 || filmKind == 6)
        return 0;
    Store16(frame.Address(0), 0);
    const uint32_t rules = Call(ctx, base, active_session_get_rules);
    if (rules != 0)
        Call(ctx, base, wchar_string_copy_1024, frame.Address(0), rules + 20);
    // +20 is the name of the rules. At most 1024 letters, and never more than the caller has room for
    const uint32_t room = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), room);
    return 1;
})

// Fills the name of the map into a text of the lobby for films, if a film is chosen.
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 without a film
H3_REPLACE_INT(824C73D8, film_lobby_get_map_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t film = Call(ctx, base, active_session_get_film);
    if (film == 0)
        return 0;
    const uint32_t filmKind = Load32(film);
    // 0: no film is chosen; 6: it can't be used
    if (filmKind != 0 && filmKind != 6)
        return Call(ctx, base, lobby_get_choice_text, text, size, 2u);
    return 0;
})

// Fills the length of the film into a text of the lobby for films.
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 without a film
H3_REPLACE_INT(824C7440, film_lobby_get_length_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t film = Call(ctx, base, active_session_get_film);
    if (film == 0)
        return 0;
    const uint32_t filmKind = Load32(film);
    // 0: no film is chosen; 6: it can't be used
    if (filmKind == 0 || filmKind == 6)
        return 0;
    Store16(frame.Address(0), 0);
    // +532 is the length of the film; it is written as hours, minutes and seconds
    const uint32_t hasText = Call(ctx, base, time_print, Load32(film + 532), 0u, 0u, frame.Address(0));
    if (!True(hasText))
        return 0;
    const uint32_t room = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), room);
    return 1;
})

// A line was chosen on the page for choosing maps, rules or films. A group opens and its first thing gets the light; a thing gets a
// window that asks what to do with it.
//   In:  r3 screen: the page {.., +200 its number, .., +6792 what is chosen here: 1, 2 and 7 have groups that can be used themselves}
//        r4 event: the event {.., +16 which controller}
//        r5 list: in which list: "category" or "subitem"
//        r6 the line
//        r7 data: what the list shows
//   Out: r3 = 1 if it is dealt with
// (name unconfirmed)
H3_REPLACE_INT(824C9ED0, chooser_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, list = ctx.r5.u32, line = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    // Tells the lobby which thing (map, rules, film ..) was chosen
    const auto ChooseThing = [&](uint32_t thing)
    {
        const uint32_t controller = Load32(event + 16);
        const uint32_t page = Load32(screen + 200);
        const uint32_t isFirstGroup = Call(ctx, base, chooser_is_first_group, screen);
        Call(ctx, base, lobby_choose_thing, kLobbyChoices, controller, thing, isFirstGroup, page);
    };
    // The same for the thing that stands behind the line itself; false if there is none
    const auto ChooseThingOfLine = [&]
    {
        const uint32_t dataFunctions = Load32(data);
        const uint32_t lineNumber = CallMethod(ctx, base, line, 20);
        const uint32_t thing = CallIndirect(ctx, base, Load32(dataFunctions + 68), data, lineNumber);
        if (thing != 0)
            ChooseThing(thing);
        return thing != 0;
    };

    if (list == names::kCategory)
    {
        // A group. If it isn't the one that is shown, show it
        const uint32_t litGroup = Call(ctx, base, chooser_get_lit_group, screen);
        const uint32_t group = CallMethod(ctx, base, line, 20);
        uint32_t groupNow = litGroup;
        if (group != litGroup)
        {
            const uint32_t groupList = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kCategory);
            if (groupList != 0)
            {
                Call(ctx, base, chooser_show_group, screen, data, group);
                Call(ctx, base, list_go_to_data_line, screen, groupList, group, 1u, 1u);
                groupNow = group;
            }
        }
        if (groupNow == kNone)
            return 0;
        const uint32_t thingList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSubitem);
        if (thingList == 0)
            return 0;

        // Has the group anything in it? Then the light goes there
        if (Call(ctx, base, list_widget_get_data, thingList) != 0)
        {
            const uint32_t things = Call(ctx, base, list_widget_get_data, thingList);
            const uint32_t thingCount = CallMethod(ctx, base, things, 20);
            if (int32_t(thingCount) > 0)
            {
                const uint32_t thingNumber = Call(ctx, base, menu_list_get_data_line, thingList);
                Call(ctx, base, list_go_to_data_line, screen, thingList, thingNumber, 1u, 0u);
                return 1;
            }
        }

        // It is empty. Does it stand for the files on the internet? Then the page with the user's own files opens
        const uint32_t getValue = Load32(Load32(data) + 44);
        Store32(frame.Address(0), kNone);
        const uint32_t hasStatus = CallIndirect(ctx, base, getValue, data, groupNow, menu::kSpecialStatus, frame.Address(0));
        if (True(hasStatus) && Load32(frame.Address(0)) == 1)
        {
            // Which user pressed the button, and with which account?
            const uint32_t userPlace = Load32(event + 16) * 2512;
            const uint32_t nameAt = frame.Address(16);
            Call(ctx, base, controller_get_account_number, userPlace + kConsoleUsers, nameAt);
            const uint32_t accountNumber = SignedShort(kUserPlayer + userPlace);
            uint64_t account = 0;
            if (int32_t(accountNumber) >= 0 && int32_t(accountNumber) < 4)
                account = Load64(kOwnUserAccounts + accountNumber * 392);
            Store64(frame.Address(8), account);
            const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
            Call(ctx, base, pause_menu_open_files_of_player, controller, frame.Address(16), frame.Address(8), 0u, kNone);
            return 1;
        }

        // Otherwise the group itself may be a thing that can be chosen: 1 a map, 2 rules, 7 a film
        const uint32_t whatIsChosen = Load32(screen + 6792);
        bool isUsed = false;
        switch (whatIsChosen)
        {
        case 1:
        case 7:
            isUsed = ChooseThingOfLine();
            break;
        case 2:
            // With rules the original does this twice in a test version without the campaign
            if (True(Call(ctx, base, test_version_lacks_campaign)))
                isUsed = ChooseThingOfLine();
            isUsed |= ChooseThingOfLine();
            break;
        }
        return isUsed ? 1 : 0;
    }
    if (list != menu::kSubitem)
        return 0;

    // A thing
    const uint32_t dataFunctions = Load32(data);
    const uint32_t lineNumber = CallMethod(ctx, base, line, 20, event, list, line, data);
    const uint32_t thing = CallIndirect(ctx, base, Load32(dataFunctions + 68), data, lineNumber);
    if (thing == 0)
        return 0;
    const uint32_t isDamaged = CallMethod(ctx, base, thing, 32);
    if (!True(isDamaged))
    {
        ChooseThing(thing);
        return 1;
    }
    // Its file is damaged: a question asks whether to delete it. Without memory for the question nothing happens
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
    if (memory == 0)
        return 1;
    const uint32_t screenName = Load32(screen + 64);
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t whichWindow = Call(ctx, base, screen_get_window, screen);
    const uint32_t question = Call(ctx, base, question_request_construct, memory, controller, whichWindow, screenName,
        questions::kPregameSelectionItemOptionsCorrupt, screenName);
    if (question != 0)
    {
        Store32(question + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, question);
    }
    return 1;
})

// Makes the list of what can be done with the player whose record is open: see the record or the files, throw them out, add a friend,
// tell the service about them, and mute them.
//   In:  r3 list: the list {.., +268 which user asks, +272 the user's own number, +280 the number of the player (8 bytes each), .., +352
//          the player's account (8 bytes), +360 1 if it is known, .., +560 the names of the lines, .., +592 how many}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824CCBE8, player_actions_make, {
    const uint32_t list = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kUserSize = 2512, kAccountSize = 392, kMostLines = 8, kLines = 560, kLineCount = 592;
    constexpr uint32_t kMenus = 3;  // the game that runs behind the menus
    Store32(list + kLineCount, 0);
    const auto AddLine = [&](uint32_t name) {
        const uint32_t lines = Load32(list + kLineCount);
        if (int32_t(lines) >= int32_t(kMostLines))
            return;
        Store32(list + kLines + lines * 4, name);
        Store32(list + kLineCount, lines + 1);
    };
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    const bool isInMenus = isRunning && Load32(game + 16) == kMenus;

    // Who asks, and about whom?
    const uint32_t user = Load32(list + 268), userAt = kConsoleUsers + user * kUserSize;
    if (!True(Call(ctx, base, user_is_present, userAt)))
        return ctx.r3.u32;
    const uint32_t ownNumber = list + 272, playerNumber = list + 280;
    const uint32_t ownPlace = Call(ctx, base, lobby_find_player, ownNumber), playerPlace = Call(ctx, base, lobby_find_player, playerNumber);
    const uint32_t stayingPlace = Call(ctx, base, lobby_find_player_who_stays, playerNumber);
    const bool isOther = CompareBytes(ownNumber, playerNumber, 8) != 0;  // not the user themselves

    // Accounts that begin with 9 and one of two bits are those of guests
    const auto IsGuestAccount = [](uint64_t account) { return (account >> 48 & 0xF) == 9 && (account >> 48 & 0xC0) != 0; };
    const uint32_t ownAccountNumber = SignedShort(kUserPlayer + user * kUserSize);
    const uint64_t playerAccount = Load64(list + 352);
    const uint64_t ownAccount = ownAccountNumber < 4 ? Load64(kOwnUserAccounts + ownAccountNumber * kAccountSize) : 0;

    // What the rest depends on
    const bool isOnline = True(Call(ctx, base, console_is_online));
    const bool isKnown = True(Call(ctx, base, user_account_can_go_online, userAt)), isGuest = isKnown && IsGuestAccount(ownAccount);
    const bool isAtHost = playerPlace != kNone && True(Call(ctx, base, squad_player_is_at_host, playerPlace));
    const bool hasAccount = Load8(list + 360) != 0, isPlayerGuest = hasAccount && IsGuestAccount(playerAccount);
    // Can the service be asked about the player?
    const bool hasRecord = isOnline && isKnown && hasAccount && !isPlayerGuest;
    const bool isFriend = hasRecord && !isGuest && True(Call(ctx, base, user_is_friend, Load32(list + 268), h3::native::Whole{playerAccount}));
    // Is the user the leader of a group that made itself?
    const bool isLeader = !True(Call(ctx, base, group_session_is_kind_2)) && True(Call(ctx, base, network_session_is_host));
    const bool isStillThere = stayingPlace != kNone && True(Call(ctx, base, network_session_has_player, stayingPlace));

    // The record and the files have pages in the menus; the "gamercard" is the console's own page
    if (hasRecord && isInMenus)
    {
        AddLine(menu::kServiceRecord);
        AddLine(menu::kSharedFiles);
    }
    if (hasRecord)
        AddLine(menu::kGamercard);
    // The leader can give the lead away to the player during a game, and throw the player out in the lobby. Not if the player sits at the
    // console that runs the session
    if (True(Call(ctx, base, game_is_begun)) && !True(Call(ctx, base, game_is_playback)) && isLeader && isStillThere && !isAtHost)
        AddLine(names::kAbdicateLeadership);
    if (isLeader && isStillThere && !isAtHost && True(Call(ctx, base, lobby_host_may_change)))
        AddLine(names::kBootFromSquad);
    if (hasRecord && isOther && !isFriend)
        AddLine(menu::kAddFriend);
    if (hasRecord && isOther)
        AddLine(menu::kSubmitReview);
    // Only if both are in the session: "mute" or "unmute", depending on how it is now
    if (ownPlace == kNone || playerPlace == kNone || !isOther || isPlayerGuest || isAtHost)
        return ctx.r3.u32;
    if (!True(Call(ctx, base, network_user_has_mark, ownPlace, playerPlace)))
        AddLine(names::kMute);
    if (True(Call(ctx, base, network_user_has_mark, ownPlace, playerPlace)))
        AddLine(names::kUnmute);
    return ctx.r3.u32;
})

// Gives each line on the page with the games nearby its colors: that of the team, or that of the player who leads the group.
//   In:  r3 screen: the page
//        r4 second: handed on
//   Out: r3 = nothing of use
H3_REPLACE_INT(824D2738, nearby_page_refresh_inside, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32;
    constexpr uint32_t kGetNumber = 20;                 // a function of a line
    constexpr uint32_t kGetValue = 40, kGetLook = 64;  // functions of the list of games
    GuestFrame frame(ctx, base, 112);
    Call(ctx, base, widget_refresh_inside, screen, second);
    // The list of the games itself, and the part of the page that shows it
    const uint32_t games = menu_pages::FindList(screen, menu::kGameBrowser);
    const uint32_t gameList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kGameBrowser);
    if (games == 0 || gameList == 0)
        return gameList;
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, gameList, widgets::kLine); line != 0;
        line = Call(ctx, base, widget_get_next_line, line, 1u))
    {
        const uint32_t color = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kBaseColor);
        const uint32_t lightColor = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kBaseColorHilite);
        // The game that this line shows, what it told about itself, and how its leader looks {.., +1 (byte) their color}
        const uint32_t found = frame.Address(0), look = frame.Address(16), number = CallMethod(ctx, base, line, kGetNumber);
        if (!True(CallMethod(ctx, base, games, kGetValue, number, found, 4u)))
            continue;
        const uint32_t game = Call(ctx, base, server_squad_get_description, Load32(found));
        if (game == 0 || !True(CallMethod(ctx, base, games, kGetLook, number, look)))
            continue;
        // {.., +170 (2 bytes) the kind of lobby, .., +308 1 = with teams, .., +316 (2 bytes) how many teams, .., +560 the first one}
        constexpr uint32_t kFilms = 4;  // they watch films together
        const bool hasTeams = Load8(game + 308) != 0 && Load16(game + 170) != kFilms;
        const uint32_t which = hasTeams && Short(game + 316) > 0 ? Load32(game + 560) : Signed8(Load8(look + 1));
        Call(ctx, base, widget_color_apply, color, which, hasTeams ? 1u : 0u);
        Call(ctx, base, widget_color_apply, lightColor, which, hasTeams ? 1u : 0u);
    }
    return 0;
})

// Gives the name of something about a line on a page for the rules: the text of its value, its own name, or its help.
//   In:  r3 list: the list {.., +268 the rules, +272 the setting to which the group belongs, or kNone, +276 the group's name}
//        r4 line: which line
//        r5 which: "value", "name", or 670 for the help
//        r6 name: where to put it
//   Out: r3 = 1 if there is one
H3_REPLACE_INT(824D3480, rule_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, which = ctx.r5.u32, name = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t groupName = Load32(list + 276);
    uint32_t group = 0;
    // There are 217 names of groups
    if (int32_t(groupName) >= 0 && int32_t(groupName) < 217)
    {
        const uint32_t menu = Call(ctx, base, rules_menu_get_definition);
        if (menu != 0)
            group = Call(ctx, base, rules_menu_find_group, menu, groupName);
    }
    if (group == 0 || int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(group + 8)))
        return 0;
    // A line leads to another group, to another page, or it is a setting
    const uint32_t lines = Load32(group + 12);
    const uint32_t lineOffset = line * 60;
    const uint32_t lineAt = lineOffset + lines;
    const uint32_t groupTag = Load32(lineAt + 12);
    const uint32_t innerGroup = groupTag != kNone ? TagData(groupTag) : 0;
    const uint32_t pageTag = Load32(lineAt + 28);
    const uint32_t innerPage = pageTag != kNone ? TagData(pageTag) : 0;
    const uint32_t settingTag = Load32(lineAt + 56);
    const uint32_t setting = settingTag != kNone ? TagData(settingTag) : 0;
    // The value. A line that leads on shows three dots
    if (which == names::kValue)
    {
        if (innerGroup != 0 || innerPage != 0)
        {
            // (0x10385 is the text with the three dots)
            Store32(name, menu::kElipsis);
            return 1;
        }
        if (setting != 0)
        {
            const uint32_t parent = Load32(list + 272);
            const uint32_t settingNumber = Load32(setting);
            uint32_t choice = settingNumber;
            // Some settings exist for several things, such as for each team or power-up. Then the parent says which one it is
            if (parent != kNone)
                choice = Call(ctx, base, rules_get_own_setting, parent, settingNumber);
            // How the rules have it, and the text for that
            const uint32_t rules = Load32(list + 268);
            Store8(frame.Address(16), 0);
            const uint32_t isKnown = Call(ctx, base, rules_get_value_entry, rules, choice, settingNumber, frame.Address(16),
                frame.Address(0), frame.Address(4));
            const uint32_t valueName = !True(isKnown) ? names::kValue : Load32(frame.Address(28));
            Store32(name, valueName);
            return 1;
        }
    }
    // The name
    else if (which == names::kName)
    {
        if (innerGroup != 0 || innerPage != 0)
        {
            Store32(name, Load32(lineAt + 36));
            return 1;
        }
        if (setting != 0)
        {
            Store32(name, Load32(setting + 4));
            return 1;
        }
    }
    // The help
    else
    {
        if (which != names::kDescription)
            return 0;
        if (innerGroup != 0 || innerPage != 0)
        {
            Store32(name, Load32(lineAt + 40));
            return 1;
        }
        if (setting != 0)
        {
            Store32(name, Load32(setting + 8));
            return 1;
        }
    }
    return 0;
})

// Puts together what is written into a file with rules: its head, with the name, a description and a check sum, and the rules.
//   In:  r3 screen: the page {.., +12080 room for the description}
//        r4 file: where to put it: {.., +64 the head, .., +292 the kind of the rules, .., +324 the rules}
//        r5 name: the file's name
//        r6 rules: the rules {+0 their kind, .., +20 their name, +52 their description, .., +428 flags}
//        r7 usesKindName: 1 to describe them with the name of their kind, 0 with their own name
//   Out: r3 = nothing of use
H3_REPLACE_INT(824D3F48, rule_page_make_file, {
    const uint32_t screen = ctx.r3.u32, file = ctx.r4.u32, name = ctx.r5.u32, rules = ctx.r6.u32, usesKindName = ctx.r7.u32;
    GuestFrame frame(ctx, base, 3056);
    constexpr uint32_t kLetters = 128, kKinds = 11, kNoSuchText = 249, kUserSize = 2512, kIsOfGame = 1, kFileSize = 956;
    constexpr uint32_t kSave = 0x73617665;  // the letters "save"
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen), kind = Load32(rules);
    // On which rules are these based? The name of their kind, such as "Slayer", or their own name
    const uint32_t basedOn = frame.Address(32), kindName = frame.Address(928);
    bool hasKindName = false;
    if (True(usesKindName))
    {
        Store16(kindName, 0);
        hasKindName = True(Call(ctx, base, string_id_get_text, kind < kKinds ? Load32(kRulesTexts + kind * 4) : kNoSuchText, kindName));
    }
    if (hasKindName)
        Call(ctx, base, ustrncpy, basedOn, kindName, kLetters);
    else
        h3::native::menu_pages::CopyText(basedOn, rules + 20, kLetters);
    // The description is a text such as "based on ..., by ...". For that the name and the player are filled in
    const uint32_t fillIns = frame.Address(0), player = SignedShort(kUserPlayer + controller * kUserSize);
    Store32(fillIns, player);
    Store32(fillIns + 4, 0);
    Store32(fillIns + 8, basedOn);
    Store32(fillIns + 12, 0);
    Store32(fillIns + 16, kNone);
    Call(ctx, base, save_texts_set, fillIns);
    const uint32_t description = screen + 12080, oldDescription = frame.Address(416), shortDescription = frame.Address(288);
    const uint32_t hasDescription = Call(ctx, base, menu_get_text, player, kSave, saves::kDefaultGameVariantSaveDescriptionFormat, description,
        kLetters);
    Call(ctx, base, save_texts_clear);
    if (!True(hasDescription))
    {
        // Without such a text the old description stays
        Store16(oldDescription, 0);
        Call(ctx, base, utf8_string_to_wide, rules + 52, oldDescription, 256u);
        Call(ctx, base, ustrncpy, description, oldDescription, kLetters);
    }
    Call(ctx, base, string16_to_utf8, description, shortDescription, kLetters);
    // From now on they are not the game's own rules any more
    Store16(rules + 428, uint32_t(Load16(rules + 428)) & ~kIsOfGame);
    Call(ctx, base, record_set_description, rules + 4, shortDescription);
    // The head with its check sum, and the rules behind it
    Call(ctx, base, game_variant_make_check_sum, rules);
    const uint64_t checkSum = ctx.r3.u64;
    const uint32_t storedKind = Call(ctx, base, rules_kind_to_stored_kind, kind);
    Call(ctx, base, saved_file_make_head, file + 64, controller, storedKind, name, description, h3::native::Whole{ checkSum }, kFileSize);
    Store32(file + 292, kind);
    return Call(ctx, base, game_rules_copy_as_kind, file + 324, rules);
})

// Goes on with storing changed rules under a new name, one step at each call: the user writes a name, the online service looks whether it
// is allowed, a new file is made, and the rules are written into it.
//   In:  r3 screen: the page; its places are named below
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D4430, rule_page_continue_new_name, {
    // Places of the page
    constexpr uint32_t kRules = 6792, kOldName = 6812, kRulesBefore = 7404, kWhatItDoes = 8220, kQuestionIsOpen = 8224, kAnswer = 8228,
        kContent = 8232;
    constexpr uint32_t kUser = 9188, kKeyboard = 9192, kNewName = 9196, kNameCheck = 9708, kIsNameSent = 11768, kIsNameAllowed = 11772;
    constexpr uint32_t kMakeJob = 70984, kWriteJob = 70988, kHasWorked = 71000, kIsFinished = 71004, kFile = 71008, kNoteIsShown = 71012;
    // Each user has 672 bytes about their stored files
    constexpr uint32_t kStoreBytes = 672, kContentBytes = 956, kNameLetters = 256;
    constexpr uint32_t kYes = 1, kNo = 2, kIsWritten = 4, kOnInternet = 2;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2256);
    const auto TellItFailed = [&] {
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveGameVariantFailed, 0u, 0u, 255u, 0u, 1u);
    };
    // The work with the file is done beside the game, and leaves its results in the page
    const auto Result = [&](uint32_t at) {
        const uint32_t value = Load32(screen + at);
        Barrier();
        return value;
    };
    // The keyboard and the question to the service have the same shape: +6 is how far it is, 1 to 3 while it isn't over
    const auto IsBusy = [&](uint32_t task) { return Load16(task + 6) >= 1 && Load16(task + 6) <= 3; };
    bool isOver = false, isStored = false;
    const uint32_t keyboard = Load32(screen + kKeyboard), writer = keyboard != 0 ? Load32(keyboard + 8) : kNone;
    if (writer < 4)
    {
        // First step: a user writes the name
        if (IsBusy(keyboard))
            return 0;
        // Done. Is there a name? Then clean it, and look whether it can be used
        isOver = true;
        const uint32_t name = frame.Address(560), nameForService = frame.Address(16);
        if (Load16(keyboard + 6) == kIsWritten)
        {
            Call(ctx, base, wide_string_copy_256, name, keyboard + 16);
            Call(ctx, base, file_name_clean, name);
            const uint32_t rulesKind = Load32(screen + kRules), store = kStoredFiles + writer * kStoreBytes;
            if (True(Call(ctx, base, allocation_is_live, store)))
            {
                const uint32_t user = Load32(Load32(screen + kKeyboard) + 8), picture = Call(ctx, base, rules_kind_to_picture, rulesKind);
                if (True(Call(ctx, base, stored_file_rename, store, user, name, picture)))
                {
                    Call(ctx, base, ustrncpy, screen + kNewName, name, kNameLetters);
                    // On the internet the service must allow the name first. Anywhere else the rules can be stored at once
                    if (Call(ctx, base, network_session_get_class) == kOnInternet)
                    {
                        Store32(nameForService, screen + kNewName);
                        uint32_t language = Load32(kConsoleLanguage);
                        if (language == kNone)
                        {
                            language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
                            Store32(kConsoleLanguage, language);
                        }
                        Call(ctx, base, text_request_set, screen + kNameCheck, language, nameForService, 1u);
                        Call(ctx, base, shared_places_add, screen + kNameCheck);
                        isOver = false;
                    }
                    else
                        isOver = True(Call(ctx, base, rule_page_store_new, screen, screen + kNewName));
                }
            }
        }
        // The keyboard isn't needed any more
        CallMethod(ctx, base, Load32(screen + kKeyboard), 28);
        Store32(Load32(screen + kKeyboard) + 8, kNone);
        Store32(screen + kKeyboard, 0);
    }
    else if (int32_t(Load32(screen + kIsNameSent)) > 0)
    {
        // Second step: the service looks at the name. If it isn't allowed, the user is asked whether the old one shall be used
        if (IsBusy(screen + kNameCheck))
            return 0;
        if (Load8(screen + kIsNameAllowed) != 0)
            isOver = True(Call(ctx, base, rule_page_store_new, screen, screen + kNewName));
        else if (Load32(screen + kNoteIsShown) == 0)
        {
            isOver = !menu_pages::AskQuestion(ctx, base, screen, Load32(screen + kUser), questions::kConfirmBadName, true);
            if (!isOver)
            {
                Store32(screen + kAnswer, 0);
                Store32(screen + kQuestionIsOpen, 1);
            }
        }
        // The question to the service isn't needed any more
        CallMethod(ctx, base, screen + kNameCheck, 28);
    }
    else if (Load32(screen + kQuestionIsOpen) == 1)
    {
        // Third step: wait for the user's answer. "Yes" stores under the old name, "no" is the end
        const uint32_t answer = Load32(screen + kAnswer);
        if (answer != kYes && answer != kNo)
            return 0;
        isOver = answer == kNo || True(Call(ctx, base, rule_page_store_new, screen, screen + kOldName));
        Store32(screen + kQuestionIsOpen, kNone);
        Store32(screen + kAnswer, 0);
    }
    else if (Load32(screen + kMakeJob) != kNone)
    {
        // Fourth step: the file is being made. When it is there, write the rules into it
        if (Result(kIsFinished) != 1)
            return 0;
        if (Result(kHasWorked) != 1)
            TellItFailed();  // (it is over with the next call, because nothing is being written)
        else if (Result(kFile) == kNone)
        {
            TellItFailed();
            isOver = true;
        }
        else
        {
            Call(ctx, base, rule_page_make_file, screen, screen + kContent, screen + kNewName, screen + kRules, 1u);
            const uint32_t file = Result(kFile);
            const uint32_t writing = Call(ctx, base, stored_file_open_for_writing, Load32(screen + kUser), file, 0u, screen + kContent, kContentBytes,
                screen + kHasWorked, screen + kIsFinished);
            Store32(screen + kWriteJob, writing);
            if (writing == kNone)
            {
                TellItFailed();
                isOver = true;
            }
            isStored = true;
        }
        Store32(screen + kMakeJob, kNone);
    }
    else if (Load32(screen + kWriteJob) == kNone)
    {
        TellItFailed();
        isOver = true;
    }
    else
    {
        // Last step: wait until all is written. Then the lobby gets the new rules, too
        if (Result(kIsFinished) != 1)
            return 0;
        isOver = true;
        if (Result(kHasWorked) != 1)
            TellItFailed();
        else
        {
            isStored = true;
            // Where does the new file lie, and what does its head say?
            const uint32_t store = kStoredFiles + Load32(screen + kUser) * kStoreBytes, place = frame.Address(288), description = frame.Address(32);
            if (True(Call(ctx, base, allocation_is_live, store)) && True(Call(ctx, base, content_file_get_place, store, Result(kFile), place)) &&
                True(Call(ctx, base, content_file_get_description, store, Result(kFile), description)))
            {
                const uint32_t head = frame.Address(1072), entry = frame.Address(1456), lastArgument = frame.Address(4);
                Call(ctx, base, stored_head_make_long, head, description);
                Store8(lastArgument + 3, 1);
                Call(ctx, base, rules_file_entry_make, entry, head, 1u, Load32(screen + kUser), place, kNone, kNone, 0u);
                Call(ctx, base, lobby_choose_thing, kLobbyChoices, Load32(screen + kUser), entry, 0u, Load32(screen + 200));
            }
            // From now on this file is the one that the page changes
            const uint32_t file = Result(kFile);
            if (file != kNone)
                Call(ctx, base, rule_page_choose_stored_rules, screen, Load32(screen + kUser), file);
        }
        Store32(screen + kWriteJob, kNone);
    }
    if (!isOver)
        return 0;
    // It is over, well or not. If the rules are stored, they are "the rules from before" from now on
    Store32(screen + kWhatItDoes, 0);
    Store32(screen + kQuestionIsOpen, kNone);
    Store32(screen + kAnswer, 0);
    if (isStored)
        Call(ctx, base, game_rules_copy_as_kind, screen + kRulesBefore, screen + kRules);
    // Let go of the file
    if (Result(kFile) != kNone)
    {
        const uint32_t store = kStoredFiles + Load32(screen + kUser) * kStoreBytes;
        Call(ctx, base, content_file_let_go, store, Result(kFile), 0u);
        Barrier();
        Exchange(base, screen + kFile, kNone);
    }
    return 0;
})

// Goes on with storing changed rules under another name, a step at each call: the user writes the name, a new file is made and written,
// and the old file is deleted.
//   In:  r3 screen: the page {.., +6792 the rules, .., +7404 the rules before, .., +8220 what it does, .., +9188 the user, +9192 the
//          page with the keyboard, +9196 the name, .., +12952 1 if the rules come from a file, +12956 its kind of place, .., +12968 its
//          path, .., +70984 the work that makes the file, +70988 the work that writes it, +70992 the work that deletes the old one, ..,
//          +71000 1 = it worked, +71004 1 = finished, +71008 the file}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D4B18, rule_page_continue_moving, {
    constexpr uint32_t kRules = 6792, kRulesBefore = 7404, kUser = 9188, kKeyboard = 9192, kName = 9196, kMostLetters = 255;
    constexpr uint32_t kMakesFile = 70984, kWritesFile = 70988, kDeletesFile = 70992;  // the three pieces of work, kNone when there is none
    constexpr uint32_t kHasWorked = 71000, kIsFinished = 71004, kFile = 71008;         // what the work in the background tells
    constexpr uint32_t kStateIsDone = 4;                                               // of the keyboard; 1 to 3 while it is open
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 384);
    bool isOver = false, isWritten = false;
    // The work runs on another thread, so what it tells is read behind a barrier
    const auto Told = [&](uint32_t which) {
        const uint32_t value = Load32(screen + which);
        Barrier();
        return value;
    };
    const auto TellThatItFailed = [&] { Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveGameVariantFailed, 0u, 0u, 255u, 0u, 1u);
        };

    // First step: the user writes the name. When they are done, the file is made
    const auto TakeName = [&] {
        const uint32_t keyboard = Load32(screen + kKeyboard), state = SignedShort(keyboard + 6);
        if (state >= 1 && state <= 3)
            return;
        isOver = true;
        if (Load16(keyboard + 6) == kStateIsDone)
        {
            for (uint32_t i = 0; i <= kMostLetters; ++i)
            {
                const uint32_t letter = Load16(keyboard + 16 + i * 2);
                Store16(screen + kName + i * 2, letter);
                if (letter == 0)
                    break;
            }
            Store16(screen + kName + kMostLetters * 2, 0);
            isOver = True(Call(ctx, base, rule_page_store_new, screen, screen + kName));
        }
        // The keyboard isn't needed any more
        CallMethod(ctx, base, Load32(screen + kKeyboard), 28);
        Store32(Load32(screen + kKeyboard) + 8, kNone);
        Store32(screen + kKeyboard, 0);
    };
    // Second step: the file is being made. When it is there, the rules are written into it
    const auto WriteRules = [&] {
        if (Told(kIsFinished) != 1)
            return;
        const bool hasWorked = Told(kHasWorked) == 1;
        if (!hasWorked || Told(kFile) == kNone)
        {
            TellThatItFailed();
            Store32(screen + kMakesFile, kNone);
            isOver = hasWorked;  // (if not, the next call sees that there is nothing left to do)
            return;
        }
        // The head of the file and the rules: 956 bytes
        const uint32_t content = screen + 8232;
        Call(ctx, base, rule_page_make_file, screen, content, screen + kName, screen + kRules, 0u);
        const uint32_t rulesKind = Load32(screen + kRules);
        const uint32_t file = Told(kFile);
        Call(ctx, base, rules_kind_to_stored_kind, rulesKind);
        const uint32_t writing = Call(ctx, base, stored_file_open_for_writing, Load32(screen + kUser), file, 0u, content, 956u, screen + kHasWorked,
            screen + kIsFinished);
        Store32(screen + kWritesFile, writing);
        if (writing == kNone)
        {
            TellThatItFailed();
            isOver = true;
        }
        Store32(screen + kMakesFile, kNone);
        isWritten = true;
    };
    // The rules came from a stored file: that one is deleted now. False if there is nothing to delete
    const auto DeleteOldFile = [&] {
        const uint32_t user = Load32(screen + kUser);
        const uint32_t oldFile = Call(ctx, base, file_reference_make, frame.Address(0), screen + 12968, 0u);
        const uint32_t oldNumber = Call(ctx, base, content_catalogue_find_by_path, user * 672 + kStoredFiles, oldFile);
        if (oldNumber != kNone)
            Store32(screen + kDeletesFile, Call(ctx, base, stored_file_delete_begin, Load32(screen + kUser), oldNumber, screen + kHasWorked,
                screen + kIsFinished));
        return Load32(screen + kDeletesFile) != kNone;
    };
    // Third step: the rules are being written. When that is done, the lobby gets them, too
    const auto WaitForRules = [&] {
        if (Told(kIsFinished) != 1)
            return;
        isOver = true;
        if (Told(kHasWorked) == 1)
        {
            isWritten = true;
            if (const uint32_t file = Told(kFile); file != kNone)
                Call(ctx, base, rule_page_choose_stored_rules, screen, Load32(screen + kUser), file);
            if (Load8(screen + 12952) != 0 && Load32(screen + 12956) == 1)
                isOver = !DeleteOldFile();
        }
        Store32(screen + kWritesFile, kNone);
    };
    // Fourth step: the old file is being deleted
    const auto WaitForDeletion = [&] {
        if (Told(kIsFinished) != 1)
            return;
        isWritten = Told(kHasWorked) == 1;
        Store32(screen + kDeletesFile, kNone);
        isOver = true;
    };

    // Which step is it? +8 of the keyboard is the controller that writes, -1 if nobody does any more
    const uint32_t keyboard = Load32(screen + kKeyboard);
    if (keyboard != 0 && Load32(keyboard + 8) < 4)
        TakeName();
    else if (Load32(screen + kMakesFile) != kNone)
        WriteRules();
    else if (Load32(screen + kWritesFile) != kNone)
        WaitForRules();
    else if (Load32(screen + kDeletesFile) != kNone)
        WaitForDeletion();
    else
        isOver = true;
    if (!isOver)
        return screen;

    // It is over: let go of the file. If the rules are stored, they are "the rules from before" from now on
    if (Told(kFile) != kNone)
    {
        const uint32_t user = Load32(screen + kUser);
        const uint32_t file = Told(kFile);
        Call(ctx, base, content_file_let_go, user * 672 + kStoredFiles, file, 0u);
        Barrier();
        Exchange(base, screen + kFile, kNone);
    }
    Store32(screen + 8220, 0);
    Store32(screen + 8224, kNone);
    Store32(screen + 8228, 0);
    if (isWritten)
        Call(ctx, base, game_rules_copy_as_kind, screen + kRulesBefore, screen + kRules);
    return ctx.r3.u32;
})

// The user has answered a question of the page for the rules: how they shall be stored, whether an old file may be written over, whether
// a name that isn't allowed shall be replaced.
//   In:  r3 screen: the page {.., +64 its name, .., +200 its number, .., +6792 the rules, .., +6812 their name, .., +8220 what it does,
//          +8224 which question is open, +8228 the answer}
//        r4 answer: the answer {.., +16 which controller, .., +24 which line was chosen, +28 to which question}
//   Out: r3 = 1 if it was one of these questions
H3_REPLACE_INT(824D4F40, rule_page_take_answer, {
    const uint32_t screen = ctx.r3.u32, answer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kStoreSize = 672, kWhatItDoes = 8220, kOpenQuestion = 8224, kAnswer = 8228;
    enum : uint32_t { kYes = 1, kNo = 2 };
    enum : uint32_t { kSameFile = 0, kNewFile = 1, kOnlyThisGame = 2, kNotAtAll = 3 };  // what the user wishes
    const uint32_t question = Load32(answer + 28), line = Load32(answer + 24), user = Load32(answer + 16);
    uint32_t wish = kNone;
    switch (question)
    {
    case questions::kVariantSaveOptions:
        wish = line == 0 ? kNewFile : line == 1 ? kNotAtAll : kNone;
        break;
    case questions::kVariantSaveOptionsDirty:  // the rules come from a file, and have changed
    {
        constexpr uint32_t kWishes[] = { kNewFile, kSameFile, kOnlyThisGame, kNotAtAll };
        wish = line < std::size(kWishes) ? kWishes[line] : kNone;
        break;
    }
    case questions::kVariantSaveOptionsNonwriteable:  // the same, but the file can't be changed
    {
        constexpr uint32_t kWishes[] = { kNewFile, kOnlyThisGame, kNotAtAll };
        wish = line < std::size(kWishes) ? kWishes[line] : kNone;
        break;
    }
    case questions::kConfirmSavedGameOverwrite:
    case questions::kConfirmSavedGameDelete + 1:
        // A question that was asked while storing: note "yes" or "no" for the work that goes on
        if (line == 0)
        {
            wish = Load32(screen + kOpenQuestion);
            Store32(screen + kAnswer, kYes);
        }
        else if (line == 1)
            Store32(screen + kAnswer, kNo);
        break;
    case questions::kNeedToSelectStorageDeviceToSave:
        // The user wants to choose where files are stored
        if (line == 0)
            Call(ctx, base, user_begin_sign_in_check, user);
        return 1;
    default:
        return 0;
    }

    // Can this user store files at all? If not, they are asked to sign in
    const auto HasStore = [&] {
        if (True(Call(ctx, base, allocation_is_live, kStoredFiles + user * kStoreSize)))
            return true;
        Call(ctx, base, online_ask_to_sign_in, user, Load32(screen + 64), Load32(screen + 200));
        return false;
    };
    const auto SetQuestion = [&](uint32_t which) {
        Store32(screen + kOpenQuestion, which);
        Store32(screen + kAnswer, 0);
    };
    if (wish == kSameFile)
    {
        // Is there a file with this name already, and the user has not said yes to that? Ask
        const uint32_t kind = Call(ctx, base, rules_kind_to_picture, Load32(screen + 6792));
        const uint32_t sameName = Call(ctx, base, content_catalogue_find_by_name, kStoredFiles + user * kStoreSize, screen + 6812, kind);
        if (sameName != kNone && Load32(screen + kAnswer) != kYes)
        {
            if (menu_pages::AskQuestion(ctx, base, screen, user, questions::kConfirmSavedGameOverwrite, true))
                SetQuestion(kSameFile);
        }
        else if (HasStore())
        {
            Call(ctx, base, rule_page_begin_storing_again, screen, user);
            SetQuestion(kNone);
        }
    }
    else if (wish == kNewFile)
    {
        // The user writes a name first
        if (HasStore() && Load32(screen + kOpenQuestion) != kNewFile)
        {
            Call(ctx, base, rule_page_begin_new_name, screen, user);
            SetQuestion(kNone);
        }
    }
    else if (wish == kOnlyThisGame)
        Store32(screen + kWhatItDoes, 4);  // put the rules back later
    return 1;
})

// A line was chosen on the page for the rules: one that leads on opens the next page; a setting shows its values, and the value that is
// chosen there goes into the rules, with the user as the one who changed them.
//   In:  r3 rulePage: the page {.., +216 the part that has the light, +220 1 if none has, .., +6792 the rules, +6796 their names, ..,
//          +8016 which setting is being changed, or -1, +8020 the way to this page (12 bytes each), .., +8212 how many steps, +8216
//          where in the list}
//        r4 event: the event {.., +16 which controller}
//        r5 list: in which list: "spinner" or "game_options"
//        r6 the line
//        r7 data: what the list shows
//   Out: r3 = 1 if it is dealt with
// (name unconfirmed)
H3_REPLACE_INT(824D5278, rule_page_press_line, {
    // Places of the page. The way to this page has up to 16 steps of 12 bytes
    constexpr uint32_t kLitPart = 216, kNothingIsLit = 220, kRules = 6792, kNames = 6796, kRulesBefore = 7404, kRulesBits = 7220;
    constexpr uint32_t kSettingNow = 8016, kWay = 8020, kDepth = 8212, kListPlace = 8216, kStepBytes = 12, kMostSteps = 16;
    // Functions of a list's data: gives the number, the name or the whole entry of a line
    constexpr uint32_t kGetNumber = 44, kGetName = 52, kGetEntry = 40, kGetLine = 20, kClose = 108;
    constexpr uint32_t kSettingCount = 621, kMessageBytes = 1496;
    const uint32_t rulePage = ctx.r3.u32, event = ctx.r4.u32, list = ctx.r5.u32, line = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 544);
    const uint32_t valuePlace = frame.Address(32), value = frame.Address(36);
    Store8(valuePlace, 0);
    // In a lobby only the leader may change the rules
    const auto MayChange = [&] { return !True(Call(ctx, base, session_is_active)) || True(Call(ctx, base, network_session_is_host)); };
    // Some settings exist for several things, such as for each team. Then the last step of the way says which one it is
    const auto LastStep = [&] {
        const uint32_t depth = Load32(rulePage + kDepth);
        return depth < kMostSteps ? Load32(rulePage + kWay + depth * kStepBytes) : kNone;
    };
    const auto OwnSetting = [&](uint32_t setting) {
        const uint32_t which = LastStep();
        return which == kNone ? setting : Call(ctx, base, rules_get_own_setting, which, setting);
    };
    // Writes into the rules who changed them: the user's name in letters of one byte (others become "?"), and their account
    const auto NoteUser = [&] {
        constexpr uint32_t kUserBytes = 2512, kAccountBytes = 392, kNameLetters = 16;
        const uint32_t texts = frame.Address(144), name = texts + 168, isOnline = texts + 188, account = texts + 192;
        Call(ctx, base, memory_copy, texts, rulePage + kNames + 8, 248u);
        const uint32_t userOffset = Load32(event + menu_events::kController) * kUserBytes, user = kConsoleUsers + userOffset;
        for (uint32_t i = 0; i < kNameLetters; i += 4)
            Store32(name + i, 0);
        if (True(Call(ctx, base, local_user_is_online, user)))
            for (uint32_t i = 0; i < kNameLetters; ++i)
            {
                const uint32_t letter = Load16(kUserName + userOffset + i * 2);
                Store8(name + i, i == kNameLetters - 1 ? 0 : letter <= 127 ? letter : uint32_t('?'));
                if (letter == 0)
                    break;
            }
        const uint32_t accountNumber = SignedShort(kUserPlayer + userOffset);
        Store64(account, accountNumber < 4 ? Load64(kOwnUserAccounts + accountNumber * kAccountBytes) : 0);
        Store8(isOnline, Call(ctx, base, local_user_is_online, user));
        // From now on they are not the game's own rules any more
        Store16(rulePage + kRulesBits, uint32_t(Load16(rulePage + kRulesBits)) & ~1u);
        Call(ctx, base, game_names_copy, rulePage + kNames, texts);
    };
    if (list == menu::kSpinner)
    {
        // A value was chosen from the list that is open in the lit line
        uint32_t isDone = 0;
        if (MayChange() && Load32(rulePage + kSettingNow) < kSettingCount)
        {
            uint32_t openLine = 0, values = 0;
            const uint32_t litPart = Load8(rulePage + kNothingIsLit) == 0 ? Load32(rulePage + kLitPart) : 0;
            if (litPart != 0 && Load32(litPart + 8) == widgets::kLine)
            {
                openLine = litPart;
                const uint32_t itsList = Call(ctx, base, widget_find_own_list, litPart);
                if (itsList != 0)
                    values = Call(ctx, base, list_widget_get_data, itsList);
            }
            const uint32_t valueNumber = openLine != 0 ? CallMethod(ctx, base, openLine, kGetLine, 0u, 0u, line) : kNone;
            if (values != 0)
            {
                // A setting is a number (kind 0) or a name (kind 1), such as that of a weapon
                const uint32_t ownSetting = OwnSetting(Load32(rulePage + kSettingNow)), kind = Call(ctx, base, setting_get_value_kind, ownSetting);
                if (kind <= 1 && True(CallMethod(ctx, base, values, kind == 0 ? kGetNumber : kGetName, valueNumber, names::kValue, value)) &&
                    True(Call(ctx, base, rules_set_setting_value, rulePage + kRules, ownSetting, kind, Load32(value))))
                    NoteUser();
            }
            // Close the list with the values
            if (openLine != 0)
                isDone = CallMethod(ctx, base, openLine, kClose);
        }
        Store32(rulePage + kSettingNow, kNone);
        return True(isDone) ? isDone : 0;
    }
    // A line of the page itself
    if (list != menu::kGameOptions || !True(Call(ctx, base, rule_page_can_open_line, rulePage)))
        return 0;
    // Its entry: {.., +12 a page for one of several things, .., +28 another group of settings, +32 for which thing, .., +56 a setting}
    const uint32_t lineNumber = CallMethod(ctx, base, line, kGetLine, 0u, list, line, data), entry = frame.Address(80);
    if (!True(CallMethod(ctx, base, data, kGetEntry, lineNumber, entry, 60u)))
        return 0;
    // Notes the step on the way, and opens the page that belongs to a tag. Without memory for it only the step is noted
    const auto OpenPage = [&](uint32_t tag, uint32_t which) {
        const uint32_t page = TagData(tag);
        if (int32_t(Load32(page + 4)) <= 0)
            return false;
        const uint32_t screenName = Load32(Load32(page + 8) + 4), depth = Load32(rulePage + kDepth);
        if (screenName == kNone || depth >= kMostSteps)
            return false;
        Store32(rulePage + kWay + 8 + depth * kStepBytes, lineNumber);
        Store32(rulePage + kDepth, depth + 1);
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, kMessageBytes);
        if (memory == 0)
            return false;
        const uint32_t controller = Load32(event + menu_events::kController), depthNow = Load32(rulePage + kDepth),
            listPlace = Load32(rulePage + kListPlace);
        const uint32_t window = Call(ctx, base, screen_get_window, rulePage);
        // Arguments that don't fit into registers
        Store32(frame.Address(4), screenName);
        Store32(frame.Address(12), kNone);
        Store32(frame.Address(20), rulePage + kWay);
        Store32(frame.Address(28), depthNow);
        const uint32_t message = Call(ctx, base, rule_page_message_new, memory, 0u, controller, window, listPlace, rulePage + kRules,
            rulePage + kRulesBefore, which);
        if (message == 0)
            return false;
        Store32(message + 24, 4);
        Call(ctx, base, menu_message_post, message);
        return true;
    };
    const uint32_t groupTag = Load32(entry + 28), pageTag = Load32(entry + 12), settingTag = Load32(entry + 56);
    if (groupTag != kNone && OpenPage(groupTag, Load32(entry + 32)))
        return 1;
    if (pageTag != kNone)
        return OpenPage(pageTag, LastStep()) ? 1 : 0;
    // It is a setting: open the list with its values, with the light on the one that counts now
    if (settingTag == kNone || !MayChange())
        return 0;
    const uint32_t setting = TagData(settingTag), ownSetting = OwnSetting(Load32(setting)), valueCount = Load32(setting + 4);
    if (!True(Call(ctx, base, list_widget_open_inner_list, Call(ctx, base, widget_find_own_list, line), menu::kSpinner, valueCount, 0u)))
        return 0;
    const uint32_t valueList = Call(ctx, base, widget_find_child, line, widgets::kList, menu::kSpinner);
    if (valueList != 0)
    {
        const uint32_t settingNumber = Load32(setting);
        Store32(value, 0);
        Store8(frame.Address(48), 0);
        if (True(Call(ctx, base, rules_get_value_entry, rulePage + kRules, ownSetting, settingNumber, frame.Address(48), valuePlace, value)))
        {
            const uint32_t placeNow = SignedShort(valuePlace);
            if (placeNow != kNone)
                Call(ctx, base, list_widget_choose_data_line, valueList, placeNow, 0u);
        }
    }
    Store32(rulePage + kSettingNow, Load32(setting));
    return 1;
})

// Can a line be opened now? Not while the part that has the light still moves in, out or along.
//   In:  r3 screen: the page {.., +216 the part that has the light, +220 1 if none has}
//   Out: r3 = 1 if it can
H3_REPLACE_INT(824D5A10, rule_page_can_open_line, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t litPart = Load8(screen + 220) != 0 ? 0 : Load32(screen + 216);
    // The twelve kinds of movement during which it must wait
    Store32(frame.Address(0), 6);
    Store32(frame.Address(4), 7);
    Store32(frame.Address(8), 8);
    Store32(frame.Address(12), 9);
    Store32(frame.Address(16), 10);
    Store32(frame.Address(20), 11);
    Store32(frame.Address(24), 12);
    Store32(frame.Address(28), 13);
    Store32(frame.Address(32), 32);
    Store32(frame.Address(36), 33);
    Store32(frame.Address(40), 34);
    Store32(frame.Address(44), 35);
    if (litPart == 0)
        return 1;
    // The part itself is drawn by a picture; +104 has one bit for each kind of movement that runs at the moment
    const uint32_t picture = Call(ctx, base, widget_find_child_by_type, litPart, widgets::kText);
    if (picture == 0)
        return 1;
    const uint64_t runningAnimations = Load64(picture + 104);
    // Is one of them running?
    uint32_t kindAt = frame.Address(0);
    for (uint32_t kindNumber = 0; kindNumber < 12; ++kindNumber)
    {
        if (!(((ppc::Sld(1, Load32(kindAt))) & runningAnimations) == 0))
            return 0;
        kindAt = kindAt + 4;
    }
    return 1;
})

// Gives the changed rules to the session, so that the next game uses them, and notes them for the case that the console starts anew.
//   In:  r3 screen: the page {.., +6792 the rules}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824D5CB0, rule_page_use_rules, {
    const uint32_t newRules = ctx.r3.u32 + 6792;
    constexpr uint32_t kForge = 5, kStartDataBytes = 0x2C120;
    GuestFrame frame(ctx, base, 180544);
    const uint32_t rules = Call(ctx, base, active_session_get_rules);
    if (rules == 0)
        return 0;
    // Did the user change anything? Only the leader's rules count, and only rules that can be sent
    uint32_t last = Call(ctx, base, game_rules_are_same, rules, newRules);
    if (!True(last))
    {
        if (!True(Call(ctx, base, rules_are_valid, newRules)))
            last = Call(ctx, base, rules_are_valid_after_packing, newRules);  // (nobody looks at the answer)
        else if (last = Call(ctx, base, network_session_is_host); True(last))
            last = Call(ctx, base, lobby_save_rules, newRules);
    }
    // The console remembers how the next game shall start, if it has to start anew. The Forge isn't begun again
    if (Load32(rules) == kForge)
        return last;
    const uint32_t startData = frame.Address(0);  // {.., +36 the rules, ..}
    const uint32_t gameState = Call(ctx, base, game_state_get_for_reading);
    Call(ctx, base, session_start_data_clear_second, startData);
    Call(ctx, base, memory_copy, startData, gameState, kStartDataBytes);
    Call(ctx, base, game_rules_copy, startData + 36, newRules);
    return Call(ctx, base, shared_state_set_next_game, startData);
})

// The changed rules are stored: tells the lobby that this file is what is chosen now.
//   In:  r3 screen: the page {.., +6792 the rules, .., +6812 their name, .., +6844 their description}
//        r4 controller: whose file
//        r5 file: the number of the file
//   Out: r3 = nothing of use
H3_REPLACE_INT(824D5D90, rule_page_choose_stored_rules, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32, file = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2448);
    Store8(frame.Address(272), 0);
    const uint32_t storeOffset = controller * 672;
    const uint32_t store = storeOffset + kStoredFiles;
    const uint32_t hasPath = Call(ctx, base, stored_file_get_path_by_number, store, file, frame.Address(272));
    if (!(True(hasPath)))
        return hasPath;
    // Make a head for it, as it stands in the file
    Store16(frame.Address(528), 0);
    Call(ctx, base, utf8_string_to_wide, screen + 6844, frame.Address(528), 256u);
    const uint32_t kind = Load32(screen + 6792);
    Call(ctx, base, game_variant_make_check_sum, screen + 6792);
    const uint64_t checkSum = ctx.r3.u64;
    const uint32_t storedKind = Call(ctx, base, rules_kind_to_stored_kind, kind);
    Call(ctx, base, saved_file_make_head, frame.Address(16), controller, storedKind, screen + 6812, frame.Address(528),
        h3::native::Whole{checkSum}, 956u);
    Store32(frame.Address(244), Load32(screen + 6792));
    Call(ctx, base, stored_head_make_long, frame.Address(1040), frame.Address(16));
    // The entry for the list of rules
    // Two marks of the file for the list: whether it is new, and whether it is damaged
    const uint32_t isNew = Call(ctx, base, content_file_is_new, store, file);
    const uint32_t isDamaged = Call(ctx, base, content_file_is_broken, store, file);
    const uint32_t reference = Call(ctx, base, file_reference_make, frame.Address(1424), frame.Address(272), 0u);
    Store8(frame.Address(7), isNew);
    Call(ctx, base, rules_file_entry_make, frame.Address(1696), frame.Address(1040), 1u, controller, reference, kNone, kNone, isDamaged);
    return Call(ctx, base, lobby_choose_thing, kLobbyChoices, controller, frame.Address(1696), 0u, kNone);
})

// Begins to write the changed rules into the file from which they came.
//   In:  r3 screen: the page {.., +6792 the rules, .., +8220 what it does, .., +8232 what is written, .., +9188 the user, .., +12336 a
//          copy of how the game was set up, .., +12952 1 if the rules come from a file, +12956 its kind of place, .., +12968 its path,
//          .., +70996 the work, +71000, +71004, +71008 the file}
//        r4 controller: whose file
//   Out: r3 = nothing of use
H3_REPLACE_INT(824D60B8, rule_page_begin_storing_again, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32;
    constexpr uint32_t kRules = 6792, kDoes = 8220, kHead = 8232, kUser = 9188, kSetup = 12336, kIsFromFile = 12952, kPlace = 12956, kPath = 12968;
    constexpr uint32_t kWork = 70996, kResult = 71000, kSize = 71004, kFile = 71008;
    constexpr uint32_t kStores = 1, kOnDisk = 1;                                  // what the page does; a kind of place
    constexpr uint32_t kSetupBytes = 58648, kHeadBytes = 956, kUserFileBytes = 672;
    GuestFrame frame(ctx, base, 336);
    // Something is being stored already
    if (Load32(screen + kDoes) != 0 || Load32(screen + kWork) != kNone)
        return screen;
    uint32_t last = Call(ctx, base, memory_copy, screen + kSetup, Call(ctx, base, game_state_get_for_reading) + 32, kSetupBytes);
    if (Load8(screen + kIsFromFile) != 0 && Load32(screen + kPlace) == kOnDisk)
    {
        // Find the file by its path. Other threads look at its number, too
        const uint32_t kind = Load32(screen + kRules), path = Call(ctx, base, file_reference_make, frame.Address(0), screen + kPath, 0u);
        last = Call(ctx, base, content_catalogue_find_by_path, kStoredFiles + controller * kUserFileBytes, path);
        Barrier();
        Exchange(base, screen + kFile, last);
        const uint32_t found = Load32(screen + kFile);
        Barrier();
        if (found != kNone)
        {
            // Head and rules, then the writing begins
            Call(ctx, base, rule_page_make_file, screen, screen + kHead, screen + kRules + 20, screen + kRules, 0u);
            const uint32_t file = Load32(screen + kFile);
            Barrier();
            Call(ctx, base, rules_kind_to_stored_kind, kind);
            last = Call(ctx, base, stored_file_open_for_writing, controller, file, 0u, screen + kHead, kHeadBytes, screen + kResult, screen + kSize);
            Store32(screen + kWork, last);
        }
    }
    if (Load32(screen + kWork) == kNone)
        return last;
    // It runs: tell the player that the rules are being stored
    Store32(screen + kUser, controller);
    Store32(screen + kDoes, kStores);
    return Call(ctx, base, rule_page_show_storing, screen, controller);
})

// Opens the keyboard for the name under which changed rules shall be stored. It begins with a name that is still free.
//   In:  r3 screen: the page {.., +6792 the rules, .., +6812 their name, .., +8220 what it does, .., +9188 the user, +9192 the page with
//          the keyboard, .., +12336 a copy of how the game was set up}
//        r4 controller: who writes
//   Out: r3 = nothing of use
H3_REPLACE_INT(824D6208, rule_page_begin_new_name, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4224);
    // Places of the page
    constexpr uint32_t kRules = 6792, kOldName = 6812, kWhatItDoes = 8220, kUser = 9188, kKeyboard = 9192, kSetup = 12336;
    constexpr uint32_t kSave = 0x73617665;  // the letters "save"
    constexpr uint32_t kSetupBytes = 58648, kNameLetters = 16, kStoresNewName = 2;
    if (Load32(screen + kWhatItDoes) != 0)
        return screen;
    // Only one keyboard can be open at a time
    uint32_t leftover = screen;
    if (Load32(screen + kKeyboard) == 0)
    {
        leftover = Call(ctx, base, keyboard_task_begin, kSourceFile, 0u, kNone, 0u, 0u, 0u, 256u);
        Store32(screen + kKeyboard, leftover);
    }
    // +6 is how far the keyboard is. 1 to 3: the user is writing already
    const uint32_t opened = Load32(screen + kKeyboard);
    if (opened == 0 || (Short(opened + 6) >= 1 && Short(opened + 6) <= 3))
        return leftover;
    // Keep how the game was set up, for the case that the user goes back
    Call(ctx, base, memory_copy, screen + kSetup, Call(ctx, base, game_state_get_for_reading) + 32, kSetupBytes);
    // A name such as "... 2": for that the old name and the player are filled into a text
    const uint32_t kind = Load32(screen + kRules), player = SignedShort(kUserPlayer + controller * 2512);
    const uint32_t fillIns = frame.Address(0), name = frame.Address(32), title = frame.Address(64), description = frame.Address(2112);
    Store16(title, 0);
    Store16(description, 0);
    Store32(fillIns, player);
    Store32(fillIns + 4, 0);
    Store32(fillIns + 8, screen + kOldName);
    Store32(fillIns + 12, 0);
    Store32(fillIns + 16, kNone);
    Call(ctx, base, save_texts_set, fillIns);
    const bool hasText = True(Call(ctx, base, menu_get_text, player, kSave, saves::kDefaultGameVariantSaveNameFormat, name, kNameLetters));
    if (hasText)
        Call(ctx, base, stored_file_make_name_free, controller, Call(ctx, base, rules_kind_to_stored_kind, kind), name, kNameLetters);
    Call(ctx, base, save_texts_clear);
    // Without such a text it begins with the old name
    if (!hasText)
        h3::native::menu_pages::CopyText(name, screen + kOldName, kNameLetters);
    // The title and the description that stand above the keyboard
    CallMethod(ctx, base, screen, 124, menu::kSaveGameSettingsName, title);
    CallMethod(ctx, base, screen, 124, menu::kSaveGameSettingsDescription, description);
    // {.., +8 who writes, +12 bits, .., +1680 how many letters}. The page's place for it is read again each time, as the original does
    const auto Keyboard = [&] { return Load32(screen + kKeyboard); };
    Store32(Keyboard() + 8, controller);
    Call(ctx, base, keyboard_task_set_text, Keyboard(), name);
    Call(ctx, base, keyboard_task_set_title, Keyboard(), title);
    Call(ctx, base, keyboard_task_set_description, Keyboard(), description);
    Store32(Keyboard() + 1680, kNameLetters);
    Store32(Keyboard() + 12, 0x4001);
    const uint32_t isOpen = Call(ctx, base, shared_places_add, Keyboard());
    if (!True(isOpen))
        return CallMethod(ctx, base, Keyboard(), 28);
    // From now on rule_page_continue_new_name does the rest
    Store32(screen + kUser, controller);
    Store32(screen + kWhatItDoes, kStoresNewName);
    return isOpen;
})

// Moves the bar on the page that searches for a game: it shows how much of the time is over.
//   In:  r3 screen: the page {.., +6792 how far the search is, .., +6912 how much is over, +6916 of how much, .., +23336 the part}
//        r4 passed: the time since the last call
//   Out: r3 = nothing of use
H3_REPLACE_INT(824DB0D0, search_page_update_bar, {
    const uint32_t screen = ctx.r3.u32, passed = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t bar = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kProgress);
    if (bar == 0)
        return 0;
    const uint32_t step = Load32(screen + 6792);
    if (step == 0)
        return bar;
    // Only in this step the length is known. The bar is an animation that stands still at the right place
    if (step == 2)
    {
        const uint32_t all = Load32(screen + 6916);
        uint32_t done = Load32(screen + 6912);
        uint32_t allNow = all;
        // Never divide by 0: "0 of 1" then
        if (all == 0)
        {
            done = 0;
            allNow = 1;
        }
        const double animationEnd = Real(kAnimationEnd);
        const double one = Real(kOne);
        const double doneAsNumber = double(int32_t(done));
        const double doneRounded = Single(doneAsNumber);
        const double allAsNumber = double(int32_t(allNow));
        const double allRounded = Single(allAsNumber);
        const double part = Single(doneRounded / allRounded);
        StoreFloat(screen + 23336, part);
        // The animation is set to the place where it was one step ago, because the menu adds the passed time itself
        Call(ctx, base, widget_start_animation, bar, 30u,
            uint32_t(ppc::Fctidz(-Single(Single(one - part) * animationEnd - Single(double(passed))))), 1u);
        return Call(ctx, base, widget_set_visible, bar, 1u);
    }
    return Call(ctx, base, widget_set_visible, bar, 0u);
})

// Fills in the name of the day of the week, for texts in the menus with "<day_of_week".
//   In:  r4 target: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 if there is no text
H3_REPLACE_INT(824E3BC8, today_get_day_of_week_text, {
    const uint32_t target = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2144);
    Call(ctx, base, time_get_seconds, 0u);
    const uint64_t now = ctx.r3.u64;
    Store64(frame.Address(0), now);
    // The library makes a date of the seconds: {seconds, minutes, hours, +12 day, +16 month from 0, +20 year from 1900, +24 day of the week}
    const uint32_t hasFailed = Call(ctx, base, localtime64_s, frame.Address(16), frame.Address(0));
    if (hasFailed != 0)
        return 0;
    const uint32_t day = Load32(frame.Address(40));
    // 0 is Sunday; the texts begin with Monday
    if (day > 6)
        return 0;
    const uint32_t name = day == 0 ? names::kSunday : names::kMonday + day - 1;
    // Copy as much of it as fits
    Store16(frame.Address(64), 0);
    const uint32_t hasText = Call(ctx, base, string_id_get_text, name, frame.Address(64));
    if (!True(hasText))
        return 0;
    const uint32_t room = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, target, frame.Address(64), room);
    return 1;
})

// Fills in the day of the month, for texts in the menus with "<day". There is a text for each of the 31 days, because some languages
// write more than the number.
//   In:  r4 target: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 if there is no text
H3_REPLACE_INT(824E3CB8, today_get_day_text, {
    const uint32_t target = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2144);
    Call(ctx, base, time_get_seconds, 0u);
    const uint64_t now = ctx.r3.u64;
    Store64(frame.Address(0), now);
    // The library makes a date of the seconds: {seconds, minutes, hours, +12 day, +16 month from 0, +20 year from 1900, +24 day of the week}
    const uint32_t hasFailed = Call(ctx, base, localtime64_s, frame.Address(16), frame.Address(0));
    if (hasFailed != 0)
        return 0;
    const uint32_t day = Load32(frame.Address(28));
    const uint32_t dayFrom0 = day - 1;
    // The names of these texts have numbers one after the other
    if (dayFrom0 > 30)
        return 0;
    const uint32_t name = names::kNumber1 + dayFrom0;
    // Copy as much of it as fits
    Store16(frame.Address(64), 0);
    const uint32_t hasText = Call(ctx, base, string_id_get_text, name, frame.Address(64));
    if (!True(hasText))
        return 0;
    const uint32_t room = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, target, frame.Address(64), room);
    return 1;
})

// Fills in the name of the month, for texts in the menus with "<month_name".
//   In:  r4 target: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 if there is no text
H3_REPLACE_INT(824E3ED0, today_get_month_name, {
    const uint32_t target = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2144);
    Call(ctx, base, time_get_seconds, 0u);
    const uint64_t now = ctx.r3.u64;
    Store64(frame.Address(0), now);
    // The library makes a date of the seconds: {seconds, minutes, hours, +12 day, +16 month from 0, +20 year from 1900, +24 day of the week}
    const uint32_t hasFailed = Call(ctx, base, localtime64_s, frame.Address(16), frame.Address(0));
    if (hasFailed != 0)
        return 0;
    const uint32_t month = Load32(frame.Address(32));
    // 0 is January
    if (month > 11)
        return 0;
    const uint32_t name = names::kJanuary + month;
    // Copy as much of it as fits
    Store16(frame.Address(64), 0);
    const uint32_t hasText = Call(ctx, base, string_id_get_text, name, frame.Address(64));
    if (!True(hasText))
        return 0;
    const uint32_t room = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, target, frame.Address(64), room);
    return 1;
})

// Fills in the number of the month, for texts in the menus with "<month".
//   In:  r4 target: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 if there is no text
H3_REPLACE_INT(824E4000, today_get_month_text, {
    const uint32_t target = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2144);
    Call(ctx, base, time_get_seconds, 0u);
    const uint64_t now = ctx.r3.u64;
    Store64(frame.Address(0), now);
    // The library makes a date of the seconds: {seconds, minutes, hours, +12 day, +16 month from 0, +20 year from 1900, +24 day of the week}
    const uint32_t hasFailed = Call(ctx, base, localtime64_s, frame.Address(16), frame.Address(0));
    if (hasFailed != 0)
        return 0;
    const uint32_t month = Load32(frame.Address(32));
    // 0 is January. The texts are the same as for the first 12 days
    if (month > 11)
        return 0;
    const uint32_t name = names::kNumber1 + month;
    // Copy as much of it as fits
    Store16(frame.Address(64), 0);
    const uint32_t hasText = Call(ctx, base, string_id_get_text, name, frame.Address(64));
    if (!True(hasText))
        return 0;
    const uint32_t room = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, target, frame.Address(64), room);
    return 1;
})

// Fills in the year, for texts in the menus with "<year".
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is a text now
H3_REPLACE_INT(824E4130, today_get_year_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, time_get_seconds, 0u);
    const uint64_t now = ctx.r3.u64;
    Store64(frame.Address(32), now);
    // The library makes a date of the seconds; +20 in it is the year, counted from 1900
    const uint32_t hasFailed = Call(ctx, base, localtime64_s, frame.Address(48), frame.Address(32));
    if (hasFailed == 0)
    {
        Call(ctx, base, wide_text_print, text, size, kNumberForm, Load32(frame.Address(68)) + 1900);
        // Did a text come out of it?
        return (uint32_t(Load16(text)) != 0 ? 1u : 0u);
    }
    return 0;
})

// Fills in the time with seconds, for texts in the menus with "<time_hms".
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is a text now
H3_REPLACE_INT(824E41A8, now_get_time_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, time_get_seconds, 0u);
    const uint64_t now = ctx.r3.u64;
    Store64(frame.Address(48), now);
    // The library makes a date of the seconds: {seconds, +4 minutes, +8 hours, ..}
    const uint32_t hasFailed = Call(ctx, base, localtime64_s, frame.Address(64), frame.Address(48));
    if (hasFailed == 0)
    {
        Call(ctx, base, wide_text_print, text, size, kHoursMinutesSeconds, Load32(frame.Address(72)), Load32(frame.Address(68)),
            Load32(frame.Address(64)));
        // Did a text come out of it?
        return (uint32_t(Load16(text)) != 0 ? 1u : 0u);
    }
    return 0;
})

// Fills in the time without seconds, for texts in the menus with "<time_hm".
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is a text now
H3_REPLACE_INT(824E4228, now_get_short_time_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, time_get_seconds, 0u);
    const uint64_t now = ctx.r3.u64;
    Store64(frame.Address(48), now);
    // The library makes a date of the seconds: {seconds, +4 minutes, +8 hours, ..}
    const uint32_t hasFailed = Call(ctx, base, localtime64_s, frame.Address(64), frame.Address(48));
    if (hasFailed == 0)
    {
        Call(ctx, base, wide_text_print, text, size, kHoursMinutes, Load32(frame.Address(72)), Load32(frame.Address(68)));
        // Did a text come out of it?
        return (uint32_t(Load16(text)) != 0 ? 1u : 0u);
    }
    return 0;
})

// Places the figure of the player in the menu: with the looks of its user, turned as on the page before.
//   In:  r3 figure: the figure {.., +408 how it is turned, in degrees, +412 how near the camera is}
//   Out: r3 = 1
H3_REPLACE_INT(824E7EF8, player_figure_place, {
    const uint32_t figure = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const double nothing = Real(kZero);
    Call(ctx, base, menu_forget_places, figure);
    Call(ctx, base, player_figure_show_user, figure);
    // The page on which the figure stands
    const uint32_t page = Call(ctx, base, widget_find_own_screen, figure);
    double nearness = nothing;
    double turn = nothing;
    // The page keeps both, so that the figure doesn't jump when another page opens
    if (page != 0)
    {
        const uint32_t isPage = Call(ctx, base, screen_is_main_page, page);
        if (True(isPage))
        {
            nearness = Real(page + 6908);
            turn = Real(page + 6912);
        }
    }
    StoreFloat(figure + 412, nearness);
    StoreFloat(figure + 408, turn);
    ctx.f1.f64 = nothing;
    ctx.f2.f64 = nothing;
    return Call(ctx, base, player_figure_move, figure);
})

// Turns the figure of the player, and moves the camera nearer or away.
//   In:  r3 figure: the figure {.., +408 how it is turned, in degrees, +412 how near the camera is}
//        f1 turnBy: by how many degrees
//        f2 moveBy: how far the stick is moved for the nearness
//   Out: r3 = 1
H3_REPLACE_INT(824E82B0, player_figure_move, {
    const uint32_t figure = ctx.r3.u32;
    const double turnBy = ctx.f1.f64, moveBy = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // The data of the menu say how fast the camera moves, and its nearest and farthest place {.., +8 nearest, +12 farthest, +16 how fast}
    const uint32_t camera = Call(ctx, base, player_figure_get_camera, figure);
    const double zero = Real(kZero), fullTurn = Real(kFullTurn), way = Single(Real(camera + 12) - Real(camera + 8));
    double turn = Single(Real(figure + 408) + turnBy), nearness = Single(Real(figure + 412) + Single(Real(camera + 16) * moveBy));
    // Keep the angle between 0 and 360 degrees
    while (turn > fullTurn)
        turn = Single(turn - fullTurn);
    while (turn < zero)
        turn = Single(turn + fullTurn);
    StoreFloat(figure + 408, turn);
    // And the nearness between 0 and what the camera allows
    // (Written like this so that a number that isn't one takes the same way as in the original)
    if (!(nearness > zero))
        nearness = zero;
    if (!(nearness < way))
        nearness = way;
    StoreFloat(figure + 412, nearness);
    // The page remembers both for the next one
    const uint32_t page = Call(ctx, base, widget_find_own_screen, figure);
    if (page != 0 && True(Call(ctx, base, screen_is_main_page, page)))
    {
        constexpr uint32_t kNearness = 6908, kTurn = 6912;
        StoreFloat(page + kNearness, Real(figure + 412));
        StoreFloat(page + kTurn, Real(figure + 408));
    }
    return 1;
})

// Describes for the drawing how the figure of the player is seen: from where, in which direction, and in which colours.
//   In:  r3 figure: the figure {.., +372 which figure it is (30 bytes), .., +404 its looks, +408 how it is turned, in degrees, +412 how
//          near the camera is}
//        r4 drawing: where to describe it {.., +44 the object, +48 which figure, .., +80 the place of the camera, +92 what is up, +104
//          the direction, +116 how wide it sees, +120 the colour}
//        r5 area: to r9: only handed on
//   Out: r3 = nothing of use
H3_REPLACE_INT(824E83D8, player_figure_describe_drawing, {
    const uint32_t figure = ctx.r3.u32, drawing = ctx.r4.u32, area = ctx.r5.u32, color = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    constexpr uint32_t kUp = 0x8203AAE4, kUsualViewAngle = 0x82761454;
    constexpr uint32_t kMainMenu = 3, kGetColor = 52;  // a kind of game; a function of the figure
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    Call(ctx, base, widget_describe_drawing, figure, drawing, area, color, fifth, sixth, seventh);
    const bool isInMainMenu = Load32(TlsSlot(ctx, kGame) + 16) == kMainMenu;
    const uint32_t whichFigure = figure + 372, object = Call(ctx, base, menu_find_player_figure, whichFigure);
    if (object == kNone)
        return object;

    // How near is the camera, as a part of the whole way? The page's data {.., +4 how wide it sees, in degrees, +8 nearest, +12 farthest, .., +20
    // lowest,
    // +24 highest, .., +36 and +48 curves for the distance and the height, or 0}
    const uint32_t camera = Call(ctx, base, player_figure_get_camera, figure);
    const double zero = Real(kZero), nearest = Real(camera + 8), range = Single(Real(camera + 12) - nearest);
    const double lowest = Real(camera + 20), highest = Real(camera + 24);
    const double part = std::fabs(range) > Real(kSmallest) ? Single(Real(figure + 412) / range) : zero;
    const auto OnCurve = [&](uint32_t curve) {
        if (curve == 0)
            return part;
        ctx.f1.f64 = part;
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, function_evaluate, curve);
        return ctx.f1.f64;
    };
    const double distancePart = OnCurve(Load32(camera + 36)), heightPart = OnCurve(Load32(camera + 48));
    // The distance, never below 0.01
    const double wanted = Single(distancePart * range + nearest), least = Real(kNearest), distance = wanted > least ? wanted : least;
    const double height = Single(heightPart * Single(highest - lowest) + lowest);

    // Turn the figure. The physics must not answer to this move, so it is locked meanwhile
    const uint32_t place = frame.Address(0), forward = frame.Address(16);
    Copy(place, Data(ctx, object) + 32, 12);
    Call(ctx, base, object_get_orientation, object, forward, 0u);
    const double angle = Single(Real(figure + 408) * Real(kDegreesToRadians));
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    StoreFloat(forward, -Single(sine * zero - cosine));
    StoreFloat(forward + 4, Single(cosine * zero + sine));
    StoreFloat(forward + 8, zero);
    Call(ctx, base, vector3d_normalize_in_place, forward);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    Call(ctx, base, object_move_and_tell, object, 0u, forward, kUp, 0u, 0u);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);

    // The camera stands in front of it (along x) and looks at it. The direction is made 1 long
    const uint32_t eye = frame.Address(16), direction = frame.Address(0);
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8), aside = Single(distance * zero);
    const double eyeX = Single(x + distance), eyeY = Single(y + aside), eyeZ = Single(z + aside);
    StoreFloat(eye, eyeX);
    StoreFloat(eye + 4, eyeY);
    StoreFloat(direction, Single(x - eyeX));
    StoreFloat(direction + 4, Single(y - eyeY));
    StoreFloat(direction + 8, Single(z - eyeZ));
    Call(ctx, base, vector3d_normalize_in_place, direction);
    // Its height goes from the feet to the face as it gets nearer
    StoreFloat(eye + 8, Single(eyeZ + height));

    // Note all this for the drawing
    Store32(drawing + 44, object);
    CopyBytes(drawing + 48, whichFigure, 30);
    Copy(drawing + 80, eye, 12);
    Copy(drawing + 92, kUp, 12);
    Copy(drawing + 104, direction, 12);
    const double viewAngle = Real(camera + 4);
    StoreFloat(drawing + 116, viewAngle == zero ? Real(kUsualViewAngle) : Single(viewAngle * Real(kDegreesToRadians)));
    // The colour, which fades with the page
    Store32(drawing + 120, Call(ctx, base, real_argb_color_to_pixel32, CallMethod(ctx, base, figure, kGetColor, frame.Address(32))));
    // In the main menu the armor gets the user's three colours
    if (isInMainMenu)
    {
        const uint32_t colors = frame.Address(48);
        Call(ctx, base, object_get_change_colors, Load32(figure + 404), 0u, figure + 373, colors);
        for (uint32_t i = 0; i < 3; ++i)
        {
            if (Load8(ObjectEntry(ctx, object) + 3) == 0)
                Call(ctx, base, object_set_change_color, object, i, colors + i * 12);
        }
    }
    // Load the pictures that this camera needs
    ctx.f1.f64 = Single(Real(drawing + 116) * Real(kRadiansToDegrees));
    return Call(ctx, base, texture_camera_set_view, 1u, drawing + 80, drawing + 104, drawing + 92);
})

// Finds out for a line of the player list to which group and account the player belongs, and whether it is the first user here.
//   In:  r3 line: the line {.., +4 which player, .., +308 the group, +312 the account, .., +328 the team of the first user here, .., +344
//          (byte) 1 if the player is this user, +345 (byte) 1 if there are teams}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824EA078, player_line_update_relations, {
    const uint32_t line = ctx.r3.u32;
    constexpr uint32_t kPlayerBytes = 312;
    GuestFrame frame(ctx, base, 80);
    const uint32_t firstHere = Call(ctx, base, session_find_first_player_here), player = Load32(line + 4);
    // Asks the session for its list: which players are there, one bit each, and what it knows about each. The ninth and the tenth argument say
    // where the two answers go
    const auto GetPlayers = [&](uint32_t bitsAt, uint32_t playersAt) {
        Store32(frame.Address(4), bitsAt);
        Store32(frame.Address(12), playersAt);
    };
    const auto HasList = [&] { return True(Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u)); };
    const uint32_t one = frame.Address(16), two = frame.Address(20);
    GetPlayers(two, one);
    const uint32_t number = player & 0xFFFF;
    Store32(line + 308,
        HasList() && (Load32(two) & ShiftBit(number)) != 0 ? Load32(Load32(one) + number * kPlayerBytes + 12) : kNone);
    // The same again for the account
    GetPlayers(one, two);
    Store32(one, 0);
    Store32(two, 0);
    Store32(line + 312, HasList() && (Load32(one) & ShiftBit(player)) != 0 ? Load32(Load32(two) + player * kPlayerBytes + 20) : kNone);
    // The user of this console, to compare with
    Store8(line + 344, 0);
    Store32(line + 328, kNone);
    if (firstHere != kNone)
    {
        const uint32_t own = Call(ctx, base, squad_player_get, firstHere);
        Store32(line + 328, own != 0 ? Load32(own + 232) : kNone);
        Store8(line + 344, firstHere == player ? 1 : 0);
    }
    const uint32_t hasTeams = Call(ctx, base, session_has_teams);
    Store8(line + 345, hasTeams);
    return hasTeams;
})

// Begins a list of rules of one kind: first those that are built into the game, or, without a kind, a search for all stored ones.
//   In:  r3 list: the list {.., +4 for whom, .., +268 which kind of rules, +272 the entries, 688 bytes each, .., +104160 how many,
//          +104164 the user, .., +104176 the search}
//        r4 owner: for whom
//        r5 kind: which kind of rules, or 0
//        r6 user: the user whose files are searched
//   Out: r3 = 1
H3_REPLACE_INT(824ED7D0, rules_file_list_begin, {
    const uint32_t list = ctx.r3.u32, owner = ctx.r4.u32, kind = ctx.r5.u32, user = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2048);
    constexpr uint32_t kAllKinds = 15, kEntrySize = 688, kDescriptionLetters = 128;
    constexpr int32_t kMostEntries = 151;
    const uint32_t entries = list + 272, countAt = list + 104160;
    Store32(list + 4, owner);
    Store32(list + 268, kind);
    Store32(list + 104164, user);
    if (kind == 0)
    {
        // No kind: look for the stored files of all kinds, in the background
        Call(ctx, base, stored_file_search_begin, list + 104176, kAllKinds);
        return 1;
    }
    // The rules of the game itself: name and description of each
    if (Call(ctx, base, multiplayer_globals_get_game_engine_settings) == 0)
        return 1;
    const uint32_t builtInCount = Call(ctx, base, built_in_rules_count, kind);
    for (uint32_t i = 0; int32_t(i) < int32_t(builtInCount); ++i)
    {
        const uint32_t name = frame.Address(16), description = frame.Address(752), head = frame.Address(112), longHead = frame.Address(368);
        Store16(name, 0);
        Store16(description, 0);
        if (!True(Call(ctx, base, built_in_rules_get_texts, kind, i, name, description)) || int32_t(Load32(countAt)) >= kMostEntries)
            continue;
        // Make a head as if it were a stored file, with the description in the user's language
        Call(ctx, base, saved_file_make_head, head, kNone, Call(ctx, base, rules_kind_to_stored_kind, kind), name, kNoText, 0u, 0u);
        Store32(head + 228, kind);
        Call(ctx, base, stored_head_make_long, longHead, head);
        h3::native::menu_pages::CopyText(longHead + 40, description, kDescriptionLetters);
        // Add an entry. (The ninth argument, 0, goes on the stack)
        const uint32_t number = Load32(countAt);
        Store32(countAt, number + 1);
        Store8(frame.Address(4) + 3, 0);
        const uint32_t entry = Call(ctx, base, rules_file_entry_make, frame.Address(1264), longHead, 0u, user, 0u, i, i, 0u);
        Call(ctx, base, game_file_copy, entries + number * kEntrySize, entry);
    }
    return 1;
})

// Fills the number of players into a text of the lobby.
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 without a lobby
H3_REPLACE_INT(824F3118, lobby_get_player_count_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // Without a lobby there is no number to show
    const uint32_t isInSession = Call(ctx, base, session_is_active);
    if (!True(isInSession))
        return 0;
    const uint32_t playerCount = Call(ctx, base, session_get_player_count);
    Call(ctx, base, wide_text_print, text, size, kNumberForm, playerCount);
    return 1;
})

// Fills into a text of the lobby how many players may come.
//   In:  r4 text: where to put it
//        r5 size: how many letters fit
//   Out: r3 = 1, or 0 without a lobby
H3_REPLACE_INT(824F3178, lobby_get_player_limit_text, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // Without a lobby there is no number to show
    const uint32_t isInSession = Call(ctx, base, session_is_active);
    if (!True(isInSession))
        return 0;
    const uint32_t playerLimit = Call(ctx, base, session_get_player_limit);
    Call(ctx, base, wide_text_print, text, size, kNumberForm, playerLimit);
    return 1;
})

// Finds out which value a setting of the rules has now, and the entry for this value in the menu, with its text.
//   In:  r3 the rules
//        r4 setting: which setting
//        r5 pageName: the name of the page with its values
//        r6 entry: where to put the entry {+0 1 if it is the standard, +1 the kind: 0 a number, 1 a name, +4 the number, +8 the name,
//          +12 the text, +16 the help}
//        r7 numberAt: where to put which one of the page's values it is, or -1
//        r8 pageAt: 0, or where to put the page
//   Out: r3 = 1 if the rules have this setting
H3_REPLACE_INT(824F4260, rules_get_value_entry, {
    const uint32_t rules = ctx.r3.u32, setting = ctx.r4.u32, pageName = ctx.r5.u32, entry = ctx.r6.u32, numberAt = ctx.r7.u32, pageAt = ctx.r8.u32;
    constexpr int32_t kNumber = 0, kName = 1;  // kinds of values
    GuestFrame frame(ctx, base, 64);
    // Nothing is known at first: the text says "undefined option"
    Store16(numberAt, kNone);
    Store8(entry, 0);
    Store8(entry + 1, Call(ctx, base, setting_get_value_kind, setting));
    Store32(entry + 4, 0);
    Store32(entry + 8, kNone);
    Store32(entry + 12, menu::kUndefinedOption);
    Store32(entry + 16, menu::kUndefinedOption);
    if (pageAt != 0)
        Store32(pageAt, 0);
    // Ask the rules
    const auto Kind = [&] { return Byte(entry + 1); };
    uint32_t hasValue = 0;
    if (Kind() == kNumber)
        hasValue = Call(ctx, base, rules_get_setting_value, rules, setting, 0u, entry + 4);
    else if (Kind() == kName)
    {
        // A name is its own text, as long as the page has no better one
        hasValue = Call(ctx, base, rules_get_setting_value, rules, setting, 1u, entry + 8);
        if (True(hasValue))
            Store32(entry + 12, Load32(entry + 8));
    }
    if (!True(hasValue))
        return hasValue;
    // Look for this value on the page that shows all values of the setting {.., +12 how many, +16 the values}
    const uint32_t pages = Call(ctx, base, rules_menu_get_definition), page = pages != 0 ? Call(ctx, base, rules_menu_find_setting, pages, pageName)
        : 0;
    if (page == 0)
        return hasValue;
    for (int32_t i = 0; i < int32_t(Load32(page + 12)); ++i)
    {
        // {1 = the standard, +4 the number, +8 the name, +12 the text, +16 the help}
        const uint32_t value = Load32(page + 16) + uint32_t(i) * 20;
        const bool isIt = Kind() == kNumber ? Load32(entry + 4) == Load32(value + 4) :
                                              Kind() == kName && Load32(entry + 8) == Load32(value + 8);
        if (!isIt)
            continue;
        Store16(numberAt, uint32_t(i));
        Store8(entry, Load8(value));
        Copy(entry + 12, value + 12, 8);
        break;
    }
    if (pageAt != 0)
        Store32(pageAt, page);
    return hasValue;
})
