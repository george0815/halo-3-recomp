// Functions for the menus: opening a screen, the pause menu and its pages, the scoreboard, a player's record and the files on the
// internet, and the texts about what the lobby has chosen.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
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

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820844F0, active_session_find);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208B790, network_game_get_number);
H3_GAME_FUNCTION(82098258, simulation_is_not_in_step);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(82187780, crt_wide_print);
H3_GAME_FUNCTION(8218E8C0, lock_37_take);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BF0A8, country_from_console_long);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821C2AC0, game_rules_are_same);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821D0C48, map_variant_is_the_same_after_storing);
H3_GAME_FUNCTION(821E11F0, film_request_speed);
H3_GAME_FUNCTION(821E5768, multiplayer_level_get_first);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E9240, stored_kind_get_group);
H3_GAME_FUNCTION(821E9350, stored_file_get_number_for_text);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278088, teams_get_with_lives);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(823B5238, active_session_get_film);
H3_GAME_FUNCTION(823B52F8, active_session_get_map_variant);
H3_GAME_FUNCTION(823BB7C0, file_request_cancel);
H3_GAME_FUNCTION(823C0408, network_player_set_mute);
H3_GAME_FUNCTION(823C04B0, network_user_has_mark);
H3_GAME_FUNCTION(82411088, player_card_fill);
H3_GAME_FUNCTION(8246BD20, session_find_local_player);
H3_GAME_FUNCTION(8246C170, squad_player_is_at_host);
H3_GAME_FUNCTION(8246C890, lobby_player_get_account);
H3_GAME_FUNCTION(8246D740, lobby_get_difficulty);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(8246DED8, session_find_player_who_stays);
H3_GAME_FUNCTION(8246F9B8, user_describe);
H3_GAME_FUNCTION(824795F8, session_kind_get);
H3_GAME_FUNCTION(8247F640, user_interface_find_screen);
H3_GAME_FUNCTION(8247FB10, screen_new);
H3_GAME_FUNCTION(824818D0, menu_name_is_known);
H3_GAME_FUNCTION(82481E40, menu_screens_add);
H3_GAME_FUNCTION(82482250, menus_remove);
H3_GAME_FUNCTION(82483130, menu_event_construct_button);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485008, menu_screen_new);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485EE8, screen_finish_loading);
H3_GAME_FUNCTION(82486030, window_dispose_finished);
H3_GAME_FUNCTION(824860A0, screen_handle_event);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BBC0, widget_add_child);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248F6C8, roster_screen_set_kind);
H3_GAME_FUNCTION(82490910, screen_move_part);
H3_GAME_FUNCTION(824926A8, picture_file_get_name);
H3_GAME_FUNCTION(824927D8, picture_widget_choose_file);
H3_GAME_FUNCTION(82492858, picture_widget_show_line);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(82498698, pause_menu_go_to_page);
H3_GAME_FUNCTION(82498880, pause_menu_open_page);
H3_GAME_FUNCTION(824989E8, pause_menu_go_back);
H3_GAME_FUNCTION(82498DA0, pause_menu_open_2);
H3_GAME_FUNCTION(824AC028, forge_page_finish_storing);
H3_GAME_FUNCTION(824AC1E0, forge_page_continue_storing);
H3_GAME_FUNCTION(824AEA40, screen_get_account);
H3_GAME_FUNCTION(824AEC80, record_page_open);
H3_GAME_FUNCTION(824AF090, record_page_update);
H3_GAME_FUNCTION(824B09E0, user_has_online_account);
H3_GAME_FUNCTION(824B0B68, online_file_page_take_answer);
H3_GAME_FUNCTION(824B0DA0, online_file_page_update_lines);
H3_GAME_FUNCTION(824B1278, shared_files_page_count_space);
H3_GAME_FUNCTION(824B1508, online_file_page_update_help);
H3_GAME_FUNCTION(824B18E0, online_file_page_is_own);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E8828, main_page_update);
H3_GAME_FUNCTION(824E8ED8, screen_is_main_page);
H3_GAME_FUNCTION(824EB608, difficulty_get_texts);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using namespace h3::native::menu_pages;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kConsoleSettings = 0x82024684;  // the numbers of the settings that the console keeps for each account
    constexpr uint32_t kMessageFunctions = 0x8204E480;  // the functions of a message for the menus
    constexpr uint32_t kPlainScreenFunctions = 0x8204E710;  // the functions of a screen that has no code of its own
    constexpr uint32_t kButtonName = 0x8205118C;  // "<bnet-pro-button"
    constexpr uint32_t kMessageName = 0x820511B0;  // "<bnet-pro-message"
    constexpr uint32_t kNextExperienceName = 0x820512A4;  // "<next-rank-experience"
    constexpr uint32_t kNextSkillName = 0x820512D0;  // "<next-rank-skill"
    constexpr uint32_t kUsedRoomName = 0x82051448;  // "<quota-used"
    constexpr uint32_t kAllRoomName = 0x82051460;  // "<quota-total"
    constexpr uint32_t kFreeRoomName = 0x8205147C;  // "<quota-remaining"
    constexpr uint32_t kProgressName = 0x820514A0;  // "<current-progress"
    constexpr uint32_t kHelpName = 0x820514C4;  // "<bnet-pro-help"
    constexpr uint32_t kOnlineFileVersions = 0x8315BA3C;  // how often each user's list has changed
}

// How the lobby counts points in the campaign.
//   In:  nothing
//   Out: r3 = 0 for no points, 1 each player alone, 2 all together; 0 too if there is no lobby
// (name unconfirmed)
H3_REPLACE_INT(8246D968, lobby_get_scoring, {
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t hasSession = Call(ctx, base, active_session_find, frame.Address(0));
    if (!True(hasSession))
        return 0;
    const uint32_t session = Load32(frame.Address(0));
    // Only a session that stands knows it, and only if somebody has chosen it (bit 0)
    const uint32_t state = Load32(session + 424440);
    const uint32_t isOpen = state < 4 || state >= 10 ? 0u : 1u;
    if (True(isOpen) && (Load32(session + 31260) & 1) != 0)
    {
        const uint32_t scoring = (Load32(session + 31260) & 1) != 0 ? session + 0x7A20 : 0;
        return SignedShort(scoring);
    }
    return 0;
})

// At which place of a level the lobby will start the campaign.
//   In:  nothing
//   Out: r3 = the number of the start place, 0 = the beginning of the level
H3_REPLACE_INT(8246DA20, lobby_get_start_place, {
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t hasSession = Call(ctx, base, active_session_find, frame.Address(0));
    if (!True(hasSession))
        return 0;
    const uint32_t session = Load32(frame.Address(0));
    // Only a session that stands knows it, and only if somebody has chosen it (bit 0)
    const uint32_t state = Load32(session + 424440);
    const uint32_t isOpen = state < 4 || state >= 10 ? 0u : 1u;
    if (True(isOpen) && (Load32(session + 31308) & 1) != 0)
    {
        const uint32_t startPlace = (Load32(session + 31308) & 1) != 0 ? session + 0x7A50 : 0;
        return uint32_t(Load16(startPlace));
    }
    return 0;
})

// Finds a player of the lobby.
//   In:  r3 player: the player's own number, 8 bytes
//   Out: r3 = the place of this player in the lobby, or kNone
H3_REPLACE_INT(8246DB58, lobby_find_player, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t isReady = Call(ctx, base, squad_session_is_ready, frame.Address(0));
    if (True(isReady))
        return Call(ctx, base, session_find_player_who_stays, player, Load32(frame.Address(0)));
    return kNone;
})

