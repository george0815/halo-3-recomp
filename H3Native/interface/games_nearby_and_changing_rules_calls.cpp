// Functions for the page with the games that others nearby have open, for the page where one changes the rules of a game, and for some
// small pages.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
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
namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821C2950, game_rules_copy_as_kind);
H3_GAME_FUNCTION(821E0460, player_look_is_valid);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E7D88, stored_file_create_begin);
H3_GAME_FUNCTION(821E8578, rules_kind_to_stored_kind);
H3_GAME_FUNCTION(822659A8, record_set_wide_name);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823B0B28, session_get_player_limit);
H3_GAME_FUNCTION(823B0B80, session_set_player_limit);
H3_GAME_FUNCTION(823B2110, session_is_closed);
H3_GAME_FUNCTION(82402B40, nearby_game_get_by_index);
H3_GAME_FUNCTION(82402BC0, nearby_games_begin_search);
H3_GAME_FUNCTION(82402D88, game_search_dispose);
H3_GAME_FUNCTION(824796B0, lobby_count_all_players);
H3_GAME_FUNCTION(82479710, lobby_set_who_may_join);
H3_GAME_FUNCTION(824797F8, lobby_join_game);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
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
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(82486668, screen_set_lit_part);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824A0BA0, server_squad_get_description);
H3_GAME_FUNCTION(824AD220, forge_page_store_map);
H3_GAME_FUNCTION(824AD4F0, forge_page_ask_for_name);
H3_GAME_FUNCTION(824D2A58, nearby_page_open_details);
H3_GAME_FUNCTION(824D2DE0, player_limit_page_update_lines);
H3_GAME_FUNCTION(824D3340, choice_list_get_choice);
H3_GAME_FUNCTION(824D36C0, rule_page_message_new);
H3_GAME_FUNCTION(824D3E60, rule_page_set);
H3_GAME_FUNCTION(824D5A10, rule_page_can_open_line);
H3_GAME_FUNCTION(824D5CB0, rule_page_use_rules);
H3_GAME_FUNCTION(824D5ED8, rule_page_go_back);
H3_GAME_FUNCTION(824D6468, rule_page_show_storing);
H3_GAME_FUNCTION(824D6500, rule_page_can_store);
H3_GAME_FUNCTION(824D6568, rule_page_get_value_text);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2DE8, list_widget_choose_by_number);
H3_GAME_FUNCTION(824E32E0, list_widget_find_line);
H3_GAME_FUNCTION(824F4198, rules_menu_get_definition);
H3_GAME_FUNCTION(824F47A0, rules_menu_find_setting);
H3_GAME_FUNCTION(824F4908, rules_menu_find_group);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kSearchingPages = 0x8280A2E8;  // how many pages use the search for open games

    constexpr uint32_t kSoundWhenRefused = 364;  // of a page: the sound for "that doesn't work"

    // Functions that lists, their lines and what they show have in common
    constexpr uint32_t kGetNumberOfLine = 20, kSetEnabled = 32, kReadLine = 40, kGetNumber = 44;

    // The page for changing rules: {.., +6792 the rules, .., +8020 the way to the group that is shown, 12 bytes for each step: {kind, +4 the group,
    // +8 the line}, .., +8212 how many steps}
    namespace rule_page
    {
        constexpr uint32_t kRules = 6792, kWay = 8020, kStepSize = 12, kDepth = 8212;
    }
}

// Gives a text for an open game: who leads it, the map, the kind of game, how many players, or what kind of connection it has.
//   In:  r3 list: the list {.., +268 the games' numbers, .., +372 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D1CB8, nearby_list_get_text, {
    constexpr uint32_t kNumberFormat = 0x82054AC8;
    // The texts for the ten kinds of matches, in the order of their numbers from 1 on
    static constexpr uint32_t kKindsOfMatches[] = { names::kCaptureTheFlag, names::kSlayer, names::kOddball, names::kKingOfTheHill,
        names::kSandbox, names::kVip, names::kJuggernaut, names::kTerritories, names::kAssault, names::kInfection };
    // And for who may join
    static constexpr uint32_t kWhoMayJoin[] = { names::kOpen, names::kFriendsOnly, names::kInvitationOnly, names::kClosed };
    const uint32_t textAt = ctx.r6.u32, column = ctx.r5.u32, line = ctx.r4.u32, list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 912);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 372)))
        return 0;
    // The game: {.., +24 its session, +32 who may join, +36 who leads it, .., +162 four numbers of places, .., +196 kind of match, ..,
    // +232 kNone when it is a match, .., +240 the map}
    const uint32_t game = Call(ctx, base, server_squad_get_description, Load32(list + 268 + line * 4));
    const auto IsMatch = [&] { return int32_t(Load32(game + 196)) >= 1 && int32_t(Load32(game + 196)) <= 10; };
    const uint32_t level = frame.Address(0);  // {.., +8 its name}
    const auto FindLevel = [&](uint32_t levels) { return True(Call(ctx, base, level_table_find, Load32(levels), Load32(game + 240), level)); };
    switch (column)
    {
    case menu::kPrivacy:
    {
        if (game == 0)
            return 0;
        const uint32_t openness = Load32(game + 32);
        WriteSharedText(ctx, base, textAt, openness < 4 ? kWhoMayJoin[openness] : names::kUnknown);
        return 1;
    }
    case menu::kPlayers:
    {
        if (game == 0)
            return 0;
        // How many players are there, and how many could be: the places that are taken and those that are free, each of two kinds
        const uint32_t taken = uint32_t(Load16(game + 168)) + uint32_t(Load16(game + 166));
        const uint32_t free1 = SignedShort(game + 162), free = SignedShort(game + 164) + free1;
        Call(ctx, base, wide_text_print_1024, textAt, kNumberFormat, Signed16(taken), Signed16(free + Signed16(taken)));
        return 1;
    }
    case menu::kGame:
        // The campaign with others, or the kind of match
        if (Load32(game + 232) == kNone)
        {
            if (!IsMatch())
                return 0;
            WriteSharedText(ctx, base, textAt, kKindsOfMatches[Load32(game + 196) - 1]);
        }
        else
            WriteSharedText(ctx, base, textAt, menu::kCoop);
        return 1;
    case names::kMap:
        // A level of the campaign, or else a map for matches
        if (!(Load32(game + 232) != kNone && FindLevel(kCampaignLevels)) && !(IsMatch() && FindLevel(kMatchLevels)))
            return 0;
        Call(ctx, base, wchar_string_copy_1024, textAt, level + 8);
        return 1;
    case names::kName:
        if (game == 0)
            return 0;
        Call(ctx, base, wchar_string_copy_1024, textAt, game + 36);
        return 1;
    default:
        return 0;
    }
})