// Opens the screen that a message asks for. If the window has this screen already, the old one is closed first.
//   In:  r4 controller: who may use it: a controller, or 4 and more for all of them
//        r6 message: the message {+0 its functions, .., +12 which screen, .., +24 how it comes in, +28 (1 byte), +32, +36, +40, +44
//          which line shall be lit, +48 the screen it belongs to, +52 where in the list, +56 1 if a plain screen gets the message, too}
//        r7 window: in which of the five windows
//   Out: r3 = the screen, or 0
H3_REPLACE_INT(8247F6D8, menus_open_screen, {
    const uint32_t controller = ctx.r4.u32, message = ctx.r6.u32, window = ctx.r7.u32;
    constexpr uint32_t kLockOfMenus = 37, kScreensInWindow = 10, kControllers = 4, kPlainScreenSize = 6792;
    constexpr uint32_t kIsClosing = 188, kClose = 192;  // functions of a screen
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t lock = frame.Address(0), countAt = kMenuScreenCounts + window * 4;
    // Take the lock of the menus, unless this thread has it already
    const auto TakeMenus = [&] {
        Store8(lock, 0);
        if (TlsSlot(ctx, tls::kFontCache) != 0)
            return;
        Call(ctx, base, lock_take, kLockOfMenus);
        Store8(lock, 1);
        Store32(tls::kFontCache + Load32(ctx.r13.u32), kLettersInPicture);
    };

    // Menus can only open after the game has begun
    TakeMenus();
    const bool isReady = Load32(kMenus) != 0 && True(Call(ctx, base, game_in_progress));
    Call(ctx, base, font_lock_release, lock);
    if (!isReady)
        return 0;

    // Is this screen open in the window? Look from the newest to the oldest. The first one that is found closes with its own movement, all others are
    // taken away at once
    Call(ctx, base, lock_37_take, lock);
    const uint32_t screensOpen = Load32(countAt);
    Barrier();
    bool isFirst = true;
    for (int32_t i = int32_t(screensOpen) - 1; i >= 0; --i)
    {
        const uint32_t place = kMenuScreens + (window * kScreensInWindow + uint32_t(i)) * 4, old = Load32(place);
        if (Load32(old + 64) != Load32(message + 12))
            continue;
        if (!isFirst)
            Call(ctx, base, menus_remove, kMenus, old);
        else if (!True(CallMethod(ctx, base, old, kIsClosing, old)))
            CallMethod(ctx, base, Load32(place), kClose, 0u, Load32(message + 24));
        isFirst = false;
    }
    Call(ctx, base, font_lock_release, lock);

    // Is there room for one more?
    TakeMenus();
    const uint32_t screensNow = Load32(countAt);
    Barrier();
    const bool hasRoom = int32_t(screensNow) < int32_t(kScreensInWindow);
    Call(ctx, base, font_lock_release, lock);
    if (!hasRoom)
        return 0;

    // Many screens have code of their own. For the others a plain one is enough, if the game's data describe it
    const uint32_t name = Load32(message + 12);
    uint32_t screen = 0;
    if (True(Call(ctx, base, menu_name_is_known, name)))
        screen = Call(ctx, base, screen_new, kMenus, name);
    else if (Call(ctx, base, user_interface_find_screen, name) != kNone)
    {
        screen = Call(ctx, base, menu_memory_allocate, kPlainScreenSize);
        if (screen != 0)
        {
            Call(ctx, base, menu_screen_new, screen, name);
            Store8(screen + 6788, 1);
            Store32(screen, kPlainScreenFunctions);
        }
    }
    if (screen == 0)
        return 0;

    // The new screen gets a number, by which others can find it {.., +4 the screen}, 8 bytes each
    const uint32_t number = Call(ctx, base, datum_new, Load32(kMenus));
    Store32(Load32(Load32(kMenus) + 68) + (number & 0xFFFF) * 8 + 4, screen);
    Store32(screen + 200, number);
    // With which movement does it come in?
    constexpr uint32_t kMovements[7] = { kNone, 7, 9, 10, 11, 32, 34 };
    const uint32_t howItComes = Load32(message + 24), movement = howItComes < 7 ? kMovements[howItComes] : kNone;
    // Put it into the window's list
    Store32(screen + 64, name);
    Call(ctx, base, lock_37_take, lock);
    Call(ctx, base, menu_screens_add, kMenus, window, screen, Load32(message + 52));
    Call(ctx, base, font_lock_release, lock);

    // Who may use it: one controller, or all four; one bit for each
    constexpr uint64_t kAllControllers = 15;
    const uint32_t users = controller >= kControllers ? uint32_t(kAllControllers) : 1u << controller;
    Store64(screen + 72, (Load64(screen + 72) & ~kAllControllers) | users);
    if (Load8(screen + 6788) == 0 || Load8(message + 56) != 0)
        CallMethod(ctx, base, message, 12, screen);
    // Which line of which list shall be lit when it opens: a line with this number, or one with this value of this kind
    if (const uint32_t list = Load32(message + 32); list != kNone)
    {
        if (Load32(message + 40) == kNone)
            Store32(screen + 256, Load32(message + 36));
        else
            Copy(screen + 260, message + 40, 8);
        Store32(screen + 252, list);
    }

    // Now it loads its parts, and opens. It may belong to another screen
    CallMethod(ctx, base, screen, 8);
    CallMethod(ctx, base, screen, 12);
    Store8(screen + 249, Load8(message + 28));
    if (const uint32_t parentNumber = Load32(message + 48); parentNumber != kNone)
        if (const uint32_t parent = Call(ctx, base, datum_try_and_get, Load32(kMenus), parentNumber); parent != 0)
            Call(ctx, base, widget_add_child, Load32(parent + 4), screen);
    Call(ctx, base, screen_finish_loading, screen);
    // From now on it lives in the menus' time
    const uint32_t now = Load32(kMenuTime);
    Barrier();
    CallMethod(ctx, base, screen, 92, now);
    Call(ctx, base, window_dispose_finished, screen);
    if (movement != kNone)
        Call(ctx, base, widget_start_animation, screen, movement, kNone, 1u);
    return screen;
})

// Writes a text with numbers and other texts in it, into a place for 1024 letters of 2 bytes.
//   In:  r3 text: where to write it
//        r4 form: the text with marks such as %d, for which the further arguments are put in
//   Out: r3 = the text
H3_REPLACE_INT(82484D20, wide_text_print_1024, {
    const uint32_t text = ctx.r3.u32, form = ctx.r4.u32;
    const uint32_t others = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, crt_wide_print, text, 1023u, kNone, form, others);
    Store16(text + 2046, 0);
    return text;
})

// Can a screen use any of the buttons? A screen has a bit for each kind of event that it wants.
//   In:  r3 screen: the screen {.., +104 the events that it takes, 8 bytes}
//   Out: r3 = 1 if it takes one of the four buttons or one of the other events of this kind
// (name unconfirmed)
H3_REPLACE_INT(824868A8, screen_takes_buttons, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint64_t events = Load64(screen + 104);
    return uint64_t(uint32_t(events) & 0x80) != 0 || uint64_t(uint32_t(events) & 0x200) != 0 || uint64_t(uint32_t(events) & 0x400) != 0
        || uint64_t(uint32_t(events) & 0x800) != 0 || (events & uint64_t(1) << 32) != 0 || (events & uint64_t(1) << 34) != 0 ? 1 : 0;
})

namespace
{
    // The methods of a menu's lists, parts and screens that are used here: the place of each in its list of functions
    constexpr uint32_t kGetLineNumber = 20;                                          // of a line on the screen
    constexpr uint32_t kNextLine = 28, kLineBefore = 32, kGetNumber = 44, kGetName = 52;  // of the lines in the memory
    constexpr uint32_t kIsClosing = 188, kClose = 192;                               // of a screen

    // Hands on, in f1 and f2, how near the camera is to the figure of the player and how the figure is turned, so that it doesn't jump when
    // another page opens. Only a main page has a figure {.., +6908 how near, +6912 the angle}; without one both are 0
    void KeepFigure(PPCContext& ctx, uint8_t* base, uint32_t page)
    {
        const auto Take = [&](uint32_t at) {
            const bool hasFigure = page != 0 && True(Call(ctx, base, screen_is_main_page, page));
            return Real(hasFigure ? page + at : kZero);
        };
        const double nearness = Take(6908), turn = Take(6912);
        ctx.f1.f64 = nearness;
        ctx.f2.f64 = turn;
    }
}