// Gives the looks of the player who leads an open game.
//   In:  r3 list: the list {.., +268 the games' numbers, .., +372 how many}
//        r4 line: which line
//        r5 lookAt: where to put them, 30 bytes
//   Out: r3 = 1 if they are known
// (name unconfirmed)
H3_REPLACE_INT(824D2290, nearby_list_get_look, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, lookAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Only for a line that exists; +316 of a game: how many players are known
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 372)))
        return 0;
    const uint32_t game = Call(ctx, base, server_squad_get_description, Load32(((line + 67) << 2) + list));
    if (game == 0 || Short(game + 316) <= 0)
        return 0;
    const uint32_t look = game + 360;
    const uint32_t isValid = Call(ctx, base, player_look_is_valid, look);
    if (True(isValid))
    {
        // Colors, armor and emblem
        Call(ctx, base, memory_copy, lookAt, look, 30u);
        return 1;
    }
    return 0;
})

// Hands the page with the open games what the message says.
//   In:  r3 message: the message {.., +60, +64 where to search}
//        r4 screen: the page {.., +6792, +6796}
// (name unconfirmed)
H3_REPLACE_INT(824D2330, nearby_message_fill_page, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    Store32(screen + 6792, Load32(message + 60));
    Store32(screen + 6796, Load32(message + 64));
    return ctx.r3.u32;
})

// Opens the page with the open games, and begins to search for them.
//   In:  r3 screen: the page {.., +6792 what to search for, +6796 where: 0, 1 or 2}
// (name unconfirmed)
H3_REPLACE_INT(824D2348, nearby_page_open, {
    constexpr uint32_t kBrowserTitleWord = 0x82054AD4, kNearbyPageFillTitle = 0x824D2C98;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t where = Load32(screen + 6796);
    // 0 the local network, 1 friends, 2 the internet
    uint32_t isOnline = 0;
    if (where >= 1 && (where == 1 || where < 3))
        isOnline = 1;
    Call(ctx, base, screen_open, screen);
    AddFillIn(ctx, base, screen, kBrowserTitleWord, kNearbyPageFillTitle);
    const uint32_t what = Load32(screen + 6792);
    // The first page that needs it: begin to look for games.
    if (int32_t(Load32(kSearchingPages)) <= 0)
    {
        // It finds 25 games at most
        Store32(kNearbyMost, 25);
        Store32(kNearbyKind, what);
        Store32(kNearbyWhere, (uint32_t(uint8_t(isOnline)) != 0 ? 1u : 0u));
        Store32(kNearbyMemory, kStoredListMemory);
    }
    // (If it worked, the original begins the search a second time)
    const uint32_t isRunning = Call(ctx, base, nearby_games_begin_search, firstController);
    if (True(isRunning))
        Store32(kSearchingPages, Load32(kSearchingPages) + 1);
    Store8(kNearbyIsReady, isRunning);
    uint32_t answer = isRunning;
    if (True(isRunning))
        return Call(ctx, base, nearby_games_begin_search, firstController);
    return answer;
})

// Closes the page with the open games, and ends the search if nobody else needs it.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824D2470, nearby_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t closed = Call(ctx, base, screen_close_and_free, screen);
    // This page never began a search
    if (Load8(kNearbyIsReady) == 0)
        return closed;
    // Was it the last page that needs the search?
    const uint32_t users = Load32(kSearchingPages);
    const uint32_t usersLeft = users - 1;
    Store32(kSearchingPages, usersLeft);
    uint32_t answer = closed;
    if (int32_t(usersLeft) <= 0)
    {
        const uint32_t ended = Call(ctx, base, game_search_dispose);
        Store32(kNearbyMost, 0);
        Store32(kNearbyMemory, 0);
        answer = ended;
    }
    Store8(kNearbyIsReady, 0);
    return answer;
})

// Makes the list with the open games.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824D24E8, nearby_page_make_list, {
    constexpr uint32_t kGameListFunctions = 0x82054BD0, kGameListBegin = 0x82054BD4;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 376u);
    if (list == 0)
        return 0;
    // {functions, +4 name, .., +264 .., +268 the numbers of 25 games, +368 .., +372 how many}
    Store32(list, kGameListFunctions);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list + 368, 0);
    Store32(list + 372, 0);
    const uint32_t isMade = CallIndirect(ctx, base, Load32(kGameListBegin), list, menu::kGameBrowser);
    return KeepList(ctx, base, screen, list, isMade);
})

// Keeps the page with the open games up to date: signs show which of them one can join.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824D25C0, nearby_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The lines of the list, and the list on the screen
    // Each line that can be seen
    const uint32_t data = FindList(screen, menu::kGameBrowser);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kGameBrowser);
    if (data != 0 && list != 0)
    {
        const uint32_t childByType = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine);
        if (childByType != 0)
        {
            uint32_t line = childByType;
            // The picture and the sign of each line.
            do
            {
                const uint32_t picture = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kBaseColor);
                const uint32_t sign = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kBaseColorHilite);
                const uint32_t lineNumber = CallMethod(ctx, base, line, 20);
                Store32(frame.Address(0), 0);
                if (picture != 0 && sign != 0)
                {
                    const uint32_t hasLook = CallMethod(ctx, base, data, 44, lineNumber, 252u, frame.Address(0));
                    if (True(hasLook))
                    {
                        // The leader's color is only shown for a line with a game
                        Call(ctx, base, widget_set_visible, picture, (Load32(frame.Address(0)) != 0 ? 1u : 0u));
                        Call(ctx, base, widget_set_visible, sign, (Load32(frame.Address(0)) != 0 ? 1u : 0u));
                    }
                }
                line = Call(ctx, base, widget_get_next_line, line, 1u);
            } while (line != 0);
        }
    }
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// A line of the page with the games nearby was pressed: joins that game, if there is room.
//   In:  r3 the page
//        r5 the name of the list; r6 the list on the page; r7 what the list shows
//   Out: r3 = 1 if the press was used
// (name unconfirmed)
H3_REPLACE_INT(824D2900, nearby_page_press_line, {
    constexpr uint32_t kMostPlayers = 16, kClose = 192;
    const uint32_t page = ctx.r3.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    if (listName != menu::kGameBrowser)
        return 0;
    // Which game does the line stand for? It may have gone in the meantime
    const uint32_t numberAt = frame.Address(0), line = CallMethod(ctx, base, list, kGetNumberOfLine);
    if (line == kNone || !True(CallMethod(ctx, base, data, kReadLine, line, numberAt, 4u)) || Load32(numberAt) == kNone)
        return 1;
    const uint32_t number = Load32(numberAt);
    if (Load8(kNearbyIsReady) == 0 || Call(ctx, base, nearby_game_get_by_index, number) == 0)
        return 1;
    // {.., +24 its session, .., +102, +110 and +146 what is needed to get into it, .., +316 (short) how many players it has}
    const uint32_t game = Call(ctx, base, server_squad_get_description, number);
    if (game == 0)
        return 1;
    if (Short(game + 316) < int32_t(kMostPlayers) && Load32(game + 24) != 0)
    {
        Call(ctx, base, lobby_join_game, 0u, Load32(game + 24), game + 102, game + 110, game + 146);
        CallMethod(ctx, base, page, kClose, 0u, 1u);
    }
    else
        // It is full, or can't be joined
        Call(ctx, base, menu_play_sound, 0u, Load32(page + kSoundWhenRefused));
    return 1;
})