// Brings the scoreboard up to date: each line gets the color of its team or player, and the help below moves up to the last line.
//   In:  r3 screen: the scoreboard
//        r4 second: handed on
//   Out: r3 = nothing of use
H3_REPLACE_INT(82490508, scoreboard_refresh_inside, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t callerStack = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 192);
    const uint32_t hasTeamAt = frame.Address(0), teamColorAt = frame.Address(4), rowTypeAt = frame.Address(8), colorAt = frame.Address(12);
    Store32(callerStack + 20, screen);
    const uint32_t lineList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoreboard);
    const uint32_t lines = FindList(screen, menu::kScoreboard);
    Call(ctx, base, widget_refresh_inside, screen, second);

    // Go through all lines that can be seen
    uint32_t line = lineList != 0 && lines != 0 ? Call(ctx, base, widget_find_child_by_type, lineList, widgets::kLine) : 0;
    for (; line != 0; line = Call(ctx, base, widget_get_next_line, line, 1u))
    {
        // The parts of a line: name, bar of the team, service tag, place, points, and the points of this round
        constexpr uint32_t kParts = 8, kTeamBarPicture = 7;
        constexpr uint32_t kKinds[kParts] = {widgets::kPicture, widgets::kText, widgets::kText, widgets::kText, widgets::kText, widgets::kText,
            widgets::kText, widgets::kPicture};
        constexpr uint32_t kNames[kParts] = {menu::kBaseColor, names::kName, menu::kTeamBar, menu::kServiceTag, menu::kPlace, menu::kScore,
            menu::kRoundScore, menu::kTeamBar};
        uint32_t parts[kParts];
        for (uint32_t i = 0; i < kParts; ++i)
            parts[i] = Call(ctx, base, widget_find_child, line, kKinds[i], kNames[i]);

        // What kind of line is it, and which colors belong to its player and team?
        const uint32_t lineNumber = CallMethod(ctx, base, line, kGetLineNumber);
        const auto Has = [&](uint32_t number, uint32_t what, uint32_t at) {
            return True(CallMethod(ctx, base, lines, kGetNumber, number, what, at));
        };
        Store32(rowTypeAt, 0);
        Store32(teamColorAt, kNone);
        Store32(hasTeamAt, 0);
        if (Has(lineNumber, menu::kPlayerRowType, rowTypeAt) && Has(lineNumber, menu::kBaseColor, colorAt))
            Has(CallMethod(ctx, base, line, kGetLineNumber), menu::kTeamColor, teamColorAt);
        if (!Has(lineNumber, names::kTeam, hasTeamAt))
            continue;

        // With teams the team's color counts, otherwise the player's own
        const uint32_t byTeam = True(Call(ctx, base, engine_has_teams)) && Load32(hasTeamAt) != 0 ? 1 : 0;
        const uint32_t color = Load32(byTeam != 0 ? teamColorAt : colorAt);
        for (uint32_t i = 0; i < kParts; ++i)
            Call(ctx, base, widget_color_apply, parts[i], color, i == kTeamBarPicture ? 1u : byTeam);
    }

    // How far down do the lines go? Those without a player are empty
    const uint32_t shownList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoreboard);
    const uint32_t help = Call(ctx, base, widget_find_child_by_type, screen, widgets::kButtonKey);
    if (shownList == 0 || help == 0)
        return ctx.r3.u32;
    line = Call(ctx, base, widget_find_child_by_type, shownList, widgets::kLine);
    if (line == 0)
        return ctx.r3.u32;
    uint32_t lastUsed = 0, lowest = 0;
    for (; line != 0; line = Call(ctx, base, widget_get_next_line, line, 0u))
    {
        // Method 40 gives the line's rectangle {.., +8 how far down it goes}
        CallMethod(ctx, base, line, 40, frame.Address(16));
        const uint32_t lineNumber = CallMethod(ctx, base, line, kGetLineNumber);
        lowest = ToWhole(Real(frame.Address(24)));
        if (lineNumber != kNone)
        {
            lastUsed = lowest;
            Store32(frame.Address(0), lowest);
        }
        Store32(frame.Address(4), lowest);
    }
    // The help stands below the lowest line: move it up to the last one that is used
    if (lastUsed != lowest)
        Call(ctx, base, screen_move_part, screen, help, 0u, lastUsed - lowest);
    return ctx.r3.u32;
})

// What the buttons do on the scoreboard: the sticks move the light to another line, X mutes the player whose line is lit, and the shoulder
// buttons change what the scoreboard shows.
//   In:  r3 screen: the scoreboard {.., +6792 which kind: 1, 3 and 4 with a line that can be lit}
//        r4 event: the event {.., +12, +16 which controller, +20, +24 what happened, +28 which button, +32}
//   Out: r3 = 1 if it is dealt with
// (name unconfirmed)
H3_REPLACE_INT(82490C08, scoreboard_handle_event, {
    // The right stick makes two kinds of events: 5 to 8 as long as it is pushed, and 9 to 12 in steps (up, left, down, right)
    constexpr uint32_t kRightStickUp = 9, kRightStickDown = 11, kByStick = 17;
    constexpr uint32_t kKind = 6792, kShort = 2, kLong = 4;
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t what = Load32(event + menu_events::kInput), button = Load32(event + menu_events::kButton);

    // Turns the voice of the player on the lit line off, or on again. Neither the own console's players nor guests can be muted
    const auto MuteLitPlayer = [&] {
        const uint32_t kind = Load32(screen + kKind);
        if (kind != 1 && kind != 3 && kind != 4)
            return false;
        const uint32_t localPlayer = Call(ctx, base, session_find_local_player, Load32(event + menu_events::kController));
        const uint32_t lineList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoreboard);
        const uint32_t lines = lineList != 0 ? Call(ctx, base, list_widget_get_data, lineList) : 0;
        if (localPlayer == kNone || lines == 0)
            return false;
        const uint32_t playerAt = frame.Address(0);
        Store32(playerAt, kNone);
        const uint32_t lineNumber = Call(ctx, base, menu_list_get_data_line, lineList);
        if (!True(CallMethod(ctx, base, lines, kGetNumber, lineNumber, menu::kNetworkPlayerIndex, playerAt)))
            return false;
        const uint32_t player = Load32(playerAt);
        if (player == kNone)
            return false;
        const bool isAtHost = True(Call(ctx, base, squad_player_is_at_host, player));
        // The highest 16 bits of an account: 9 in the lowest four of them for the online service; the bits C0 for its guests
        Call(ctx, base, lobby_player_get_account, player);
        const uint32_t accountKind = uint32_t(ctx.r3.u64 >> 48);
        const bool isGuest = (accountKind & 0xF) == 9 && (accountKind & 0xC0) != 0;
        if (player == localPlayer || isAtHost || isGuest)
            return false;
        const bool isMuted = True(Call(ctx, base, network_user_has_mark, localPlayer, player));
        Call(ctx, base, network_player_set_mute, localPlayer, player, isMuted ? 0u : 1u);
        return true;
    };

    switch (what)
    {
    case menu_events::kUp:
    case menu_events::kLeft:
    case menu_events::kDown:
    case menu_events::kRight:
        // Nothing happens. (The original asks in which window this is, but makes nothing of the answer)
        Call(ctx, base, screen_get_window, screen);
        return 1;
    case kRightStickUp:
    case kRightStickDown:
    {
        // The right stick moves the light: make the event that the left one would make
        const uint32_t made = frame.Address(16), direction = what == kRightStickUp ? menu_events::kUp : menu_events::kDown;
        Call(ctx, base, menu_event_construct_button, made, Load32(event + 12), Load32(event + menu_events::kController), Load32(event + 20),
            direction, kByStick, Load32(event + 32));
        const uint32_t isMoved = Call(ctx, base, screen_press_button, screen, made);
        Store32(made, kMessageFunctions);
        if (True(isMoved))
            return isMoved;
        break;
    }
    case menu_events::kButtonPressed:
        if (button == menu_events::kX)
        {
            if (MuteLitPlayer())
                return 1;
        }
        else if (button == menu_events::kLeftBumper || button == menu_events::kRightBumper)
        {
            const uint32_t kind = Load32(screen + kKind);
            if (kind == kShort || kind == kLong)
            {
                Call(ctx, base, roster_screen_set_kind, screen, kind == kShort ? kLong : kShort);
                return 1;
            }
        }
        break;
    }
    // Whatever is left goes to the rule for all screens
    return Call(ctx, base, screen_press_button, screen, event);
})

// Gives a part of a menu the file with a picture. Without such a picture the part stays empty.
//   In:  r3 widget: the part {.., +588 (1 byte), .., +592, +596 the name of the file, 256 letters}
//        r4 kind: which kind: 0 a map's picture, 1 a small one, 2 of rules, 3 of a film, 4 of a piece of a film
//        r5 map: which map, or -1
//        r6 fourth: kept with the name
//   Out: r3 = the place of the name
H3_REPLACE_INT(824927D8, picture_widget_choose_file, {
    const uint32_t widget = ctx.r3.u32, kind = ctx.r4.u32, map = ctx.r5.u32, fourth = ctx.r6.u32;
    GuestFrame frame(ctx, base, 304);
    Store8(frame.Address(0), 0);
    const uint32_t hasName = Call(ctx, base, picture_file_get_name, kind, map, frame.Address(0));
    uint32_t answer = hasName;
    uint32_t isChosen = 0;
    // The part loads the file by itself later: here it only gets the name, and from where in the file to read (+592)
    if (True(hasName))
    {
        const uint32_t fileName = widget + 596;
        Call(ctx, base, csstrncpy, fileName, frame.Address(0), 256u);
        Store8(widget + 588, fourth);
        Store32(widget + 592, 0);
        answer = fileName;
        isChosen = 1;
    }
    if (True(isChosen))
        return answer;
    // Without a picture the name is emptied
    const uint32_t noFileName = widget + 596;
    Call(ctx, base, memory_fill, noFileName, 0u, 256u);
    return noFileName;
})

namespace
{
    // Writes one of the texts that all pages share, by its name. Gives back 1 if it is there; -1 if there are no such texts at all
    uint32_t ReadSharedText(PPCContext& ctx, uint8_t* base, uint32_t textAt, uint32_t name)
    {
        Store16(textAt, 0);
        const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
        if (globals == 0)
            return 0;
        const uint32_t texts = Load32(globals + 28);
        return texts != kNone ? Call(ctx, base, text_list_read, texts, name, textAt) : kNone;
    }
}