// Opens the page that shows more about the lit game.
//   In:  r3 screen: the page {.., +216 the lit line, .., +220 nothing can be lit}
//        r4 controller: the user
// (name unconfirmed)
H3_REPLACE_INT(824D2A58, nearby_page_open_details, {
    constexpr uint32_t kGameDetailsRequest = 0x82050278;
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(screen + 220) != 0)
        return screen;
    const uint32_t line = Load32(screen + 216);
    if (line == 0)
        return screen;
    // Is the light on a line of the list?
    const uint32_t list = Call(ctx, base, widget_find_own_list, line);
    const uint32_t button = Load32(line + 8) != 5 ? 0 : line;
    if (list == 0)
        return 0;
    if (button == 0)
        return list;
    const uint32_t canPress = CallMethod(ctx, base, button, 28, controller);
    if (!True(canPress))
        return canPress;
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    if (data == 0)
        return 0;
    if (Load32(list + 64) != menu::kGameBrowser)
        return data;
    const uint32_t lineNumber = CallMethod(ctx, base, button, 20);
    if (lineNumber == kNone)
        return lineNumber;
    // Which game belongs to the lit line?
    const uint32_t hasNumber = CallMethod(ctx, base, data, 40, lineNumber, frame.Address(0), 4u);
    if (!True(hasNumber))
        return hasNumber;
    const uint32_t number = Load32(frame.Address(0));
    if (number == kNone)
        return hasNumber;
    uint32_t answer = hasNumber;
    uint32_t isThere = 0;
    // It may be gone in the meantime.
    if (Load8(kNearbyIsReady) != 0)
    {
        const uint32_t byIndex = Call(ctx, base, nearby_game_get_by_index, number);
        if (byIndex != 0)
            isThere = 1;
        answer = byIndex;
    }
    if (!True(isThere))
        return answer;
    // Open the page with the details of the game.
    const uint32_t game = Call(ctx, base, server_squad_get_description, number);
    if (game == 0)
        return 0;
    // Take memory for it; without memory it is left out
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 5128u);
    if (message == 0)
        return 0;
    const uint32_t above = Load32(screen + 64);
    const uint32_t window = Call(ctx, base, screen_get_window, screen);
    Call(ctx, base, screen_request_construct, message, menu::kGameDetails, controller, window, above);
    // The new page gets a copy of all that is known about the game
    Store32(message + 60, 0);
    Store32(message, kGameDetailsRequest);
    Call(ctx, base, memory_copy, message + 64, game, 5064u);
    Store32(message + 48, Load32(screen + 200));
    return Call(ctx, base, menu_message_post, message);
})

// X was pressed on the page with the open games: shows more about the lit one.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D2C18, nearby_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
    {
        const uint32_t childByKey = Call(ctx, base, ui_find_child_by_key, screen, menu::kGameBrowser, frame.Address(0));
        // Button 2 is X
        if (childByKey != 0 && Load32(event + menu_events::kButton) == menu_events::kX)
            Call(ctx, base, nearby_page_open_details, screen, Load32(event + menu_events::kController));
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// Writes where the page searches for games.
//   In:  r3 screen: the page {.., +6796 where: 0, 1 or 2}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 to r9: only handed on
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D2C98, nearby_page_fill_title, {
    // The titles for the three places where the page can search: the local network, friends, the internet
    static constexpr uint32_t kTitles[] = { menu::kSystemLinkGames, menu::kFriendsGames, menu::kXboxLiveGames };
    constexpr uint32_t kMostLetters = 1024;
    const uint32_t seventh = ctx.r9.u32, sixth = ctx.r8.u32, fifth = ctx.r7.u32, fourth = ctx.r6.u32;
    const uint32_t size = ctx.r5.u32, text = ctx.r4.u32, screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2064);
    const uint32_t where = Load32(screen + 6796), title = frame.Address(0);
    Store16(title, 0);
    if (where >= 3)
        return 0;
    // A page's function 31 (124 / 4) gives a text by its name
    const uint32_t hasText = CallMethod(ctx, base, screen, 124, kTitles[where], title, fourth, fifth, sixth, seventh, 0u);
    // Copy it, as far as there is room
    if (uint32_t(uint8_t(hasText)) == 1)
        Call(ctx, base, ustrncpy, text, title, size > kMostLetters ? kMostLetters : size);
    return hasText;
})

// Makes the piece of text that the page for the most players fills in.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824D2D58, player_limit_page_make_fill_in, {
    constexpr uint32_t kPartySizeWord = 0x82054C40, kLobbyGetNumberText = 0x824D3198;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The word "<party_size>" in its text is replaced with the number
    Call(ctx, base, screen_open, screen);
    return AddFillIn(ctx, base, screen, kPartySizeWord, kLobbyGetNumberText);
})

// On the page for the most players that a lobby takes: shows which numbers can be chosen (not fewer than there are players already), and fills the
// lines up to the one that counts now, like a bar.
//   In:  r3 the page {.., +64 its name, which its list has, too}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(824D2DE0, player_limit_page_update_lines, {
    constexpr uint32_t kNobody = kNone, kMostPlayers = 16;  // the lowest number: nobody can join any more
    const uint32_t page = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t name = Load32(page + 64), list = Call(ctx, base, widget_find_child, page, widgets::kList, name), numberAt = frame.Address(0);
    // Each line stands for a number of players; the first one for nobody, which closes the lobby
    if (list == 0)
        return 0;
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0; line = Call(ctx, base, widget_get_next_line,
        line, 1u))
    {
        uint32_t canBeChosen = 0, isFilled = 0;
        if (True(CallMethod(ctx, base, data, kGetNumber, CallMethod(ctx, base, line, kGetNumberOfLine), name, numberAt)))
        {
            // A number can't be chosen when there are more players in the lobby already
            const uint32_t number = Load32(numberAt);
            if (number == kNobody || (int32_t(number) >= int32_t(Call(ctx, base, lobby_count_all_players))
                && int32_t(number) <= int32_t(kMostPlayers)))
                canBeChosen = 1;
            // The lines up to the chosen one are drawn as filled
            const uint32_t ownLine = CallMethod(ctx, base, line, kGetNumberOfLine);
            isFilled = int32_t(ownLine) < int32_t(Call(ctx, base, menu_list_get_data_line, list)) ? 1 : 0;
        }
        CallMethod(ctx, base, line, kSetEnabled, canBeChosen);
        Call(ctx, base, widget_set_alternative_look, line, isFilled);
    }
    return 0;
})

// Keeps the page for the most players up to date.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824D2F30, player_limit_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, player_limit_page_update_lines, screen);
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// Opens the page for the most players in the lobby, with the number that counts now lit.
//   In:  r3 screen: the page {.., +64 its name, also the list's}
// (name unconfirmed)
H3_REPLACE_INT(824D2F78, player_limit_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open_with_script, screen);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, Load32(screen + 64));
    uint32_t data = 0;
    if (list != 0)
        data = Call(ctx, base, list_widget_get_data, list);
    // First: which numbers can be chosen?
    const uint32_t lastLine = Call(ctx, base, player_limit_page_update_lines, screen);
    uint32_t answer = lastLine;
    if (list != 0 && data != 0)
    {
        // A closed lobby has the line kNone, "nobody can join"
        const uint32_t isClosed = Call(ctx, base, session_is_closed);
        uint32_t limit = 0;
        if (True(isClosed))
            limit = kNone;
        else
            limit = Call(ctx, base, session_get_player_limit);
        // Put the light on the line with that number
        const uint32_t isFound = Call(ctx, base, list_widget_choose_by_number, list, menu::kMaximumPartySize, limit, 0u);
        answer = isFound;
        if (True(isFound))
        {
            const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
            const uint32_t line = Call(ctx, base, list_widget_find_line, list, dataLine);
            return Call(ctx, base, screen_set_lit_part, screen, line, 1u, 1u);
        }
    }
    return answer;
})

// A was pressed on the page for the most players: the lit number counts from now on.
//   In:  r3 screen: the page {.., +64 its name, .., +216 the lit line, .., +220 nothing can be lit}
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D3040, player_limit_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kA)
    {
        if (Load8(screen + 220) != 0)
            return 1;
        const uint32_t line = Load32(screen + 216);
        // Only if a line has the light.
        if (line == 0 || Load32(line + 8) != 5)
            return 1;
        const uint32_t list = Call(ctx, base, widget_find_own_list, line);
        if (list == 0)
            return 1;
        const uint32_t data = Call(ctx, base, list_widget_get_data, list);
        // Take the number over and go back.
        if (data == 0)
            return 1;
        const uint32_t canPress = CallMethod(ctx, base, line, 28);
        if (!True(canPress))
            return 1;
        const uint32_t functions = Load32(data);
        const uint32_t listName = Load32(screen + 64);
        Store32(frame.Address(0), kNone);
        const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
        const uint32_t hasLimit = CallIndirect(ctx, base, Load32(functions + 44), data, dataLine, listName,
            frame.Address(0));
        if (!True(hasLimit))
            return 1;
        // The line "nobody can join" closes the lobby (1); a number opens it (0)
        if (Load32(frame.Address(0)) == kNone)
        {
            Call(ctx, base, lobby_set_who_may_join, 1u);
            CallMethod(ctx, base, screen, 192, 0u, 1u);
            return 1;
        }
        Call(ctx, base, lobby_set_who_may_join, 0u);
        const uint32_t limit = Load32(frame.Address(0));
        // Function 48 (192 / 4) of a page closes it
        if (int32_t(limit) > 0 && int32_t(limit) <= 16)
            Call(ctx, base, session_set_player_limit, limit);
        CallMethod(ctx, base, screen, 192, 0u, 1u);
        return 1;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// Gives the number that a choice for a rule stands for.
//   In:  r3 the list
//        r4 line: which line
//        r5 column: which column; only 266
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D31F0, choice_list_get_value, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    if (column != names::kValue)
        return 0;
    const uint32_t choice = Call(ctx, base, choice_list_get_choice, list, line);
    // A choice: {.., +1 0 = a number, 1 = a text, +4 the number, +8 text of the value, +12 name, +16 description}, 20 bytes
    if (choice != 0 && Load8(choice + 1) == 0)
    {
        Store32(numberAt, Load32(choice + 4));
        return 1;
    }
    return 0;
})

// Gives the name of a text for a choice: its value, its name or its description.
//   In:  r3 the list
//        r4 line: which line
//        r5 column: which column: 266 the value, 668 the name, 670 the description
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D3260, choice_list_get_text_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // A choice: {.., +1 0 = a number, 1 = a text, +4 the number, +8 text of the value, +12 name, +16 description}, 20 bytes
    const uint32_t choice = Call(ctx, base, choice_list_get_choice, list, line);
    if (choice == 0)
        return 0;
    if (column == names::kValue)
    {
        // Only a choice whose value is a text (1), not a number (0)
        if (Load8(choice + 1) == 1)
        {
            Store32(nameAt, Load32(choice + 8));
            return 1;
        }
    }
    else
    {
        if (column == names::kName)
        {
            Store32(nameAt, Load32(choice + 12));
            return 1;
        }
        if (column == names::kDescription)
        {
            // +16 its description, +12 its name
            Store32(nameAt, Load32(choice + 16));
            return 1;
        }
    }
    return 0;
})

// How many choices there are for a rule.
//   In:  r3 list: the list {.., +268 which rule}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824D32E8, choice_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t ruleTexts = Call(ctx, base, rules_menu_get_definition);
    if (ruleTexts == 0)
        return 0;
    const uint32_t rule = Call(ctx, base, rules_menu_find_setting, ruleTexts, Load32(list + 268));
    if (rule != 0)
        return Load32(rule + 12);
    return 0;
})