// Fills "on" into a text of the menus if the session has rules, otherwise "off". The game uses it for the text about the motion sensor.
//   In:  r5 text: where to put it
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82493690, session_get_has_rules_text, {
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const bool hasRules = Call(ctx, base, active_session_get_rules) != 0;
    return ReadSharedText(ctx, base, text, hasRules ? names::kOn : names::kOff);
})

// Fills in whether the session's rules have teams: "enabled" or "disabled".
//   In:  r5 text: where to put it
//   Out: r3 = nothing of use
H3_REPLACE_INT(82493710, session_get_teams_text, {
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // +260 of the rules, bit 0: the players are in teams
    const uint32_t rules = Call(ctx, base, active_session_get_rules);
    const bool hasTeams = rules != 0 && (Load8(rules + 260) & 1) != 0;
    return ReadSharedText(ctx, base, text, hasTeams ? names::kEnabled : names::kDisabled);
})

// Fills in the name of the difficulty that the lobby has chosen.
//   In:  r5 text: where to put it
//   Out: r3 = 1 if there is such a text
H3_REPLACE_INT(82493FE8, lobby_get_difficulty_text, {
    const uint32_t text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t difficulty = Call(ctx, base, lobby_get_difficulty);
    uint32_t name = 0;
    // Easy, normal, heroic and legendary; anything else counts as normal
    if (difficulty > 3)
    {
        name = 173;
    }
    else if (difficulty == 0)
    {
        name = 281;
    }
    else if (difficulty == 1)
    {
        name = 173;
    }
    else if (difficulty != 2)
        name = 283;
    else
        name = 282;
    // 281 easy, 173 normal, 282 heroic, 283 legendary: the game's numbers of these names
    return Call(ctx, base, string_id_get_text, name, text);
})

namespace
{
    constexpr uint32_t kUserBytes = 2512;  // what the console keeps for each user

    // The account of the user at a controller, 8 bytes, or 0 if nobody is signed in there. The console has room for four accounts
    uint64_t AccountOf(uint32_t controller)
    {
        constexpr uint32_t kAccounts = 4, kAccountBytes = 392;
        const uint32_t number = SignedShort(kUserPlayer + controller * kUserBytes);
        return number < kAccounts ? Load64(kOwnUserAccounts + number * kAccountBytes) : 0;
    }
}

// Opens the pause menu for its user. While a film is watched, the film stops.
//   In:  r3 screen: the menu {.., +6792 the user, +6800, +6808 their account (8 bytes each), .., +6908 how fast the film was, .., +6997
//          1 if the game itself may stop}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824978A8, pause_menu_begin, {
    constexpr uint32_t kIsCampaign = 1;  // which kind of game runs
    const uint32_t screen = ctx.r3.u32, account = screen + 6792, shownAccount = screen + 6800;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
    Call(ctx, base, screen_open, screen);
    const uint32_t user = kConsoleUsers + controller * kUserBytes;
    Call(ctx, base, controller_get_account_number, user, account);
    // Nobody is signed in there: close it again
    if (Load64(account) == 0)
        CallMethod(ctx, base, screen, kClose, 0u, 1u);
    // Whose record does it show? The user's own, if nothing else was said
    if (Load64(shownAccount) == 0)
        Call(ctx, base, controller_get_account_number, user, shownAccount);
    if (Load64(screen + 6808) == 0)
        Store64(screen + 6808, AccountOf(controller));
    // Remember how fast the film was, and stop it
    if (True(Call(ctx, base, game_is_playback)))
    {
        StoreFloat(screen + 6908, Real(kFilmSpeed));
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, film_request_speed);
    }
    // The campaign stops while the menu is open, unless others play on other consoles
    if (Load32(TlsSlot(ctx, kGame) + 16) != kIsCampaign)
        return ctx.r3.u32;
    const bool hasOthers =
        True(Call(ctx, base, game_has_several_coop_players)) && int32_t(Call(ctx, base, network_game_get_number)) > 1;
    Store8(screen + 6997, hasOthers ? 0 : 1);
    return ctx.r3.u32;
})

// Does what a page of the pause menu asks for with a message: go back, open another page, or close the menu.
//   In:  r3 screen: the menu {.., +6912 how many pages are remembered, .., +6980 the page now, .., +6996 1 if left and right change the
//          page}
//        r4 event: the event {.., +8 what kind, .., +24 what is wanted, +28 which page}
//   Out: r3 = 1 if it is dealt with
H3_REPLACE_INT(82497C48, pause_menu_handle_event, {
    // What a page wants
    constexpr uint32_t kGoBack = 0, kOpenPage = 1, kCloseMenu = 2;
    constexpr uint32_t kFromPage = 5, kReason = 6;  // the kind of event; why a page opens or closes
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (Load32(event + 8) == kFromPage)
        switch (Load32(event + 24))
        {
        case kGoBack:
            Call(ctx, base, pause_menu_go_back, screen);
            return 1;
        case kOpenPage:
        {
            const uint32_t pageNow = Load32(screen + 6980), newPage = Load32(event + 28);
            const uint32_t oldPage = pageNow != kNone ? Call(ctx, base, widget_find_child, screen, widgets::kScreen, pageNow) : 0;
            KeepFigure(ctx, base, oldPage);
            // The new page takes the place of the one before in the list of the way back
            const uint32_t pages = Load32(screen + 6912);
            const bool isFirst = Load8(screen + 6996) != 0 && pages == 1;
            if (pages != 0)
                Store32(screen + 6912, pages - 1);
            Call(ctx, base, pause_menu_go_to_page, screen, newPage, isFirst ? 1u : 0u, kReason);
            return 1;
        }
        case kCloseMenu:
            CallMethod(ctx, base, screen, kClose, 0u, 1u);
            return 1;
        }
    // Whatever is left goes to the rule for all screens
    return Call(ctx, base, screen_handle_event, screen, event);
})

// What the buttons do in the pause menu: Start closes it, B goes a page back, and left and right change to the next page.
//   In:  r3 menu: the menu {.., +216 the part that has the light, +220 1 if none has, .., +6912 how many pages are remembered, .., +6980
//          the page now, .., +6996 1 if left and right change the page}
//        r4 event: the event {.., +24 what happened, +28 which button}
//   Out: r3 = 1 if it is dealt with
H3_REPLACE_INT(82498038, pause_menu_press_button, {
    constexpr uint32_t kByLeft = 3, kByRight = 4;  // why a page opens
    const uint32_t menu = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t litPart = Load8(menu + 220) == 0 ? Load32(menu + 216) : 0;
    const uint32_t what = Load32(event + menu_events::kInput), button = Load32(event + menu_events::kButton);
    if (what == menu_events::kButtonPressed && button == menu_events::kStart)
    {
        // Close the menu, unless that happens already
        if (!True(CallMethod(ctx, base, menu, kIsClosing)))
            CallMethod(ctx, base, menu, kClose, 1u, 1u);
        return 1;
    }
    if (what == menu_events::kButtonPressed && button == menu_events::kB)
    {
        // A page back, and from the first page out of the menu
        if (Load32(menu + 6912) == 1)
            CallMethod(ctx, base, menu, kClose, 1u, 1u);
        else
            Call(ctx, base, pause_menu_go_back, menu);
        return 1;
    }

    // Left or right on the first page: the line before or after the one that is lit
    const bool isRight = what == menu_events::kRight;
    if ((isRight || what == menu_events::kLeft) && Load8(menu + 6996) != 0 && Load32(menu + 6912) == 1)
    {
        const uint32_t pageAt = frame.Address(0);
        Store32(pageAt, kNone);
        const uint32_t lineList = Call(ctx, base, widget_find_own_list, litPart);
        const uint32_t litLine = Call(ctx, base, menu_list_get_data_line, lineList);
        const uint32_t nextLine =
            CallMethod(ctx, base, Call(ctx, base, list_widget_get_data, lineList), isRight ? kNextLine : kLineBefore, litLine);
        // If the line names a page ("target"), open it, with the figure of the player standing as it does now
        const uint32_t lines = Call(ctx, base, list_widget_get_data, lineList);
        const bool hasPage = True(CallMethod(ctx, base, lines, kGetName, nextLine, menu::kTarget, pageAt));
        if (hasPage && Load32(pageAt) != kNone && Load32(pageAt) != 0)
        {
            const uint32_t pageNow = Load32(menu + 6980);
            KeepFigure(ctx, base, pageNow != kNone ? Call(ctx, base, widget_find_child, menu, widgets::kScreen, pageNow) : 0);
            Call(ctx, base, pause_menu_go_to_page, menu, Load32(pageAt), 1u, isRight ? kByRight : kByLeft);
        }
    }
    // Whatever is left goes to the rule for all screens
    return Call(ctx, base, screen_press_button, menu, event);
})

// Makes sure that the pause menu shows a page: the last one that is remembered, or the one of the line that is lit. If the page has just
// been opened on the way back, its list may take the light.
//   In:  r3 menu: the menu {.., +6912 how many pages are remembered, +6916 the pages (8 bytes each), .., +6980 the page now, +6984 1 if
//          a line shall be lit, +6988 which list, +6992 which line, +6996 1 if left and right change the page}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824982B8, pause_menu_choose_page, {
    constexpr uint32_t kFromList = 5, kMoveIn = 31;  // a kind of part: a line of a list; an animation
    const uint32_t menu = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t pages = menu + 6912, pageNow = Load32(menu + 6980);
    const uint32_t page = pageNow != kNone ? Call(ctx, base, widget_find_child, menu, widgets::kScreen, pageNow) : 0;
    const bool isPageOpen = Load32(menu + 6980) != kNone;
    const auto Open = [&](uint32_t newPage) {
        KeepFigure(ctx, base, page);
        return Call(ctx, base, pause_menu_go_to_page, menu, newPage, 0u, 1u);
    };

    // No page is open yet, and none is remembered: take the one of the line that is lit in the menu at the top
    if (!isPageOpen && Load32(pages) == 0)
    {
        const uint32_t topMenu = Call(ctx, base, widget_find_child, menu, widgets::kList, menu::kTopMenu);
        Store8(menu + 6996, 1);
        if (topMenu == 0)
            return ctx.r3.u32;
        const uint32_t lines = Call(ctx, base, list_widget_get_data, topMenu);
        const uint32_t litLine = Call(ctx, base, menu_list_get_data_line, topMenu);
        const uint32_t newPageAt = frame.Address(0);
        Store32(newPageAt, kNone);
        // Each line at the top names its page ("target")
        if (lines != 0 && True(CallMethod(ctx, base, lines, kGetName, litLine, menu::kTarget, newPageAt)))
            if (const uint32_t newPage = Load32(newPageAt); newPage != kNone && newPage != 0)
                return Open(newPage);
        return ctx.r3.u32;
    }
    // Otherwise the last one that is remembered: 8 bytes for each, the page and the line. Take it out of the list
    if (!isPageOpen)
    {
        const uint32_t count = Load32(pages), lastPage = Load32(pages + count * 8 - 4);
        Store32(pages, count - 1);
        return lastPage != kNone ? Open(lastPage) : ctx.r3.u32;
    }

    // On the way back: the list at the side moves in, and the wish for a line is done
    if (page == 0 || Load8(page + 220) != 0)
        return ctx.r3.u32;
    const uint32_t litPart = Load32(page + 216);
    if (litPart == 0 || Load8(menu + 6984) == 0)
        return ctx.r3.u32;
    if (Load32(litPart + 8) == kFromList && Load32(Call(ctx, base, widget_find_own_list, litPart) + 64) == menu::kSidebar)
        Call(ctx, base, widget_start_animation, litPart, kMoveIn, kNone, 1u);
    Store32(menu + 6988, kNone);
    Store32(menu + 6992, kNone);
    Store8(menu + 6984, 0);
    return ctx.r3.u32;
})

// Goes a page back in the pause menu, to the line from which it was opened. From the first page the menu closes.
//   In:  r3 screen: the menu {.., +6912 how many pages are remembered, +6916 the pages (name and line, 8 bytes each), .., +6980 the page
//          now, +6984 1 if a line shall be lit, +6988 the page, +6992 the line}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824989E8, pause_menu_go_back, {
    constexpr uint32_t kReason = 6;  // why a page opens or closes
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t pages = screen + 6912, pageNow = Load32(screen + 6980);
    if (int32_t(Load32(pages)) <= 1)
        return CallMethod(ctx, base, screen, kClose, 1u, 1u);
    // Close the page that is open
    const uint32_t oldPage = pageNow != kNone ? Call(ctx, base, widget_find_child, screen, widgets::kScreen, pageNow) : 0;
    if (oldPage != 0)
        CallMethod(ctx, base, oldPage, kClose, 0u, kReason);
    // Take the last one from the list
    const uint32_t count = Load32(pages) - 1;
    Store32(pages, count);
    Store32(screen + 6988, Load32(pages + count * 8 - 4));
    const uint32_t line = Load32(pages + count * 8);
    Store8(screen + 6984, 1);
    Store32(screen + 6992, line);
    // The figure of the player keeps standing as it was turned. The list at the side gets the light, on the line that was chosen before
    KeepFigure(ctx, base, oldPage);
    return Call(ctx, base, pause_menu_open_page, screen, Load32(screen + 6988), kReason, menu::kSidebar, Load32(screen + 6992));
})

// Opens the pause menu when a user presses Start during the game.
//   In:  r3 event: the event {.., +16 which controller, .., +24 what happened, +28 which button}
//   Out: r3 = the menu, or 0
H3_REPLACE_INT(82498C20, pause_menu_open_with_start, {
    const uint32_t event = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load32(event + menu_events::kInput) != menu_events::kButtonPressed || Load32(event + menu_events::kButton) != menu_events::kStart)
        return 0;
    const uint32_t controller = Load32(event + menu_events::kController), user = controller * kUserBytes;
    // Not while the consoles wait for each other, and only for a user with an account
    if (True(Call(ctx, base, simulation_is_not_in_step)) || !True(Call(ctx, base, user_is_present, kConsoleUsers + user))
        || Load16(kUserPlayer + user) == 0xFFFF)
        return 0;
    // The menu gets who they are
    const uint32_t numberAt = frame.Address(0), accountAt = frame.Address(8);
    Call(ctx, base, controller_get_account_number, kConsoleUsers + user, numberAt);
    Store64(accountAt, AccountOf(controller));
    Store32(kMapToLight, kNone);
    // No page is wanted: the menu begins with its first one
    return Call(ctx, base, pause_menu_open_2, controller, numberAt, accountAt, 0u, 0u, 0u, 0u);
})

// Opens the pause menu with the files that a player has put on the internet. This works only in the lobby and in the main menu, not
// during a game.
//   In:  r3 controller: which controller
//        r4 user: who opens it, 8 bytes
//        r5 account: whose files: an account of 8 bytes, or one of the last ones for the files of the makers of the game
//        r6 record: what is known about this player
//        r7 map: the line of this map shall be lit, or kNone
//   Out: r3 = the menu, or 0
// (name unconfirmed)
H3_REPLACE_INT(82499030, pause_menu_open_files_of_player, {
    const uint32_t controller = ctx.r3.u32, user = ctx.r4.u32, account = ctx.r5.u32, record = ctx.r6.u32, map = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t isRunning = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
    if (True(isRunning) && Load32(TlsSlot(ctx, kGame) + 16) == 3)
    {
        // A list of pages, of which only the first is used
        const uint64_t owner = Load64(account);
        Store32(frame.Address(24), kNone);
        Store32(frame.Address(28), kNone);
        Store32(frame.Address(32), kNone);
        Store32(frame.Address(36), kNone);
        Store32(frame.Address(40), kNone);
        Store32(frame.Address(44), kNone);
        Store32(frame.Address(48), kNone);
        Store32(frame.Address(52), kNone);
        Store32(frame.Address(56), kNone);
        Store32(frame.Address(60), kNone);
        Store32(frame.Address(64), kNone);
        Store32(frame.Address(68), kNone);
        Store32(frame.Address(72), kNone);
        Store32(frame.Address(76), kNone);
        Store32(kMapToLight, map);
        // The makers of the game have a page of their own for their files
        if (!((owner + 255) > 253))
        {
            Store64(frame.Address(16), uint64_t(menu::kStartMenuHqServiceRecordFileShareBungie) << 32 | map);
            return Call(ctx, base, pause_menu_open_2, controller, user, account, record, frame.Address(16), 1u, 1u);
        }
        Store64(frame.Address(16), uint64_t(menu::kStartMenuHqServiceRecordFileShare) << 32 | map);
        return Call(ctx, base, pause_menu_open_2, controller, user, account, record, frame.Address(16), 1u, 1u);
    }
    // During a game: tell the player that this can't be seen now
    Call(ctx, base, player_message_show, kPlayerMessages, alerts::kGuideCanNotViewHqFileShareInGame, 0u, 0u, controller, 0u, 1u);
    return 0;
})