// Gives the data of a choice for a rule.
//   In:  r3 list: the list {.., +268 which rule}
//        r4 line: which line
//   Out: r3 = its address, 20 bytes, or 0
// (name unconfirmed)
H3_REPLACE_INT(824D3340, choice_list_get_choice, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The designers' tag with all rules: each rule has its choices {.., +12 how many, +16 the choices, 20 bytes each}
    const uint32_t ruleTexts = Call(ctx, base, rules_menu_get_definition);
    if (ruleTexts == 0)
        return 0;
    const uint32_t rule = Call(ctx, base, rules_menu_find_setting, ruleTexts, Load32(list + 268));
    if (rule != 0 && int16_t(line) >= 0 && int16_t(line) < int32_t(Load32(rule + 12)))
        return Signed16(line) * 20 + Load32(rule + 16);
    return 0;
})

// Copies the data of a line on the page for the rules.
//   In:  r3 list: the list {.., +276 which group of rules}
//        r4 line: which line
//        r5 to: where to put it
//        r6 size: how many bytes fit, must be 60
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D33C0, rule_list_get_data, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, to = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t group = Load32(list + 276);
    uint32_t groupData = 0;
    // There are 217 groups of rules
    if (int32_t(group) >= 0 && int32_t(group) < 217)
    {
        const uint32_t definition = Call(ctx, base, rules_menu_get_definition);
        if (definition != 0)
            groupData = Call(ctx, base, rules_menu_find_group, definition, group);
    }
    // A group: {.., +8 how many lines, +12 the lines, 60 bytes each}
    if (to == 0 || size != 60 || groupData == 0 || int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(groupData + 8)))
        return 0;
    Call(ctx, base, memory_copy, to, line * 60 + Load32(groupData + 12), 60u);
    return 1;
})

// How many lines the page for the rules has.
//   In:  r3 list: the list {.., +276 which group of rules}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824D3660, rule_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t group = Load32(list + 276);
    // There are 217 groups of rules
    if (int32_t(group) < 0 || int32_t(group) >= 217)
        return 0;
    const uint32_t definition = Call(ctx, base, rules_menu_get_definition);
    if (definition == 0)
        return 0;
    const uint32_t groupData = Call(ctx, base, rules_menu_find_group, definition, group);
    if (groupData != 0)
        return Load32(groupData + 8);
    return 0;
})

// Makes the message that opens the page for the rules. The last four values come over the stack.
//   In:  r3 message: the message {.., +60 the rules, .., +672 the rules from before, .., +1284, +1288, +1292 the group, +1296 the way to
//          it, .., +1488 how deep it is, +1492 the screen's name}
//        r5 controller: the user
//        r6 place: where on the screen
//        r7 above: the screen it is for
//        r8 the rules
//        r9 oldRules: the rules from before
//        r10 kind: the first number for the group
// (name unconfirmed)
H3_REPLACE_INT(824D36C0, rule_page_message_new, {
    constexpr uint32_t kRulePageRequest = 0x82054DA8;
    const uint32_t depth = Load32(ctx.r1.u32 + 108);
    const uint32_t way = Load32(ctx.r1.u32 + 100);
    const uint32_t line = Load32(ctx.r1.u32 + 92);
    const uint32_t group = Load32(ctx.r1.u32 + 84);
    const uint32_t message = ctx.r3.u32, controller = ctx.r5.u32, place = ctx.r6.u32, above = ctx.r7.u32, rules = ctx.r8.u32;
    const uint32_t oldRules = ctx.r9.u32, kind = ctx.r10.u32;
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, screen_request_construct, message, menu::kGameOptions, controller, place, above);
    Store32(message, kRulePageRequest);
    Store32(message + 60, 0);
    const uint32_t rulesInside = message + 64;
    // The rules as they are now, and as they were.
    Call(ctx, base, memory_fill, rulesInside, 0u, 608u);
    Call(ctx, base, memory_fill, rulesInside, 0u, 608u);
    Store32(message + 672, 0);
    const uint32_t oldRulesInside = message + 676;
    Call(ctx, base, memory_fill, oldRulesInside, 0u, 608u);
    Call(ctx, base, memory_fill, oldRulesInside, 0u, 608u);
    // Which page of which group it is, and the line that is lit there
    Store32(message + 1284, kind);
    Store32(message + 1288, group);
    Store32(message + 1292, line);
    const uint32_t wayCopy = message + 1296;
    Call(ctx, base, memory_fill, wayCopy, 0u, 192u);
    // The page that it lies above, and how many pages are open already
    Store32(message + 1492, above);
    const uint32_t depthNumber = depth;
    Store32(message + 1488, depthNumber);
    const uint32_t rulesNow = message + 60;
    Call(ctx, base, game_rules_copy_as_kind, rulesNow, rules);
    const uint32_t rulesBefore = message + 672;
    Call(ctx, base, game_rules_copy_as_kind, rulesBefore, oldRules);
    const uint32_t wayToCopy = way;
    // The way through the pages that led here.
    if (wayToCopy != 0)
    {
        const uint32_t groupNumber = Load32(message + 1288);
        if (int32_t(groupNumber) >= 0 && int32_t(groupNumber) < 217)
        {
            // There can be 16 pages one above the other, 12 bytes for each: {kind, group, line}
            if (int32_t(depthNumber) >= 0 && depthNumber < 16)
            {
                Call(ctx, base, memory_copy, wayCopy, wayToCopy, depthNumber * 12);
                return message;
            }
            Store32(message + 1488, 15);
            return message;
        }
    }
    Call(ctx, base, memory_fill, wayCopy, kNone, 192u);
    return message;
})

// Hands the page for the rules what the message says.
//   In:  r3 message: the message {.., +60 the rules, .., +672 the rules from before, .., +1284, +1288, +1292, +1296 the way, .., +1488
//          how deep, +1492 the screen's name}
//        r4 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824D3820, rule_page_message_fill_page, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The ninth value goes over the stack
    const uint32_t depth = Load32(message + 1488);
    const uint32_t line = Load32(message + 1292);
    const uint32_t group = Load32(message + 1288);
    const uint32_t kind = Load32(message + 1284);
    Store32(frame.Address(4), Load32(message + 1492));
    return Call(ctx, base, rule_page_set, screen, message + 60, message + 672, kind, group, line, message + 1296, depth);
})

// Makes the two pieces of text that the page for the rules fills in.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824D3A98, rule_page_make_fill_ins, {
    constexpr uint32_t kCurrentValueWord = 0x82054D64, kCurrentNameWord = 0x82054D84, kRulePageFillValue = 0x824D66B8, kRulePageFillName = 0x824D66C8;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Two words of its texts are replaced: the value of the lit rule, and its name
    Call(ctx, base, screen_open, screen);
    AddFillIn(ctx, base, screen, kCurrentValueWord, kRulePageFillValue);
    return AddFillIn(ctx, base, screen, kCurrentNameWord, kRulePageFillName);
})