// Writes the name of something that the lobby has chosen.
//   In:  r3 target: where to write it
//        r4 size: how many letters fit
//        r5 which: 0 the level of the campaign, 1 the difficulty, 2 the map, 3 the rules, 4 the list of games of matchmaking, 5 the
//          film, 7 who may join; 6 isn't used
//   Out: r3 = 1
H3_REPLACE_INT(824A1BB0, lobby_get_choice_text, {
    const uint32_t target = ctx.r3.u32, size = ctx.r4.u32, which = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7152);
    Store16(frame.Address(976), 0);
    // The level of the campaign
    if (which == 0)
    {
        const uint32_t hasMap = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
        if (True(hasMap))
        {
            const uint32_t isKnown = Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(frame.Address(0)),
                frame.Address(112));
            if (True(isKnown))
                Call(ctx, base, wchar_string_copy_1024, frame.Address(976), frame.Address(120));
        }
    }
    else if (which == 1)
    {
        Store16(frame.Address(3024), 0);
        Store16(frame.Address(5072), 0);
        // The difficulty
        const uint32_t difficulty = Call(ctx, base, lobby_get_difficulty);
        const uint32_t hasText = Call(ctx, base, difficulty_get_texts, difficulty, frame.Address(3024), frame.Address(5072));
        if (True(hasText))
            Call(ctx, base, wchar_string_copy_1024, frame.Address(976), frame.Address(3024));
    }
    else if (which == 2)
    {
        // The map: players may have changed it and given it a name of its own. Otherwise the name of the level counts
        const uint32_t mapVariant = Call(ctx, base, active_session_get_map_variant);
        if (mapVariant != 0)
        {
            const uint32_t variantName = mapVariant + 8;
            const uint32_t length = Call(ctx, base, ustrlen, variantName);
            if (length != 0)
            {
                Call(ctx, base, wchar_string_copy_1024, frame.Address(976), variantName);
            }
            else
            {
                const uint32_t hasMap = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
                if (True(hasMap))
                {
                    const uint32_t isKnown = Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(frame.Address(0)),
                        frame.Address(112));
                    if (True(isKnown))
                        Call(ctx, base, wchar_string_copy_1024, frame.Address(976), frame.Address(120));
                }
            }
        }
        else
        {
            const uint32_t hasMap = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
            if (True(hasMap))
            {
                const uint32_t isKnown = Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(frame.Address(0)),
                    frame.Address(112));
                if (True(isKnown))
                    Call(ctx, base, wchar_string_copy_1024, frame.Address(976), frame.Address(120));
            }
        }
    }
    else if (which == 3)
    {
        // The rules
        const uint32_t rules = Call(ctx, base, active_session_get_rules);
        if (rules != 0)
            Call(ctx, base, wchar_string_copy_1024, frame.Address(976), rules + 20);
    }
    else if (which == 4)
    {
        // The list of games
        const uint32_t gameList = Call(ctx, base, session_get_game_list_number);
        if (uint32_t(uint16_t(gameList)) != 0xFFFF)
        {
            const uint32_t hasList = Call(ctx, base, session_find_game_list, gameList, frame.Address(16));
            if (True(hasList))
                Call(ctx, base, wchar_string_copy_1024, frame.Address(976), frame.Address(16));
        }
    }
    else if (which == 7)
    {
        Store16(frame.Address(3024), 0);
        // Who may join: anyone, friends, invited ones, consoles in the local network, or nobody
        const uint32_t kind = Call(ctx, base, session_kind_get);
        uint32_t name = 0;
        if (kind == 0)
        {
            name = menu::kNetworkModeXboxLiveAdvertiseAnyone;
        }
        else if (kind == 1)
        {
            name = menu::kNetworkModeXboxLiveAdvertiseFriends;
        }
        else if (kind == 2)
        {
            name = menu::kNetworkModeXboxLiveAdvertiseInviteOnly;
        }
        else if (kind != 3)
            name = menu::kNetworkModeOffline;
        else
            name = menu::kNetworkModeSystemLinkAdvertise;
        const uint32_t hasName = Call(ctx, base, string_id_get_text, name, frame.Address(3024));
        if (True(hasName))
            Call(ctx, base, wchar_string_copy_1024, frame.Address(976), frame.Address(3024));
    }
    else if (which == 5)
    {
        // The film
        const uint32_t film = Call(ctx, base, active_session_get_film);
        if (film != 0)
        {
            const uint32_t filmKind = Load32(film);
            if (filmKind != 0 && filmKind != 6)
                Call(ctx, base, wchar_string_copy_1024, frame.Address(976), film + 272);
        }
    }
    // All were written to a place on the stack first. Now copy as much as fits
    const uint32_t room = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, target, frame.Address(976), room);
    return 1;
})

// Writes down what a lobby of some kind has chosen, so that the next lobby of this kind can begin with the same.
//   In:  r3 kind: which kind of lobby: 0 campaign, 1 matchmaking, 2 own games, 3 forge, 4 film
//        r4 before: what was noted the last time: from +28 on for own games, from +58676 on for forge
//        r5 choices: where to put it {.., +4 1 when it is filled in, +6 the list of games, +8, ..}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824A2D18, lobby_get_choices, {
    const uint32_t kind = ctx.r3.u32, before = ctx.r4.u32, choices = ctx.r5.u32;
    constexpr uint32_t kMapBytes = 0xE090, kFileBytes = 272;
    GuestFrame frame(ctx, base, 64);
    // Writes the map, and behind it its file if it is still the map from last time. Without one: the first map of the game
    const auto WriteMap = [&](uint32_t map, uint32_t at, uint32_t lastTime) {
        Store8(choices + at + kMapBytes, 0);
        if (map == 0)
        {
            Call(ctx, base, map_variant_begin, choices + at, Call(ctx, base, multiplayer_level_get_first));
            return;
        }
        Call(ctx, base, memory_copy, choices + at, map, kMapBytes);
        if (True(Call(ctx, base, map_variant_is_the_same_after_storing, lastTime + at)))
            Call(ctx, base, memory_copy, choices + at + kMapBytes, lastTime + at + kMapBytes, kFileBytes);
    };
    switch (kind)
    {
    // Campaign: the level and the difficulty
    case 0:
        Call(ctx, base, network_session_get_map_ids, choices + 8, choices + 12);
        Store32(choices + 16, Call(ctx, base, lobby_get_difficulty));
        break;
    // Matchmaking: the list of games
    case 1:
        Store16(choices + 6, Call(ctx, base, session_get_game_list_number));
        break;
    // Own games: the rules and the map, each with its file if nothing has changed
    case 2:
    {
        const uint32_t rules = Call(ctx, base, active_session_get_rules), map = Call(ctx, base, active_session_get_map_variant),
                       lastTime = before + 28;
        Store8(choices + 620, 0);
        if (rules != 0)
        {
            Call(ctx, base, game_rules_copy, choices + 8, rules);
            if (True(Call(ctx, base, game_rules_are_same, lastTime + 8, rules)))
                Call(ctx, base, memory_copy, choices + 620, lastTime + 620, kFileBytes);
        }
        WriteMap(map, 892, lastTime);
        break;
    }
    case 3:
        WriteMap(Call(ctx, base, active_session_get_map_variant), 12, before + 58676);
        break;
    // A film
    case 4:
    {
        const uint32_t film = Call(ctx, base, active_session_get_film);
        if (film == 0)
            return 0;
        Call(ctx, base, memory_copy, choices + 20, film, 536u);
        break;
    }
    default:
        return kind;
    }
    Store8(choices + 4, 1);
    return ctx.r3.u32;
})

// Takes over what the console itself knows about a user: how voices are heard, where the user lives, and how they like to play.
//   In:  r3 profile: the user's profile {.., +268 how voices are heard, +272 1 if voices are off, .., +280 the country, +284 the kind of
//          player}
//        r4 answers: the console's answers {+0 how many, +4 them, 40 bytes each: {+0 1 if it is there, .., +24 the kind of its value,
//          .., +32 the value}}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A55F8, profile_take_console_settings, {
    const uint32_t profile = ctx.r3.u32, answers = ctx.r4.u32;
    constexpr uint32_t kKindOfPlayer = 0x10040004, kCountry = 0x10040005, kVoicesAreOff = 0x1004000C,
                       kVoicesFrom = 0x1004000D;  // the console's names
    GuestFrame frame(ctx, base, 32);
    uint32_t left = profile;
    for (uint32_t i = 0; i < Load32(answers); ++i)
    {
        const uint32_t entry = Load32(answers + 4) + i * 40, setting = Load32(kConsoleSettings + i * 4);
        // It has to be there, and to be a whole number (kind 1)
        if (Load32(entry) != 1 || Load8(entry + 24) != 1)
            continue;
        const uint32_t value = Load32(entry + 32);
        switch (setting)
        {
        case kKindOfPlayer:
            // 0 none, 1 recreation, 2 professional, 3 family, 4 underground. Anything else counts as recreation
            Store32(profile + 284, value <= 4 ? value : 1);
            break;
        case kCountry:
            left = Call(ctx, base, country_from_console_long, value);
            Store32(profile + 280, left);
            break;
        case kVoicesAreOff:
            Store8(profile + 272, value != 0 ? 1 : 0);
            break;
        case kVoicesFrom:
            // From the headset, from the speakers, or from both
            if (value <= 2)
                Store32(profile + 268, value);
            break;
        }
    }
    return left;
})

namespace
{
    // Fills the list of the teams from the map and the rules of the session, without the teams that have no lives left.
    //   lines: the list; stack: room for two numbers
    void ShowTeams(PPCContext& ctx, uint8_t* base, uint32_t lines, uint32_t stack)
    {
        constexpr uint32_t kFirstLine = 24, kFill = 92, kTakeOut = 96;  // more methods of a list
        const uint32_t nameAt = stack, teamAt = stack + 4;
        const uint32_t rules = Call(ctx, base, active_session_get_rules);
        if (!True(Call(ctx, base, network_session_get_map_ids, stack, stack + 4)) || rules == 0)
            return;
        CallMethod(ctx, base, lines, kFill, stack + 4, rules);
        const uint32_t teamsAlive = Call(ctx, base, teams_get_with_lives) & 0xFFFF;
        for (uint32_t line = CallMethod(ctx, base, lines, kFirstLine); line != kNone; line = CallMethod(ctx, base, lines, kNextLine, line))
        {
            const bool hasTeam = True(CallMethod(ctx, base, lines, kGetNumber, line, names::kValue, teamAt));
            if (!hasTeam || (ShiftBit(Load32(teamAt)) & teamsAlive) != 0)
                continue;
            // A team without lives doesn't need a line: take the one with this name out
            Store32(nameAt, kNone);
            if (True(CallMethod(ctx, base, lines, kGetName, line, names::kName, nameAt)))
                CallMethod(ctx, base, lines, kTakeOut, names::kName, Load32(nameAt));
        }
    }
}

// Keeps a page about the running game up to date: the teams, without those that have no lives left, and the picture of the map.
//   In:  r3 screen: the page
//        r4 time
//   Out: r3 = nothing of use
H3_REPLACE_INT(824AAAC0, game_page_update, {
    constexpr uint32_t kPictureOfMap = 0;
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, main_page_update, screen, time);
    // The list with the teams
    const uint32_t teamLines = FindList(screen, menu::kTeams);
    const uint32_t mapPicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kMapImage);
    if (teamLines != 0)
        ShowTeams(ctx, base, teamLines, frame.Address(0));
    // The picture shows the map of the running game
    if (mapPicture == 0)
        return ctx.r3.u32;
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0);
    return isRunning ? Call(ctx, base, picture_widget_choose_file, mapPicture, kPictureOfMap, Load32(game + 48), 1u) : ctx.r3.u32;
})

// Keeps the forge's page of the pause menu up to date: the teams without those that have no lives left, and the storing of a map that is
// on its way.
//   In:  r3 screen: the page {.., +6920 how far the storing is: 0 not begun, 1 the last step, .., +123088 since when the note "being
//          stored" is open}
//        r4 time
//   Out: r3 = what the update of any page gives
H3_REPLACE_INT(824ABDC8, forge_page_update, {
    constexpr uint32_t kNothing = 0, kLastStep = 1;  // how far the storing is
    constexpr uint32_t kShortest = 3000;             // milliseconds
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    if (const uint32_t teamLines = FindList(screen, menu::kTeams); teamLines != 0)
        ShowTeams(ctx, base, teamLines, frame.Address(0));
    // Go on with the storing
    const uint32_t storing = Load32(screen + 6920);
    if (storing == kLastStep)
        Call(ctx, base, forge_page_finish_storing, screen);
    else if (storing != kNothing)
        Call(ctx, base, forge_page_continue_storing, screen);
    else if (const uint32_t note = Call(ctx, base, widget_find_child, screen, widgets::kScreen, menu::kInProgress); note != 0)
    {
        // Nothing is stored now. The note about it stays for at least three seconds, so that it can be read
        if (!True(CallMethod(ctx, base, note, kIsClosing)))
        {
            const uint32_t now = Load32(kMenuTime);
            Barrier();
            if (now - Load32(screen + 123088) >= kShortest)
                CallMethod(ctx, base, note, kClose, 0u, 1u);
        }
    }
    return Call(ctx, base, main_page_update, screen, time);
})

// Opens the page with a player's record. The user's own record is filled in at once from what this console knows.
//   In:  r3 screen: the page {.., +6808 whose record (an account, 8 bytes), +6816 the record, 92 bytes}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824AEC80, record_page_open, {
    constexpr uint32_t kRecordPageGetNextGradeText = 0x824AF7B0, kRecordPageGetNextRankText = 0x824AF810;
    const uint32_t screen = ctx.r3.u32, record = screen + 6816;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    Call(ctx, base, screen_open, screen);
    // Two pieces of text are filled in later: the experience and the skill that are needed for the next rank
    AddFillIn(ctx, base, screen, kNextExperienceName, kRecordPageGetNextGradeText);
    AddFillIn(ctx, base, screen, kNextSkillName, kRecordPageGetNextRankText);

    // The own record, and nothing is there yet: describe the user as for a list of players, and make the record from it
    const auto IsOwn = [&] {
        const uint64_t owner = Load64(screen + 6808);
        Call(ctx, base, screen_get_account, screen);
        return ctx.r3.u64 == owner;
    };
    if (IsOwn() && Load16(record) == 0)
    {
        const uint32_t user = frame.Address(0), card = frame.Address(272);  // 272 and 92 bytes
        Call(ctx, base, memory_fill, user, 0u, 200u);
        Call(ctx, base, memory_fill, user + 200, 0u, 72u);
        Store32(user + 236, kNone);
        Store32(user + 232, kNone);
        const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
        Call(ctx, base, user_describe, controller, 0u, user);
        Call(ctx, base, player_card_fill, card, user);
        Call(ctx, base, memory_copy, record, card, 92u);
    }
    // One part is only for the own record, another only for that of others
    const uint32_t isOwn = IsOwn() ? 1 : 0;
    if (const uint32_t part = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kOwner); part != 0)
        Call(ctx, base, widget_set_visible, part, isOwn);
    const uint32_t isOther = IsOwn() ? 0 : 1;
    if (const uint32_t part = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kNotOwner); part != 0)
        Call(ctx, base, widget_set_visible, part, isOther);
    return ctx.r3.u32;
})

// Opens the page with the files that somebody has put on the internet, and asks for the list.
//   In:  r3 screen: the page {.., +64 its name, .., +6808 whose record, .., +6920 who asks, +6928 whose files (accounts of 8 bytes),
//          +6936 the question {who asks, +8 whose files, +20 0}, .., +23344 the answer, .., +31480 1 if the question shall be sent, +31484
//          which change of the shared files is known, .., +31496 which change of the user's list}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824B0060, online_file_page_open, {
    constexpr uint32_t kOnlineFilePageFillUsedRoom = 0x824B1EE0, kOnlineFilePageFillAllRoom = 0x824B1F50,
        kOnlineFilePageFillFreeRoom = 0x824B1FD0, kTransferGetPercentText = 0x824B2068, kServerMessageFillFirst = 0x824B2110,
        kServerMessageFillSecond = 0x824B21B8, kServerMessageFillThird = 0x824B2260;
    constexpr uint64_t kMakersOfTheGame = 0xFFFFFFFFFFFFFF01;  // their files have an account of their own
    constexpr uint32_t kRecordBytes = 4176;                    // for each user: what is known about their files
    const uint32_t screen = ctx.r3.u32, askerAt = screen + 6920, ownerAt = screen + 6928, question = screen + 6936, answer = screen + 23344;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_get_account, screen);
    Store64(askerAt, ctx.r3.u64);
    const uint32_t pageName = Load32(screen + 64);
    if (pageName == menu::kStartMenuHqServiceRecordFileShare)
    {
        // A player's own page. Its texts have pieces that are filled in later: how much room is used, there, and free, how far the fetching
        // of a file is, and what the server says about more room (a button, a message and a help text)
        AddFillIn(ctx, base, screen, kUsedRoomName, kOnlineFilePageFillUsedRoom);
        AddFillIn(ctx, base, screen, kAllRoomName, kOnlineFilePageFillAllRoom);
        AddFillIn(ctx, base, screen, kFreeRoomName, kOnlineFilePageFillFreeRoom);
        AddFillIn(ctx, base, screen, kProgressName, kTransferGetPercentText);
        AddFillIn(ctx, base, screen, kButtonName, kServerMessageFillFirst);
        AddFillIn(ctx, base, screen, kMessageName, kServerMessageFillSecond);
        AddFillIn(ctx, base, screen, kHelpName, kServerMessageFillThird);
        Store64(ownerAt, Load64(screen + 6808));
    }
    else if (pageName == menu::kStartMenuHqServiceRecordFileShareBungie)
    {
        // The page of the makers of the game only needs one of them
        AddFillIn(ctx, base, screen, kProgressName, kTransferGetPercentText);
        Store64(ownerAt, kMakersOfTheGame);
    }

    // Write the question for the list, and forget the answer that is there. Without an account the page closes again
    const uint64_t asker = Load64(askerAt), owner = Load64(ownerAt);
    if (asker != 0 && owner != 0)
    {
        Store64(question, asker);
        Store32(question + 20, 0);
        Store64(question + 8, owner);
        Store64(answer, 0);
        Store32(answer + 8, 0);
        Store32(answer + 12, 0);
        Store8(screen + 31480, 1);
    }
    else
        CallMethod(ctx, base, screen, kClose, 0u, 1u);

    // Note which changes are known, so that later ones can be seen
    Store32(screen + 31484, Load32(kFileShareVersion));
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen), user = controller * kRecordBytes;
    Store32(kUserRecords + user, controller);
    Store32(screen + 31496, Load32(kOnlineFileVersions + user));
    return Call(ctx, base, record_page_open, screen);
})