// Makes the lists for the page for changing rules: one with the rules of the group that is shown, and for each of them that has choices a list with
// those.
//   In:  r3 the page
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824D3B80, rule_page_make_lists, {
    // {functions, .., +268 the rules, +272 the kind, +276 the group}, and {functions, .., +268 the name of the rule}
    constexpr uint32_t kRuleListFunctions = 0x82054EF0, kChoiceListFunctions = 0x82054E80, kBegin = 4;  // function 1 of each of them
    constexpr uint32_t kRuleListSize = 280, kChoiceListSize = 272, kGetLineCount = 20, kMostSteps = 16;
    const uint32_t page = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, screen_make_lists, page);
    const uint32_t rules = Call(ctx, base, menu_memory_allocate, kRuleListSize);
    if (rules == 0)
        return 0;
    // The last step of the way says which group is shown
    const uint32_t depth = Load32(page + rule_page::kDepth), step = page + rule_page::kWay + depth * rule_page::kStepSize;
    Store32(rules + 272, depth < kMostSteps ? Load32(step) : kNone);
    Store32(rules + 276, depth < kMostSteps ? Load32(step + 4) : kNone);
    Store32(rules + 4, 0);
    Store32(rules, kRuleListFunctions);
    Store32(rules + 264, 0);
    Store32(rules + 268, page + rule_page::kRules);
    // Without this list the page stays empty
    const uint32_t isMade = CallIndirect(ctx, base, Load32(kRuleListFunctions + kBegin), rules, menu::kGameOptions);
    uint32_t result = KeepList(ctx, base, page, rules, isMade);
    if (!True(isMade))
        return result;
    const uint32_t count = result = CallMethod(ctx, base, rules, kGetLineCount);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        // {.., +12 the page that it leads to, .., +28 the group that it leads to, .., +56 the tag with its choices}, 60 bytes. Only a line that
        // leads nowhere can have choices
        const uint32_t line = frame.Address(0);
        result = CallMethod(ctx, base, rules, kReadLine, i, line, 60u);
        if (Load32(line + 12) != kNone || Load32(line + 28) != kNone || Load32(line + 56) == kNone)
            continue;
        // {the name of the rule, +4 the name of the list}
        const uint32_t tag = TagData(Load32(line + 56)), choices = Call(ctx, base, menu_memory_allocate, kChoiceListSize);
        result = choices;
        if (choices == 0)
            continue;
        Store32(choices + 4, 0);
        Store32(choices + 264, 0);
        Store32(choices, kChoiceListFunctions);
        Store32(choices + 268, Load32(tag));
        result = KeepList(ctx, base, page, choices, CallIndirect(ctx, base, Load32(kChoiceListFunctions + kBegin), choices, Load32(tag + 4)));
    }
    return result;
})

// Opens the page for the rules, with the line lit that was lit when it was left.
//   In:  r3 screen: the page {.., +8020 the way, 12 bytes for each step, .., +8212 how deep}
// (name unconfirmed)
H3_REPLACE_INT(824D3DC8, rule_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t opened = Call(ctx, base, screen_open_with_script, screen);
    // Which line was lit when the player left this page?
    const uint32_t depth = Load32(screen + 8212);
    if (int32_t(depth) < 0)
        return opened;
    if (depth >= 16)
        return opened;
    const uint32_t line = Load32((depth + 669) * 12 + screen);
    if (line == kNone)
        return opened;
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kGameOptions);
    if (list == 0)
        return 0;
    // Light it again
    return Call(ctx, base, list_go_to_data_line, screen, list, line, 0u, 0u);
})

// Takes over the rules, and the way through the groups that leads to this page. The last value comes over the stack.
//   In:  r3 screen: the page {.., +6792 the rules, .., +7404 the rules from before, .., +8020 the way, .., +8212 how deep, +8216 the
//          screen's name}
//        r4 the rules
//        r5 oldRules: the rules from before
//        r6 kind: the first number for the group
//        r7 group: the group of rules
//        r8 line: the line that is lit
//        r9 the way, 12 bytes for each step, or 0
//        r10 depth: how deep, 0 to 15
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D3E60, rule_page_set, {
    const uint32_t pageAbove = Load32(ctx.r1.u32 + 84);
    const uint32_t screen = ctx.r3.u32, rules = ctx.r4.u32, oldRules = ctx.r5.u32, kind = ctx.r6.u32, group = ctx.r7.u32, line = ctx.r8.u32;
    const uint32_t way = ctx.r9.u32, depth = ctx.r10.u32;
    GuestFrame frame(ctx, base, 64);
    // Remember the rules as they are now and as they were.
    Call(ctx, base, game_rules_copy_as_kind, screen + 6792, rules);
    const uint32_t copied = Call(ctx, base, game_rules_copy_as_kind, screen + 7404, oldRules);
    uint32_t answer = 0;
    // How did the player come here? {kind, group, line} for each page; without a way everything is empty
    if (way == 0)
    {
        const uint32_t wayHere = screen + 8020;
        Call(ctx, base, memory_fill, wayHere, kNone, 192u);
        answer = wayHere;
    }
    else
    {
        answer = copied;
        if (int32_t(depth) >= 0 && depth < 16)
            answer = Call(ctx, base, memory_copy, screen + 8020, way, 192u);
    }
    Store32(screen + 8212, depth);
    Store32(screen + 8216, pageAbove);
    // No more than 16 pages can be open one above the other.
    if (depth >= 16)
    {
        Store32(screen + 8212, 15);
        return answer;
    }
    // This page is the last step
    Store32(depth * 12 + screen + 8020, kind);
    Store32(Load32(screen + 8212) * 12 + screen + 8024, group);
    Store32((Load32(screen + 8212) + 669) * 12 + screen, line);
    return answer;
})

// Stores the changed rules as a new file.
//   In:  r3 screen: the page {.., +6792 the rules, .., +9188 the user, .., +9196 the name for it, .., +70984 the job}
//        r4 name: its name
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(824D4A40, rule_page_store_new, {
    const uint32_t screen = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Can these rules be stored as a file at all?
    const uint32_t fileKind = Call(ctx, base, rules_kind_to_stored_kind, Load32(screen + 6792));
    if (fileKind == kNone)
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveGameVariantFailed, 0u, 0u, 255u, 0u, 1u);
    else
    {
        Store16(screen + 7220, uint32_t(Load16(screen + 7220)) & ~1u);
        Call(ctx, base, record_set_wide_name, screen + 6796, screen + 9196);
        const uint32_t job = Call(ctx, base, stored_file_create_begin, Load32(screen + 9188), name, fileKind, screen + 71000,
            screen + 0x1155C, screen + 0x11560);
        Store32(screen + 70984, job);
        // The console writes the file while the game goes on
        if (job == kNone)
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveGameVariantFailed, 0u, 0u, 255u, 0u, 1u);
        else
        {
            // The job goes on in the background
            Call(ctx, base, rule_page_show_storing, screen, Load32(screen + 9188));
        }
    }
    return 0;
})