// Keeps the page with somebody's files on the internet up to date: asks again after a change, takes the answer, and shows which note,
// buttons and details fit.
//   In:  r3 screen: the page {.., +6920 who asks, +6928 whose files, +6936 the question (cleared before it is sent again), .., +31480 1
//          if it shall be sent, +31484 which change of the shared files is known, .., +31496 which change of the user's list, +31500,
//          +31501 1 if the user may do this, +31502 1 if it failed}
//        r4 time: to r10: only handed on
//   Out: r3 = what the update of a record's page gives
H3_REPLACE_INT(824B0510, online_file_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t shareVersion = Load32(kFileShareVersion), controller = Call(ctx, base, widget_get_first_controller, screen),
                   userPlace = controller * 4176;
    Store32(kUserRecords + userPlace, controller);
    const uint32_t listVersion = Load32(kOnlineFileVersions + userPlace);
    const auto FindPart = [&](uint32_t kind, uint32_t name) { return Call(ctx, base, widget_find_child, screen, kind, name); };
    const auto ShowPart = [&](uint32_t name, bool isSeen) {
        if (const uint32_t part = FindPart(widgets::kGroup, name); part != 0)
            Call(ctx, base, widget_set_visible, part, isSeen ? 1u : 0u);
    };
    const uint32_t details = FindPart(widgets::kGroup, menu::kFileInfoBlock), fileList = FindPart(widgets::kList, menu::kSidebar);
    const uint32_t files = fileList != 0 ? Call(ctx, base, list_widget_get_data, fileList) : 0;
    const uint32_t userOfPage = Call(ctx, base, widget_get_first_controller, screen),
                   isAllowed = Call(ctx, base, user_has_online_account, userOfPage, frame.Address(0));
    Store8(screen + 31501, isAllowed);
    if (True(isAllowed))
    {
        // Ask once more when a shared file has changed, or on the user's own page when the user has changed the list
        if (shareVersion != Load32(screen + 31484)
            || (True(Call(ctx, base, online_file_page_is_own, screen)) && listVersion != Load32(screen + 31496)))
        {
            const uint32_t question = screen + 6936;
            Call(ctx, base, file_request_cancel, question);
            const uint64_t owner = Load64(screen + 6928), asker = Load64(screen + 6920);
            Store32(screen + 6956, 0);
            Store64(screen + 23344, 0);
            Store32(screen + 23352, 0);
            Store64(question + 8, owner);
            Store64(question, asker);
            Store32(screen + 23356, 0);
            Store8(screen + 31500, Load32(screen + 31496) != listVersion ? 1 : 0);
            Store32(screen + 31484, shareVersion);
            Store32(screen + 31496, listVersion);
            Store8(screen + 31480, 1);
        }
        // Take the answer. Without one the note "failed" is shown, and none about what is missing
        Call(ctx, base, online_file_page_take_answer, screen);
        Store8(screen + 31502, Load32(screen + 6952) == 0 && Load32(screen + 23356) == 0 ? 1 : 0);
        ShowPart(menu::kNeedLiveAccount, false);
        ShowPart(menu::kNeedHdd, false);
        ShowPart(menu::kNeedHddAndLiveAccount, false);
        ShowPart(menu::kFailed, Load8(screen + 31502) != 0);
    }
    else
    {
        // The user may not do this: forget the question, and tell what is missing. (The note about both is always shown in the original)
        Call(ctx, base, file_request_cancel, screen + 6936);
        Store64(screen + 23344, 0);
        Store32(screen + 23352, 0);
        Store32(screen + 23356, 0);
        Store8(screen + 31502, 0);
        Store32(screen + 31484, 0);
        ShowPart(menu::kNeedLiveAccount, Load32(frame.Address(0)) == 0);
        ShowPart(menu::kNeedHdd, Load32(frame.Address(0)) == 1);
        ShowPart(menu::kNeedHddAndLiveAccount, true);
        ShowPart(menu::kFailed, false);
    }
    // The lines, the room that is used, and the help
    Call(ctx, base, online_file_page_update_lines, screen);
    Call(ctx, base, shared_files_page_count_space, screen);
    Call(ctx, base, online_file_page_update_help, screen);
    // While the list is fetched, it is hidden behind a note
    const uint32_t isFetched = Load32(screen + 6952) == 0 ? 1 : 0;
    if (const uint32_t list = FindPart(widgets::kList, menu::kSidebar); list != 0)
        CallMethod(ctx, base, list, 32, isFetched);
    ShowPart(menu::kInProgress, Load32(screen + 6952) != 0);
    // Some parts are only for the owner of the files, others for everybody else
    const auto IsOwner = [&] {
        Call(ctx, base, screen_get_account, screen);
        const uint64_t account = ctx.r3.u64;
        return account != 0 && account == Load64(screen + 6928);
    };
    ShowPart(menu::kOwner, IsOwner());
    ShowPart(menu::kNotOwner, !IsOwner());
    // The details of the file that is lit
    if (fileList != 0 && files != 0 && int32_t(CallMethod(ctx, base, files, 20)) > 0)
    {
        // The page was opened for a certain map: light its line, once
        const uint32_t mapToLight = Load32(kMapToLight);
        Store32(frame.Address(0), kNone);
        if (mapToLight != kNone && Load32(screen + 6952) == 0)
        {
            Call(ctx, base, list_go_to_data_line, screen, fileList, mapToLight, 0u, 0u);
            Store32(kMapToLight, kNone);
        }
        // The picture of its map
        const uint32_t readNumber = Load32(Load32(files) + 44), line = Call(ctx, base, menu_list_get_data_line, fileList);
        if (!True(CallIndirect(ctx, base, readNumber, files, line, menu::kMapId, frame.Address(0))))
            Store32(frame.Address(0), kNone);
        if (details != 0)
        {
            const uint32_t mapPicture = Call(ctx, base, widget_find_child, details, widgets::kPicture, names::kMap);
            if (mapPicture != 0)
            {
                const uint32_t lineNow = Call(ctx, base, menu_list_get_data_line, fileList);
                Call(ctx, base, picture_widget_show_line, mapPicture, files, lineNow);
            }
        }
    }
    return Call(ctx, base, record_page_update, screen, time);
})

// Are the files on this page those of the user who looks at them?
//   In:  r3 screen: the page {.., +6928 whose files, an account of 8 bytes}
//   Out: r3 = 1 or 0
H3_REPLACE_INT(824B18E0, online_file_page_is_own, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Who looks at the page? 0: nobody is signed in
    Call(ctx, base, screen_get_account, screen);
    const uint64_t account = ctx.r3.u64;
    return account != 0 && account == Load64(screen + 6928) ? 1 : 0;
})

// Gives a number about a line of a list of stored files, for a picture or a text in the menu.
//   In:  r3 list: the list {.., +208 the files, 536 bytes each, .., +81216 how many}
//        r4 line: which line
//        r5 which: the name of the number: "type", or one that the file itself knows
//        r6 number: where to put it
//   Out: r3 = 1 if there is such a number
H3_REPLACE_INT(824B2A68, stored_file_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, which = ctx.r5.u32, number = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Is there such a line at all?
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 81216)))
        return 0;
    // The kind of file: all kinds of rules count as one
    if (which == menu::kType)
    {
        const uint32_t fileOffset = line * 536;
        const uint32_t fileAt = fileOffset + list;
        const uint32_t fileGroup = Call(ctx, base, stored_kind_get_group, Load32(fileAt + 744));
        Store32(number, fileGroup);
        return 1;
    }
    const uint32_t fileOffset2 = line * 536;
    const uint32_t fileAt = fileOffset2 + list;
    return Call(ctx, base, stored_file_get_number_for_text, fileAt + 560, which, number);
})