// A button was pressed on the page for changing rules: B and Back go one step back, X asks how to store the rules.
//   In:  r3 the page
//        r4 the event, see interface/menu_events.h
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D5B30, rule_page_handle_event, {
    constexpr uint32_t kQuestionSize = 76, kUserFilesSize = 672, kHasFile = 648, kFileKind = 652, kFilePath = 664, kIsOnDevice = 1;
    const uint32_t page = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    // Only a button that was just pressed matters here
    if (Load32(event + menu_events::kInput) != menu_events::kButtonPressed)
        return Call(ctx, base, screen_press_button, page, event);
    const uint32_t button = Load32(event + menu_events::kButton);
    // Back: first out of the opened line, and only then out of the page
    if ((button == menu_events::kB || button == menu_events::kBack) && True(Call(ctx, base, rule_page_can_open_line, page)))
    {
        if (const uint32_t wentBack = Call(ctx, base, rule_page_go_back, page, Load32(event + menu_events::kController)); True(wentBack))
            return wentBack;
    }
    // X: store the rules under a name
    else if (button == menu_events::kX && True(Call(ctx, base, rule_page_can_store, Load32(page + rule_page::kRules))))
    {
        // Do the rules come from a file that is still there? Then the question is another one: it could be written over
        const uint32_t options = Call(ctx, base, game_state_get_for_reading);
        bool isFileThere = false;
        if (Load8(options + kHasFile) != 0 && Load32(options + kFileKind) == kIsOnDevice)
        {
            const uint32_t files = kStoredFiles + Load32(event + menu_events::kController) * kUserFilesSize;
            const uint32_t file = Call(ctx, base, file_reference_make, frame.Address(0), options + kFilePath, 0u);
            isFileThere = Call(ctx, base, content_catalogue_find_by_path, files, file) != kNone;
        }
        // Without memory there is no question
        if (const uint32_t memory = Call(ctx, base, menu_memory_allocate, kQuestionSize); memory != 0)
        {
            const uint32_t pageName = Load32(page + 64), user = Load32(event + menu_events::kController), window = Call(ctx, base, screen_get_window,
                page);
            const uint32_t question = Call(ctx, base, question_request_construct, memory, user, window, menu::kTopMost,
                isFileThere ? questions::kVariantSaveOptionsDirty : questions::kVariantSaveOptions, pageName);
            if (question != 0)
            {
                Call(ctx, base, menu_message_post, question);
                return 1;
            }
        }
    }
    return Call(ctx, base, screen_press_button, page, event);
})

// Goes back to the group of rules from before; from the first one on it leaves the page.
//   In:  r3 screen: the page {.., +6792 the rules, .., +7404 the rules from before, .., +8016 which choice is open, .., +8020 the way,
//          .., +8212 how deep}
//        r4 controller: the user
//   Out: r3 = 1 if it went back
// (name unconfirmed)
H3_REPLACE_INT(824D5ED8, rule_page_go_back, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t openChoice = Load32(screen + 8016);
    // Only a choice was open
    // There are 621 rules
    if (!(int32_t(openChoice) < 0 || int32_t(openChoice) >= 621))
    {
        Store32(screen + 8016, kNone);
        return 0;
    }
    const uint32_t depth = Load32(screen + 8212);
    if (int32_t(depth) < 0)
        return 1;
    const uint32_t howItCloses = int32_t(depth) <= 0 ? 1 : 3;
    // Close this page; the last one goes another way than those above it
    CallMethod(ctx, base, screen, 192, 1u, howItCloses);
    // Take the last step off the way
    Store32(Load32(screen + 8212) * 12 + screen + 8020, kNone);
    Store32(Load32(screen + 8212) * 12 + screen + 8024, kNone);
    Store32((Load32(screen + 8212) + 669) * 12 + screen, kNone);
    const uint32_t depthBefore = Load32(screen + 8212);
    const uint32_t newDepth = depthBefore - 1;
    Store32(screen + 8212, newDepth);
    if (int32_t(newDepth) >= 0)
    {
        const uint32_t step = (newDepth * 12) + screen;
        const uint32_t kind = Load32(step + 8020);
        const uint32_t group = Load32(step + 8024);
        const uint32_t line = Load32((depthBefore + 668) * 12 + screen);
        // A message opens the page for the group from before
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 1496u);
        if (memory == 0)
            return 1;
        const uint32_t depthNow = Load32(screen + 8212);
        const uint32_t pageAbove = Load32(screen + 8216);
        const uint32_t window = Call(ctx, base, screen_get_window, screen);
        Store32(frame.Address(4), group);
        Store32(frame.Address(12), line);
        Store32(frame.Address(20), screen + 8020);
        Store32(frame.Address(28), depthNow);
        const uint32_t message = Call(ctx, base, rule_page_message_new, memory, 0u, controller, window, pageAbove, screen + 6792,
            screen + 7404, kind);
        if (message == 0)
            return 1;
        Store32(message + 24, 3);
        Call(ctx, base, menu_message_post, message);
        return 1;
    }
    // It was the first one: the changed rules count from now on
    const uint32_t isInactive = Call(ctx, base, session_is_active);
    if (True(isInactive))
    {
        const uint32_t isHost = Call(ctx, base, network_session_is_host);
        if (True(isHost))
            Call(ctx, base, rule_page_use_rules, screen);
        return 1;
    }
    Call(ctx, base, rule_page_use_rules, screen);
    return 1;
})

// Tells whether the rules may be stored: only by the one who leads the lobby.
//   In:  r3 rulesKind: the kind of the rules; 5 = the level editor's can't be
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(824D6500, rule_page_can_store, {
    const uint32_t rulesKind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isInactive = Call(ctx, base, session_is_active);
    if (True(isInactive))
    {
        const uint32_t isHost = Call(ctx, base, network_session_is_host);
        return !True(isHost) || rulesKind == 5 ? 0 : 1;
    }
    return 1 == 0 || rulesKind == 5 ? 0 : 1;
})

// Writes the value of the lit rule.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D66B8, rule_page_fill_value, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, rule_page_get_value_text, screen, 266u, text, size);
})

// Writes the name of the lit rule.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824D66C8, rule_page_fill_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, rule_page_get_value_text, screen, 668u, text, size);
})

// Opens the page that asks the player to wait while something is stored; it is seen for two seconds at least.
//   In:  r3 screen: the page {.., +6792 how long at least, +6796 something is stored}
// (name unconfirmed)
H3_REPLACE_INT(824D66D8, store_wait_page_open, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(screen + 6792, now + 2000);
    const uint32_t isStoring = Load8(kMoviesAreReady) == 0 || Load8(kMovieRuns) == 0 ? 0u : 1u;
    Store8(screen + 6796, isStoring);
    // A short film is running: make the screen dark
    if (!True(isStoring))
        return now;
    Store8(kMenuFadeIsOn, 1);
    StoreFloat(kMenuFade, Real(kOne));
    return now;
})

// Keeps the page up to date that is seen while something is stored; it closes when the picture has faded out.
//   In:  r3 screen: the page {.., +6792 how long at least, +6796 something is stored, +6797 the player wants to go on}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824D6760, store_wait_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    // As long as a short film runs, the two seconds begin again
    if (Load8(kMoviesAreReady) == 0 || Load8(kMovieRuns) == 0)
    {
        if (Load8(screen + 6796) != 0)
        {
            Store8(kMenuFadeIsOn, 0);
            Store8(screen + 6796, 0);
        }
    }
    else
    {
        Store32(screen + 6792, now + 2000);
        Store8(screen + 6796, 1);
    }
    uint32_t helpName = 0;
    // It has waited long enough: B can be used now.
    if (int32_t(now) >= int32_t(Load32(screen + 6792)))
    {
        ShowPart(ctx, base, screen, widgets::kGroup, menu::kInProgress, 0u);
        helpName = menu::kDefaultButtonKey;
    }
    else
    {
        ShowPart(ctx, base, screen, widgets::kGroup, menu::kInProgress, 1u);
        helpName = menu::kEmpty;
    }
    const uint32_t isChanged = Call(ctx, base, screen_change_shown_part, screen, 1u, helpName);
    uint32_t answer = isChanged;
    // The work is done: close the page.
    if (Load8(screen + 6797) == 0 || Real(kMenuFade) != Real(kOne))
        return answer;
    const uint32_t closed = CallMethod(ctx, base, screen, 192, 0u, 1u);
    Store8(screen + 6797, 0);
    Store8(kTestNoticeWasRead, 1);
    return closed;
})

// A or B was pressed while the page to wait is seen: goes on, if two seconds are over.
//   In:  r3 screen: the page {.., +6792 how long at least, .., +6797 the player wants to go on}
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D68C0, store_wait_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    // Button 0 is A, 1 is B
    if (Load8(screen + 6797) == 0 && Load32(event + menu_events::kInput) == menu_events::kButtonPressed
        && Load32(event + menu_events::kButton) < menu_events::kX && int32_t(now) >= int32_t(Load32(screen + 6792)))
    {
        // The screen gets dark; when it is, store_wait_page_update closes the page
        Store8(kMenuFadeIsOn, 1);
        Store8(screen + 6797, 1);
        return 1;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// Opens the page that shows a long text; letters that aren't plain ones are seen as a box.
//   In:  r3 screen: the page {.., +6792 the text, 4096 letters, .., +10888 how many}
// (name unconfirmed)
H3_REPLACE_INT(824D6950, long_text_page_open, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 8208);
    Call(ctx, base, screen_open_with_script, screen);
    const uint32_t textPart = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kMessage);
    uint32_t answer = textPart;
    if (textPart == 0)
        return answer;
    // The text must have an end
    const uint32_t length = Load32(screen + 10888);
    Store16(frame.Address(0), 0);
    if (int32_t(length) >= 0 && length < 4096)
        Store8(length + screen + 6792, 0);
    uint32_t to = frame.Address(0);
    uint32_t left = 4096;
    uint32_t from = screen + 6792;
    // Copy the text letter by letter.
    while (true)
    {
        if (left == 1)
            Store16(to, 0);
        else
        {
            const uint32_t letter = Load8(from);
            if (letter <= 127)
                Store16(to, Signed8(letter));
            else
            {
                // 9633 is the sign of a box
                Store16(to, 9633);
            }
        }
        const uint32_t leftNow = left - 1;
        if (Load8(from) == 0 || int32_t(leftNow) <= 0)
            break;
        to = to + 2;
        left = leftNow;
        from = from + 1;
    }
    // Give it to the part that shows it.
    return CallMethod(ctx, base, textPart, 140, frame.Address(0));
})

// A was pressed on the page with a long text: closes it.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D6A38, long_text_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kA)
    {
        // Close the page (function 48)
        CallMethod(ctx, base, screen, 192, 0u, 1u);
        return 1;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// Opens a page that is seen for two seconds at least.
//   In:  r3 screen: the page {.., +6792 how long at least}
// (name unconfirmed)
H3_REPLACE_INT(824D6AC0, small_wait_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(screen + 6792, now + 2000);
    return now;
})

// A or B was pressed on a small page: closes it.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D6AF8, small_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) < menu_events::kX)
    {
        // Close the page (function 48)
        CallMethod(ctx, base, screen, 192, 0u, 1u);
        return 1;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// The answer on the level editor's page for storing a map: A stores it, B doesn't.
//   In:  r3 screen: the page {.., +6792 the editor's page, +6796 it is stored as a new one}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824D6B80, editor_store_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
    {
        const uint32_t button = Load32(event + menu_events::kButton);
        // 0 is A, 1 is B: B only closes the page
        if (button >= menu_events::kB)
        {
            if (button != menu_events::kB)
                return Call(ctx, base, screen_press_button, screen, event);
            CallMethod(ctx, base, screen, 192, 0u, 1u);
            return 1;
        }
        // The changed map is being stored
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59572, 1);
        // As a new map: first ask the player for a name
        if (Load8(screen + 6796) != 0)
        {
            const uint32_t editorPage = Load32(screen + 6792);
            Call(ctx, base, forge_page_ask_for_name, editorPage, Load32(event + menu_events::kController));
            Store32(editorPage + 6924, kNone);
            Store32(editorPage + 6928, 0);
            CallMethod(ctx, base, screen, 192, 0u, 1u);
            return 1;
        }
        Call(ctx, base, forge_page_store_map, Load32(screen + 6792), event);
        CallMethod(ctx, base, screen, 192, 0u, 1u);
        return 1;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})
