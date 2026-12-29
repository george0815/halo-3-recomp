// Functions for the lobbies (games with own rules, the level editor, films), and for the page where one chooses a map, rules, a list of
// games or a film for them.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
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
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(820909D8, test_version_lacks_matchmaking);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(8219F818, shared_state_set_first_number);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E83E0, stored_kind_to_list_kind);
H3_GAME_FUNCTION(821E99A0, stored_head_make_short);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82281D38, text16_copy_128);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(823B1F10, lobby_set_kind);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(823B52F8, active_session_get_map_variant);
H3_GAME_FUNCTION(8246D680, lobby_stop_countdown);
H3_GAME_FUNCTION(8246DAD8, life_cycle_game_is_running);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(8246F1F0, test_version_lacks_own_games);
H3_GAME_FUNCTION(824790C8, lobby_open_of_kind);
H3_GAME_FUNCTION(824795F8, session_kind_get);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485118, screen_dispose);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B228, menu_part_set_settings);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82491EB0, picture_widget_create_2);
H3_GAME_FUNCTION(824927D8, picture_widget_choose_file);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495168, match_lobby_get_choice_number);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(824A1E00, lobby_get_chosen);
H3_GAME_FUNCTION(824C7E78, chooser_light_group);
H3_GAME_FUNCTION(824C8E60, chooser_place_inner_list);
H3_GAME_FUNCTION(824C9008, chooser_move_part);
H3_GAME_FUNCTION(824C90C8, chooser_open_party_size);
H3_GAME_FUNCTION(824C91C0, chooser_begin_copy);
H3_GAME_FUNCTION(824C93D0, chooser_show_group);
H3_GAME_FUNCTION(824CA320, chooser_get_lit_group);
H3_GAME_FUNCTION(824CA3C8, chooser_begin_delete);
H3_GAME_FUNCTION(824CA5C0, chooser_open_keyboard);
H3_GAME_FUNCTION(824CAB80, chooser_end_waiting);
H3_GAME_FUNCTION(824DA478, search_page_make_list);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824EC0C8, map_file_list_construct);
H3_GAME_FUNCTION(824ECDF0, game_file_construct);
H3_GAME_FUNCTION(824EEA00, film_file_list_construct);
H3_GAME_FUNCTION(824F03F0, map_list_construct);
H3_GAME_FUNCTION(824F0A18, lobby_make_fill_ins);
H3_GAME_FUNCTION(824F0F90, lobby_screen_update);
H3_GAME_FUNCTION(824F1F60, lobby_handle_event);
H3_GAME_FUNCTION(824F2520, lobby_press_line);
H3_GAME_FUNCTION(824F2CA0, lobby_open_rules_page);
H3_GAME_FUNCTION(824F3520, game_list_entry_construct);
H3_GAME_FUNCTION(824F3AE0, network_mode_entries_construct);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kChooserMessage = 0x8204ED94;  // the functions of the message that opens the page for choosing

    // What the page for choosing shows; the page has it at +6792
    enum WhatToChoose : uint32_t { kLevels = 0, kChangedMaps = 2, kRules = 3, kPlaylists = 4, kFilms = 5, kNetworkModes = 7 };

    // The page for choosing
    enum Chooser : uint32_t
    {
        kWhat = 6792, kShownGroup = 6796, kShownList = 6800, kDeleteWork = 6808, kChangeWork = 6812, kCopiedGroup = 6820, kWorkIsDone = 6824,
        kKeyboard = 7132, kNewText = 7136, kNameIsWritten = 7648, kDescriptionIsWritten = 7649, kKindOfFile = 7652,
    };

    // Functions of the lists on the screen, of the data in them, and of a page
    constexpr uint32_t kGetChosenLine = 20, kPageGetText = 124, kPageClose = 192;
    enum DataFunction : uint32_t { kDestroy = 0, kSetUpWithName = 4, kLetGo = 8, kFill = 12, kCountLines = 20, kFirstLine = 24, kNextLine = 28,
        kGetNumber = 44, kGetName = 52, kGetFile = 68, kLeaveOut = 96, kSetUp = 112 };
    // Functions of a file in such a list: 1 stored on this console, 2 of somebody else
    enum FileFunction : uint32_t { kGetPlace = 4, kGetTitle = 12, kGetDescription = 20, kGetHead = 24, kIsBroken = 32 };
    enum FilePlace : uint32_t { kIsOnThisConsole = 1, kIsElsewhere = 2 };

    constexpr uint32_t kUserSize = 2512, kStoredFilesSize = 672;
    constexpr uint32_t kMultiplayer = 819, kLocked = 506, kVariant = 501, kMap = 624, kPlaylist = 627;  // the game's own names (627: "hopper")
    enum ListsOfGames : uint32_t { kListsAreLoading = 1, kListsAreThere = 2, kListsHaveFailed = 3 };          // match_lobby_get_choice_number

    // Which line of a lobby's list was pressed: the name in one of its columns, or kNone. room: 4 bytes for the answer
    uint32_t PressedLine(PPCContext& ctx, uint8_t* base, uint32_t listPart, uint32_t data, uint32_t column, uint32_t room)
    {
        const uint32_t getLine = Load32(Load32(listPart) + kGetChosenLine), functions = Load32(data);
        Store32(room, kNone);
        const uint32_t line = CallIndirect(ctx, base, getLine, listPart);
        return True(CallIndirect(ctx, base, Load32(functions + kGetName), data, line, column, room)) ? Load32(room) : kNone;
    }

    // Opens the page for choosing something, over the lobby. Without memory nothing happens
    void OpenChooser(PPCContext& ctx, uint8_t* base, uint32_t lobby, uint32_t event, WhatToChoose what)
    {
        const uint32_t message = Call(ctx, base, menu_memory_allocate, 64u);
        if (message == 0)
            return;
        const uint32_t above = Load32(lobby + 64), user = Load32(event + menu_events::kController), window = Call(ctx, base, screen_get_window,
            lobby);
        Call(ctx, base, screen_request_construct, message, menu::kPregameSelection, user, window, above);
        Store32(message + 60, what);
        Store32(message, kChooserMessage);
        Store32(message + 48, Load32(lobby + 200));
        Call(ctx, base, menu_message_post, message);
    }

    // Which line of which list has the light when the lobby opens
    void LightFirst(uint32_t lobby, uint32_t line)
    {
        Store32(lobby + 256, line);
        Store32(lobby + 252, menu::kLobbyList);
    }

    // Is the session in the network, so that others can join over the internet? (0, 1 and 2: its three settings there)
    bool IsInNetwork(PPCContext& ctx, uint8_t* base) { return Call(ctx, base, session_kind_get) <= 2; }

    // Hands a text over to the page. A text here has 1024 letters at most
    void GiveText(PPCContext& ctx, uint8_t* base, uint32_t to, uint32_t from, uint32_t letters)
    {
        Call(ctx, base, ustrncpy, to, from, std::min(letters, 1024u));
    }

    // Where a user's stored files are. (The game goes from the user's record back to the number of the user)
    uint32_t StoredFilesOf(uint32_t user) { return kStoredFiles + Divide(user * kUserSize, kUserSize) * kStoredFilesSize; }

    // The file in the lit line of a list, or 0. data: the list's data
    uint32_t LitFile(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t data)
    {
        const uint32_t functions = Load32(data), line = Call(ctx, base, menu_list_get_data_line, list);
        return CallIndirect(ctx, base, Load32(functions + kGetFile), data, line);
    }

    // Deletes a list with data, and gives its memory back
    void DestroyList(PPCContext& ctx, uint8_t* base, uint32_t list)
    {
        CallMethod(ctx, base, list, kDestroy, 0u);
        Call(ctx, base, menu_memory_free, list);
    }

    // Makes the list with what is in one of the groups. what: see WhatToChoose. 0: there is none, or no memory for it.
    // isGood: whether it could be filled
    uint32_t MakeGroupList(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t what, uint32_t group, bool& isGood)
    {
        // Lists that this function sets up itself: their functions, and what is in them
        constexpr uint32_t kRulesListFunctions = 0x82056780, kPlaylistsFunctions = 0x82056D00, kNetworkModesFunctions = 0x82056DE8;
        constexpr uint32_t kStoredRules = 151, kStoredRulesSize = 688, kLists = 32, kListSize = 488;
        const auto User = [&] { return Call(ctx, base, widget_get_first_controller, screen); };
        uint32_t list = 0;
        switch (what)
        {
        case kLevels:
            // The maps that come with the game
            list = Call(ctx, base, menu_memory_allocate, 0x8118u);
            if (list != 0)
                list = Call(ctx, base, map_list_construct, list);
            if (list != 0)
                isGood = True(CallMethod(ctx, base, list, kSetUp, User(), menu::kSubitem, group));
            return list;
        case kChangedMaps:
            // The maps that somebody has changed. A test version without the level editor has none
            if (True(Call(ctx, base, test_version_lacks_campaign)))
                return 0;
            list = Call(ctx, base, menu_memory_allocate, 0x1CC50u);
            if (list != 0)
                list = Call(ctx, base, map_file_list_construct, list);
            if (list != 0)
                isGood = True(CallMethod(ctx, base, list, kSetUp, menu::kSubitem, group, User()));
            return list;
        case kRules:
            // The rules that are stored, 151 at most
            list = Call(ctx, base, menu_memory_allocate, 0x1D108u);
            if (list == 0)
                return 0;
            Store32(list + 4, 0);
            Store32(list + 264, 0);
            Store32(list + 268, 0);
            Store32(list, kRulesListFunctions);
            for (uint32_t i = 0; i < kStoredRules; ++i)
                Call(ctx, base, game_file_construct, list + 272 + i * kStoredRulesSize);
            // Nothing is read yet
            Store32(list + 104160, 0);
            Store32(list + 104164, kNone);
            Store8(list + 104168, 0);
            Store32(list + 104176, kNone);
            Store32(list + 104180, 0);
            Store32(list + 118120, 0);
            Store32(list + 118124, 0);
            Store32(list + 119032, kNone);
            Store32(list + 119036, 1);
            Store32(list + 119040, 0);
            isGood = True(CallMethod(ctx, base, list, kSetUp, menu::kSubitem, group, User()));
            return list;
        case kPlaylists:
            // The lists of games on the internet, 32 at most
            list = Call(ctx, base, menu_memory_allocate, 0x3E18u);
            if (list == 0)
                return 0;
            Store32(list + 4, 0);
            Store32(list + 264, 0);
            Store32(list, kPlaylistsFunctions);
            for (uint32_t i = 0; i < kLists; ++i)
                Call(ctx, base, game_list_entry_construct, list + 272 + i * kListSize);
            Store32(list + 15888, 0);
            isGood = True(CallMethod(ctx, base, list, kSetUp, menu::kSubitem, group));
            return list;
        case kFilms:
            list = Call(ctx, base, menu_memory_allocate, 0x1D5C0u);
            if (list != 0)
                list = Call(ctx, base, film_file_list_construct, list, User(), group);
            if (list != 0)
                isGood = True(CallMethod(ctx, base, list, kSetUpWithName, menu::kSubitem));
            return list;
        case kNetworkModes:
            // Who may join, in three entries. The group 2 has no list
            list = group != 2 ? Call(ctx, base, menu_memory_allocate, 1792u) : 0;
            if (list == 0)
                return 0;
            Store32(list + 4, 0);
            Store32(list + 264, 0);
            Store32(list, kNetworkModesFunctions);
            Call(ctx, base, network_mode_entries_construct, list + 560);
            Store32(list + 1784, 0);
            Store32(list + 1788, screen);
            isGood = True(CallMethod(ctx, base, list, kSetUp, menu::kSubitem, group));
            return list;
        default: return 0;
        }
    }
}

// Always gives the same number.
//   Out: r3 = 0x102B0
// (name unconfirmed)
H3_REPLACE_INT(824C6408, get_fixed_number_c6408, {
    return menu::kHeaderMultiplayer;
})

// Always gives the same number.
//   Out: r3 = 0x102AB
// (name unconfirmed)
H3_REPLACE_INT(824C6418, get_fixed_number_c6418, {
    return menu::kTitleMultiplayer;
})

// Always gives the same number.
//   Out: r3 = 0x102B9
// (name unconfirmed)
H3_REPLACE_INT(824C6428, get_fixed_number_c6428, {
    return menu::kStartMultiplayer;
})

// Always gives the same number.
//   Out: r3 = 0x102B1
// (name unconfirmed)
H3_REPLACE_INT(824C6820, get_fixed_number_c6820, {
    return menu::kHeaderMapeditor;
})

// Always gives the same number.
//   Out: r3 = 0x102AC
// (name unconfirmed)
H3_REPLACE_INT(824C6830, get_fixed_number_c6830, {
    return menu::kTitleMapeditor;
})

// Always gives the same number.
//   Out: r3 = 0x102BA
// (name unconfirmed)
H3_REPLACE_INT(824C6840, get_fixed_number_c6840, {
    return menu::kStartMapeditor;
})

// Always gives the same number.
//   Out: r3 = 0x102AD
// (name unconfirmed)
H3_REPLACE_INT(824C6BD8, get_fixed_number_c6bd8, {
    return menu::kTitleTheater;
})

// A line of the lobby for players from the internet was pressed: opens the page with the lists of games.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C5EA8, matchmaking_lobby_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    if (listName == menu::kLobbyList && PressedLine(ctx, base, listPart, data, menu::kTarget, frame.Address(0)) == kPlaylist)
    {
        if (!IsInNetwork(ctx, base))
        {
            // Searching for a match needs the network: ask whether the lobby may change to it. (The press goes on to the lobby all the same)
            AskQuestion(ctx, base, screen, Load32(event + menu_events::kController), questions::kMatchmakingLobbySwitchToLive, false);
        }
        // Only when the lists of games have come from the internet
        else if (Call(ctx, base, match_lobby_get_choice_number) == kListsAreThere)
        {
            OpenChooser(ctx, base, screen, event, kPlaylists);
            return 1;
        }
    }
    // All other lines are the same in every lobby
    return Call(ctx, base, lobby_press_line, screen, event, listName, listPart, data);
})

// Gives how many players the chosen list of games lets in, if that is known.
//   In:  r3 screen: the page {.., +115052 which list, .., +115056 the numbers}
//   Out: r3 = their address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824C6080, matchmaking_lobby_get_limits, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t listNumber = Load16(screen + 115052);
    if (listNumber == 0xFFFF)
        return 0;
    const uint32_t gameListNumber = Call(ctx, base, session_get_game_list_number);
    if (listNumber == uint32_t(uint16_t(gameListNumber)))
        return screen + 0x1C170;
    return 0;
})

// Makes a picture or a text part for the lobby for players from the internet.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824C60E8, matchmaking_lobby_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == menu::kNightmap)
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

// Writes the name of the chosen list of games, or why there is none.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824C6170, matchmaking_lobby_fill_game_list, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2192);
    const uint32_t gameList = frame.Address(0), itsText = frame.Address(96);
    Store16(itsText, 0);
    const uint32_t state = Call(ctx, base, match_lobby_get_choice_number);
    const bool isInNetwork = IsInNetwork(ctx, base);
    uint32_t hasText = 0;
    // Without a list of games: a text that says why
    if (!isInNetwork || state == 0)
        hasText = CallMethod(ctx, base, screen, kPageGetText, menu::kMatchmakingHopperSwitchOffline, itsText);
    else if (state == kListsHaveFailed)
        hasText = CallMethod(ctx, base, screen, kPageGetText, menu::kMatchmakingHopperSwitchFailedToLoad, itsText);
    else if (state != kListsAreLoading && True(Call(ctx, base, session_find_game_list, Call(ctx, base, session_get_game_list_number), gameList)))
    {
        // Its name stands at its beginning
        Call(ctx, base, wchar_string_copy_1024, itsText, gameList);
        hasText = 1;
    }
    else
        hasText = CallMethod(ctx, base, screen, kPageGetText, menu::kMatchmakingHopperSwitchLoading, itsText);
    if (True(hasText))
        GiveText(ctx, base, text, itsText, size);
    return hasText;
})

// Gives the name of the title of the lobby for games with own rules.
//   In:  r4 isHost: 1 for the one who leads the lobby
//   Out: r3 = the text's name
// (name unconfirmed)
H3_REPLACE_INT(824C63E8, custom_lobby_get_title, {
    const uint32_t isHost = ctx.r4.u32;
    if (True(isHost))
        return menu::kOptionsLeaderMultiplayer;
    return menu::kOptionsMemberMultiplayer;
})

// Makes the two pieces of text that the lobby for games with own rules fills in: the rules and the map.
//   In:  r3 screen: the page {.., +252 which list, +256 which line is lit first}
// (name unconfirmed)
H3_REPLACE_INT(824C6438, custom_lobby_make_fill_ins, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLobbyMultiplayerGameWord = 0x82053E1C, kLobbyMultiplayerMapWord = 0x82053E4C, kCustomLobbyFillRules = 0x824C6788,
                       kLobbyFillMap = 0x824C6AF0;
    Call(ctx, base, lobby_make_fill_ins, screen);
    LightFirst(screen, 4);
    // Words in the texts of the page, and the functions that write what stands there in the end
    AddFillIn(ctx, base, screen, kLobbyMultiplayerGameWord, kCustomLobbyFillRules);
    return AddFillIn(ctx, base, screen, kLobbyMultiplayerMapWord, kLobbyFillMap);
})

// A line of the lobby for games with own rules was pressed: opens the page for the map or for the rules.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C65B0, custom_lobby_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    if (listName == menu::kLobbyList)
        // Two lines open the page for choosing: the rules, and the map
        switch (PressedLine(ctx, base, listPart, data, menu::kTarget, frame.Address(0)))
        {
        case kVariant: OpenChooser(ctx, base, screen, event, kRules); return 1;
        case kMap: OpenChooser(ctx, base, screen, event, kChangedMaps); return 1;
        default: break;
        }
    // All other lines are the same in every lobby
    return Call(ctx, base, lobby_press_line, screen, event, listName, listPart, data);
})

// X was pressed in the lobby for games with own rules: opens the page with the rules; while the game is about to begin, X stops that.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C66F8, custom_lobby_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const bool isAboutToBegin = True(Call(ctx, base, life_cycle_game_is_running));
    // All other buttons are the same in every lobby
    if (Load32(event + menu_events::kInput) != menu_events::kButtonPressed || Load32(event + menu_events::kButton) != menu_events::kX)
        return Call(ctx, base, lobby_handle_event, screen, event);
    // X itself
    const uint32_t user = Load32(event + menu_events::kController);
    if (isAboutToBegin)
        Call(ctx, base, lobby_stop_countdown, user);
    else
        Call(ctx, base, lobby_open_rules_page, screen, user);
    return 1;
})

// Writes the name of the chosen rules.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824C6788, custom_lobby_fill_rules, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t itsText = frame.Address(0);
    Store16(itsText, 0);
    // The rules have their name at +20
    if (const uint32_t rules = Call(ctx, base, active_session_get_rules); rules != 0)
        Call(ctx, base, wchar_string_copy_1024, itsText, rules + 20);
    GiveText(ctx, base, text, itsText, size);
    return 1;
})

// Gives the name of the title of the level editor's lobby.
//   In:  r4 isHost: 1 for the one who leads the lobby
//   Out: r3 = the text's name
// (name unconfirmed)
H3_REPLACE_INT(824C6800, editor_lobby_get_title, {
    const uint32_t isHost = ctx.r4.u32;
    if (True(isHost))
        return menu::kOptionsLeaderMapeditor;
    return menu::kOptionsMemberMapeditor;
})

// Makes the piece of text that the level editor's lobby fills in: the map.
//   In:  r3 screen: the page {.., +252 which list, +256 which line is lit first}
// (name unconfirmed)
H3_REPLACE_INT(824C6850, editor_lobby_make_fill_in, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kLobbyMapeditorMapWord = 0x82053F6C, kLobbyFillMap = 0x824C6AF0;
    Call(ctx, base, lobby_make_fill_ins, screen);
    // The word in the texts of the page, and the function that writes the map's name there
    const uint32_t result = AddFillIn(ctx, base, screen, kLobbyMapeditorMapWord, kLobbyFillMap);
    LightFirst(screen, 3);
    return result;
})

// Keeps the level editor's lobby up to date.
//   In:  r3 screen: the page
//        r4 time: the time
// (name unconfirmed)
H3_REPLACE_INT(824C69B0, editor_lobby_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    return Call(ctx, base, lobby_screen_update, screen, time);
})

// A line of the level editor's lobby was pressed: opens the page for the map.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C69B8, editor_lobby_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    if (listName == menu::kLobbyList && PressedLine(ctx, base, listPart, data, menu::kTarget, frame.Address(0)) == kMap)
    {
        OpenChooser(ctx, base, screen, event, kChangedMaps);
        return 1;
    }
    // All other lines are the same in every lobby
    return Call(ctx, base, lobby_press_line, screen, event, listName, listPart, data);
})

// Writes the name of the chosen map: the name that a player gave it, or the map's own.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824C6AF0, lobby_fill_map, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2960);
    const uint32_t mapNumber = frame.Address(0), campaign = frame.Address(4), level = frame.Address(16), itsText = frame.Address(880);
    Store16(itsText, 0);
    // The name that a player gave the map (at +8 of what they changed)
    const uint32_t changedMap = Call(ctx, base, active_session_get_map_variant);
    if (changedMap != 0 && Call(ctx, base, ustrlen, changedMap + 8) != 0)
        Call(ctx, base, wchar_string_copy_1024, itsText, changedMap + 8);
    // There is none: the map's own name, at +8 of what is known about it
    else if (True(Call(ctx, base, network_session_get_map_ids, campaign, mapNumber))
        && True(Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(mapNumber), level)))
        Call(ctx, base, wchar_string_copy_1024, itsText, level + 8);
    GiveText(ctx, base, text, itsText, size);
    return 1;
})

// Makes the four pieces of text that the film's lobby fills in.
//   In:  r3 screen: the page {.., +252 which list, +256 which line is lit first}
// (name unconfirmed)
H3_REPLACE_INT(824C6BF8, film_lobby_make_fill_ins, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLobbyTheaterFilmWord = 0x82054084, kLobbyTheaterGameWord = 0x820540AC, kLobbyTheaterMapWord = 0x820540D4,
                       kLobbyTheaterFilmLengthWord = 0x820540FC, kFilmLobbyGetNameText = 0x824C72B0, kFilmLobbyGetRulesText = 0x824C7338,
                       kFilmLobbyGetMapText = 0x824C73D8, kFilmLobbyGetLengthText = 0x824C7440;
    Call(ctx, base, lobby_make_fill_ins, screen);
    // Words in the texts of the page, and the functions that write what stands there in the end
    AddFillIn(ctx, base, screen, kLobbyTheaterFilmWord, kFilmLobbyGetNameText);
    AddFillIn(ctx, base, screen, kLobbyTheaterGameWord, kFilmLobbyGetRulesText);
    AddFillIn(ctx, base, screen, kLobbyTheaterMapWord, kFilmLobbyGetMapText);
    // The last one: how long the film is
    const uint32_t result = AddFillIn(ctx, base, screen, kLobbyTheaterFilmLengthWord, kFilmLobbyGetLengthText);
    LightFirst(screen, 3);
    return result;
})

// Makes the lists of the film's lobby: the players, and the films that were watched or recorded last.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824C6D78, film_lobby_make_list, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kRecentGroup = 1;
    Call(ctx, base, search_page_make_list, screen);
    // Room for 151 films. Without memory there is no list
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 0x1D5C0u);
    if (memory == 0)
        return 0;
    const uint32_t list = Call(ctx, base, film_file_list_construct, memory, Call(ctx, base, widget_get_first_controller, screen), kRecentGroup);
    return list != 0 ? KeepList(ctx, base, screen, list, CallMethod(ctx, base, list, kSetUpWithName, menu::kRecentFilms)) : 0;
})

// A line of the film's lobby was pressed: opens the page for the film.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C7170, film_lobby_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    if (listName == menu::kLobbyList && PressedLine(ctx, base, listPart, data, menu::kTarget, frame.Address(0)) == menu::kFilm)
    {
        OpenChooser(ctx, base, screen, event, kFilms);
        return 1;
    }
    // All other lines are the same in every lobby
    return Call(ctx, base, lobby_press_line, screen, event, listName, listPart, data);
})

// Opens the page where one changes the kind of the lobby. Kinds that can't be chosen now are taken from the list.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824C74D0, lobby_kind_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (const uint32_t list = FindList(screen, menu::kSwitchLobby); list != 0)
    {
        const auto LeaveOut = [&](uint32_t line) { CallMethod(ctx, base, list, kLeaveOut, names::kName, line); };
        // In a test version of the game some parts can be missing
        if (True(Call(ctx, base, test_version_lacks_campaign)))
        {
            LeaveOut(menu::kCampaign);
            LeaveOut(menu::kMapeditor);
        }
        if (True(Call(ctx, base, test_version_lacks_own_games)))
            LeaveOut(kMultiplayer);
        if (True(Call(ctx, base, test_version_lacks_matchmaking)))
        {
            LeaveOut(menu::kMatchmaking);
            LeaveOut(menu::kTheater);
        }
        else
            LeaveOut(kLocked);  // the finished game has nothing that is locked
    }
    return Call(ctx, base, screen_open_with_script, screen);
})

// Another kind of lobby was chosen: remembers it, changes to it and closes the page.
//   In:  r3 screen: the page
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//        r4, r8 and r9: only handed on
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C7630, lobby_kind_page_press_line, {
    const uint32_t screen = ctx.r3.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    enum SessionMode : uint32_t { kCampaignMode, kMatchmakingMode, kMultiplayerMode, kEditorMode, kTheaterMode };
    // Another list of the page
    if (listName != menu::kSwitchLobby)
        return 0;
    const uint32_t kind = PressedLine(ctx, base, listPart, data, names::kName, frame.Address(0));
    if (kind == kNone)
        return 0;
    // Changes to a lobby, unless it is the one that is open already
    const auto ChangeTo = [&](SessionMode mode) {
        if (Call(ctx, base, network_session_get_mode) == mode)
            return;
        // (remembers the choice)
        Call(ctx, base, shared_state_set_first_number, kind);
        if (mode == kMatchmakingMode)
            Call(ctx, base, lobby_set_kind, 0u);
        Call(ctx, base, lobby_open_of_kind, uint32_t(mode));
    };
    switch (kind)
    {
    case menu::kCampaign: ChangeTo(kCampaignMode); break;
    case menu::kMatchmaking: ChangeTo(kMatchmakingMode); break;
    case kMultiplayer: ChangeTo(kMultiplayerMode); break;
    case menu::kMapeditor: ChangeTo(kEditorMode); break;
    case menu::kTheater: ChangeTo(kTheaterMode); break;
    default: break;
    }
    CallMethod(ctx, base, screen, kPageClose, 0u, 1u);
    return 1;
})

// Makes the piece of text that the page for choosing fills in: the list of games.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824C7848, chooser_make_fill_in, {
    constexpr uint32_t kTheirSkillMinimumWord = 0x82054338, kChooserFillGameList = 0x824CACA8;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    return AddFillIn(ctx, base, screen, kTheirSkillMinimumWord, kChooserFillGameList);
})

// Opens the page for choosing, with what is chosen already lit.
//   In:  r3 screen: the page {.., +6792 what to choose}
// (name unconfirmed)
H3_REPLACE_INT(824C78D0, chooser_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open_with_script, screen);
    const uint32_t result = Call(ctx, base, chooser_light_group, screen);
    if (Load32(screen + 6792) == 7)
        return result;
    return Call(ctx, base, screen_change_shown_part, screen, 1u, names::kASelectBCancel);
})

// Closes the page for choosing; a job with a file that still goes on is waited for.
//   In:  r3 screen: the page {.., +6792 what to choose, .., +6808 deleting a file, +6812 another job, .., +6824 1 when it is done}
// (name unconfirmed)
H3_REPLACE_INT(824C7920, chooser_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kNumberIsSet = 0x82084F90;  // a function that answers whether a number isn't 0 any longer
    Call(ctx, base, screen_close_and_free, screen);
    // The other thread still writes into the page's memory
    for (const uint32_t work : {kDeleteWork, kChangeWork})
        if (Load32(screen + work) != kNone)
        {
            Call(ctx, base, wait_until_done, screen + kWorkIsDone, kNumberIsSet, 0u);
            Store32(screen + work, kNone);
            break;
        }
    return ctx.r3.u32;
})

// Lights the group that the chosen thing belongs to.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many, .., +6792 what to choose}
// (name unconfirmed)
H3_REPLACE_INT(824C7E78, chooser_light_group, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t groupAt = frame.Address(0);
    // The data with the groups, and the list on the screen that shows them
    const uint32_t groups = FindList(screen, names::kCategory);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kCategory);
    if (list == 0 || groups == 0)
        return list;
    const uint32_t chosenGroup = Call(ctx, base, lobby_get_chosen, kLobbyChoices, Load32(screen + kWhat));
    // Look for the line of that group
    for (uint32_t line = CallMethod(ctx, base, groups, kFirstLine); line != kNone; line = CallMethod(ctx, base, groups, kNextLine, line))
    {
        Store32(groupAt, kNone);
        if (True(CallMethod(ctx, base, groups, kGetNumber, line, names::kCategory, groupAt)) && Load32(groupAt) == chosenGroup)
            return Call(ctx, base, list_go_to_data_line, screen, list, line, 0u, 0u);
    }
    return kNone;
})

// The page for choosing begins: no group is seen yet.
//   In:  r3 screen: the page {.., +6796 which group is seen, +6800 its list}
// (name unconfirmed)
H3_REPLACE_INT(824C7FB8, chooser_begin, {
    const uint32_t screen = ctx.r3.u32;
    Store32(screen + 6800, 0);
    Store32(screen + 6796, kNone);
    return Call(ctx, base, screen_dispose, screen);
})

// Shows the picture of the lit line in the large picture of the page for choosing.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824C8CF8, chooser_show_picture, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kSmallMapPicture = 1;
    const uint32_t numberAt = frame.Address(0), kindAt = frame.Address(4);
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kMapImage);
    if (picture == 0)
        return 0;
    // The picture part knows from which list its picture comes, and from which column: {.., +280 list, +284 column, .., +596 the file's name}
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, Load32(picture + 280));
    const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    Store32(numberAt, kNone);
    const auto Get = [&](uint32_t column, uint32_t at) {
        const uint32_t functions = Load32(data), line = Call(ctx, base, menu_list_get_data_line, list);
        return True(CallIndirect(ctx, base, Load32(functions + kGetNumber), data, line, column, at));
    };
    if (data != 0 && Get(Load32(picture + 284), numberAt) && Load32(numberAt) != kNone)
    {
        // Which kind of picture: of a map, of rules, of a film ..
        Store32(kindAt, kNone);
        const uint32_t kind = Get(menu::kMapImageType, kindAt) ? Load32(kindAt) : kSmallMapPicture;
        return Call(ctx, base, picture_widget_choose_file, picture, kind, Load32(numberAt), 1u);
    }
    // Nothing is lit: no picture
    Call(ctx, base, memory_fill, picture + 596, 0u, 256u);
    return ctx.r3.u32;
})

// Keeps a line of the page for choosing up to date.
//   In:  r3 line: the line's part
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824C8E28, chooser_line_update, {
    const uint32_t line = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, widget_refresh_inside, line, second);
    return Call(ctx, base, chooser_place_inner_list, line);
})

// Moves a part of the screen and everything in it.
//   In:  r3 screen: only handed on
//        r4 widget: the part {.., +28 what is in it, .., +80 where it is and how large}
//        f1 across: how far to the side
//        f2 down: how far down
// (name unconfirmed)
H3_REPLACE_INT(824C9008, chooser_move_part, {
    const double down = ctx.f2.f64;
    const double across = ctx.f1.f64;
    const uint32_t screen = ctx.r3.u32, widget = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t settings = frame.Address(0);
    // {.., +48 how far to the side, +52 how far down, ..}
    Call(ctx, base, memory_copy, settings, widget + 80, 112u);
    StoreFloat(settings + 48, Single(Real(settings + 48) + across));
    StoreFloat(settings + 52, Single(Real(settings + 52) + down));
    Call(ctx, base, menu_part_set_settings, widget, settings, 0u);
    // The function calls itself for each part that is in this one
    for (uint32_t inside = Call(ctx, base, triple_value_get, widget + 28); inside != 0; inside = Call(ctx, base, triple_value_get, inside + 40))
    {
        ctx.f1.f64 = across;
        ctx.f2.f64 = down;
        Call(ctx, base, chooser_move_part, screen, inside);
    }
    return ctx.r3.u32;
})

// X was pressed on a kind of session (who may join): opens the page for the largest number of players; not for all kinds.
//   In:  r3 screen: the page
//        r4 controller: the user
//        r5 data: the list with the lines
//        r6 line: which line
//        r7 column: which column has its kind
// (name unconfirmed)
H3_REPLACE_INT(824C90C8, chooser_open_party_size, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32, data = ctx.r5.u32, line = ctx.r6.u32, column = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t kindAt = frame.Address(0);
    if (data == 0 || !True(CallMethod(ctx, base, data, kGetNumber, line, column, kindAt)))
        return ctx.r3.u32;
    if (Load32(kindAt) >= 2)
    {
        // Not here: say so
        const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kMaximumPartyNotAvailable, 0u, 0u, user, 0u, 1u);
        return Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
    }
    // Without memory nothing happens
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u);
    if (message == 0)
        return 0;
    const uint32_t above = Load32(screen + 64), window = Call(ctx, base, screen_get_window, screen);
    Call(ctx, base, screen_request_construct, message, menu::kMaximumPartySize, controller, window, above);
    Store32(message + 48, Load32(screen + 200));
    return Call(ctx, base, menu_message_post, message);
})

// Shows another group on the page for choosing: the list of the old one goes, a list for the new one is made. What is in it depends on
// what one chooses: maps, rules, lists of games, films, each from the disk or from a player.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many, .., +6792 what to choose, +6796 which group is seen, +6800 its
//          list}
//        r4 groups: the list with the groups
//        r5 line: which group, -1 = none
// (name unconfirmed)
H3_REPLACE_INT(824C93D0, chooser_show_group, {
    const uint32_t screen = ctx.r3.u32, groups = ctx.r4.u32, line = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t groupAt = frame.Address(0), statusAt = frame.Address(4);
    const uint32_t oldList = Load32(screen + kShownList);
    Store32(screen + kShownGroup, line);
    if (oldList != 0)
    {
        // Take the list of the old group out of the page's lists {.., +404 the lists, .., +532 how many}; the ones behind it move up
        constexpr uint32_t kLists = 404, kListCount = 532;
        const int32_t count = int32_t(Load32(screen + kListCount));
        for (int32_t i = 0; i < count; ++i)
        {
            if (Load32(screen + kLists + uint32_t(i) * 4) != oldList)
                continue;
            for (; i < int32_t(Load32(screen + kListCount)) - 1; ++i)
                Store32(screen + kLists + uint32_t(i) * 4, Load32(screen + kLists + uint32_t(i) * 4 + 4));
            const uint32_t left = Load32(screen + kListCount) - 1;
            Store32(screen + kListCount, left);
            Store32(screen + kLists + left * 4, 0);
            break;
        }
        CallMethod(ctx, base, Load32(screen + kShownList), kLetGo, groups, line);
        DestroyList(ctx, base, Load32(screen + kShownList));
        Store32(screen + kShownList, 0);
    }
    if (line == kNone)
        return ctx.r3.u32;
    // Some lines aren't groups
    Store32(statusAt, kNone);
    if (True(CallMethod(ctx, base, groups, kGetNumber, line, menu::kSpecialStatus, statusAt)) && Load32(statusAt) == 1)
        return ctx.r3.u32;
    Store32(groupAt, kNone);
    if (True(CallMethod(ctx, base, groups, kGetNumber, line, names::kCategory, groupAt)))
    {
        bool isGood = false;
        if (const uint32_t list = MakeGroupList(ctx, base, screen, Load32(screen + kWhat), Load32(groupAt), isGood); list != 0)
        {
            if (isGood)
                Store32(screen + kShownList, list);
            else
                DestroyList(ctx, base, list);
        }
    }
    // Put the new list on the page
    if (const uint32_t newList = Load32(screen + kShownList); newList != 0)
    {
        Store32(screen + 404 + Load32(screen + 532) * 4, newList);
        Store32(screen + 532, Load32(screen + 532) + 1);
        // Now it can read what is in the group
        return CallMethod(ctx, base, newList, kFill);
    }
    return ctx.r3.u32;
})

// The answer to what the page for choosing has asked: change the name, the description, or delete the file.
//   In:  r3 screen: the page {.., +6808 deleting a file}
//        r4 answerHandle: the answer: {.., +16 controller, .., +24 which answer, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C98D0, chooser_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t question = Load32(answerHandle + 28);
    switch (question)
    {
    case questions::kPregameSelectionItemOptions:
    {
        // What to do with a file: change its name or its description
        const uint32_t choice = Load32(answerHandle + 24);
        if (choice < 1)
            Call(ctx, base, chooser_open_keyboard, screen, Load32(answerHandle + 16), 1u, 0u);
        else if (choice == 1)
            Call(ctx, base, chooser_open_keyboard, screen, Load32(answerHandle + 16), 0u, 1u);
        else if (choice < 3 && Load32(screen + 6808) == kNone)
        {
            // Delete it: ask whether that is meant
            AskQuestion(ctx, base, screen, Load32(answerHandle + 16), questions::kConfirmSavedGameDelete, true);
        }
        return 1;
    }
    case questions::kPregameSelectionItemOptionsCorrupt:
        // The answer leads to a second question.
        if (Load32(answerHandle + 24) == 0 && Load32(screen + 6808) == kNone)
            AskQuestion(ctx, base, screen, Load32(answerHandle + 16), questions::kConfirmSavedGameDelete, true);
        return 1;
    case questions::kConfirmSavedGameDelete:
        // The user is sure: it goes away.
        if (Load32(answerHandle + 24) == 0)
            Call(ctx, base, chooser_begin_delete, screen, Load32(answerHandle + 16));
        return 1;
    }
    if (Load32(answerHandle + 28) != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    if (Load32(answerHandle + 24) == 0)
        Call(ctx, base, user_begin_sign_in_check, Load32(answerHandle + 16));
    return 1;
})

// The stick or a button was used on the page for choosing: goes from the groups to what is in them and back; X opens what can be done
// with the lit thing.
//   In:  r3 screenHandle: the page {.., +216 the lit line, .., +220 nothing can be lit, .., +6792 what to choose, .., +6800 the list}
//        r4 event: what happened: {.., +16 controller, .., +24 2, 4 = to the side, 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824C9AA8, chooser_handle_event, {
    const uint32_t screenHandle = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 960);
    constexpr uint32_t kLineKind = 5;
    const uint32_t groups = Call(ctx, base, widget_find_child, screenHandle, widgets::kList, names::kCategory);
    const uint32_t things = Call(ctx, base, widget_find_child, screenHandle, widgets::kList, menu::kSubitem);
    const uint32_t user = Load32(event + menu_events::kController);
    // Is the light in the list of groups? (+220: the page has no light at all just now)
    bool isInGroups = false;
    if (const uint32_t lit = Load8(screenHandle + 220) == 0 ? Load32(screenHandle + 216) : 0; lit != 0 && Load32(lit + 8) == kLineKind)
        isInGroups = Call(ctx, base, widget_find_own_list, lit) == groups;
    const auto GoTo = [&](uint32_t list, uint32_t fifth, uint32_t sixth) {
        Call(ctx, base, list_go_to_data_line, screenHandle, list, Call(ctx, base, menu_list_get_data_line, list), fifth, sixth);
    };
    switch (Load32(event + menu_events::kInput))
    {
    case menu_events::kLeft:
        // From the things back to the groups
        if (isInGroups || groups == 0)
            break;
        GoTo(groups, 0, 1);
        return 1;
    case menu_events::kRight:
        // From a group to what is in it, if there is something
        if (!isInGroups || groups == 0 || Call(ctx, base, list_widget_get_data, groups) == 0 || Call(ctx, base, chooser_get_lit_group,
            screenHandle) == kNone)
            break;
        if (things != 0 && Call(ctx, base, list_widget_get_data, things) != 0
            && CallMethod(ctx, base, Call(ctx, base, list_widget_get_data, things), kCountLines) != 0)
            GoTo(things, 1, 0);
        return 1;
    case menu_events::kButtonPressed:
    {
        const uint32_t button = Load32(event + menu_events::kButton);
        if (button == menu_events::kB)
        {
            // Back: first to the groups, then out of the page
            if (isInGroups)
                CallMethod(ctx, base, screenHandle, kPageClose, 1u, 1u);
            else if (groups != 0)
                GoTo(groups, 0, 1);
            return 1;
        }
        if (button != menu_events::kX)
            break;
        // X: while the game is about to begin, it stops that
        if (True(Call(ctx, base, life_cycle_game_is_running)))
        {
            Call(ctx, base, lobby_stop_countdown, user);
            return 1;
        }
        if (Load32(screenHandle + kWhat) == kNetworkModes)
        {
            // Who may join: how many players there may be
            const uint32_t data = Call(ctx, base, list_widget_get_data, groups), line = Call(ctx, base, menu_list_get_data_line, groups);
            if (data != 0 && line != kNone)
                Call(ctx, base, chooser_open_party_size, screenHandle, user, data, line, Load32(groups + 64));
            return 1;
        }
        if (isInGroups)
            break;
        // What can be done with the lit file. Its head is made short, which has the kind of file at +184
        const uint32_t list = Call(ctx, base, widget_find_child, screenHandle, widgets::kList, menu::kSubitem);
        const uint32_t data = Call(ctx, base, list_widget_get_data, list), file = data != 0 ? LitFile(ctx, base, list, data) : 0;
        if (file == 0)
            break;
        const uint32_t head = frame.Address(16), isSavedAt = frame.Address(0), place = CallMethod(ctx, base, file, kGetPlace);
        if (place == kIsOnThisConsole)
        {
            // Another name or description, or deleting it; a broken one can only be deleted
            const uint32_t shortHead = frame.Address(656);
            const uint32_t question = True(CallMethod(ctx, base, file, kIsBroken)) ? questions::kPregameSelectionItemOptionsCorrupt
                                                             : questions::kPregameSelectionItemOptions;
            CallMethod(ctx, base, file, kGetHead, head);
            Call(ctx, base, stored_head_make_short, shortHead, head);
            Store32(screenHandle + kKindOfFile, Call(ctx, base, stored_kind_to_list_kind, Load32(shortHead + 184)));
            AskQuestion(ctx, base, screenHandle, Load32(event + menu_events::kController), question, true);
            return 1;
        }
        if (place == kIsElsewhere)
        {
            // Copy it to this console, if it isn't here yet
            const uint32_t shortHead = frame.Address(400), line = Call(ctx, base, menu_list_get_data_line, list),
                shown = Load32(screenHandle + kShownList);
            Store32(isSavedAt, 0);
            if (!True(CallMethod(ctx, base, shown, kGetNumber, line, menu::kItemSaved, isSavedAt)) || Load32(isSavedAt) != 0)
                break;
            CallMethod(ctx, base, file, kGetHead, head);
            Call(ctx, base, stored_head_make_short, shortHead, head);
            if (Call(ctx, base, stored_kind_to_list_kind, Load32(shortHead + 184)) == kNone)
                break;
            Call(ctx, base, chooser_begin_copy, screenHandle, Load32(event + menu_events::kController), file);
            return 1;
        }
        break;
    }
    default: break;
    }
    return Call(ctx, base, screen_press_button, screenHandle, event);
})

// Tells which group is lit on the page for choosing.
//   In:  r3 screen: the page
//   Out: r3 = its number, or -1
// (name unconfirmed)
H3_REPLACE_INT(824CA320, chooser_get_lit_group, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t categoryList = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kCategory);
    if (categoryList != 0)
        return Call(ctx, base, menu_list_get_data_line, categoryList);
    return kNone;
})

// Tells whether the first group is lit, while one chooses a map or rules.
//   In:  r3 screen: the page {.., +6792 what to choose: 2 a map, 3 rules}
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(824CA378, chooser_is_first_group, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if ((Load32(screen + 6792) - 2) <= 1)
    {
        const uint32_t litGroup = Call(ctx, base, chooser_get_lit_group, screen);
        return (litGroup == 0 ? 1u : 0u);
    }
    return 0;
})

// Opens the console's keyboard for the name or for the description of the lit file.
//   In:  r3 screen: the page {.., +64 the screen's name, .., +6808 deleting a file, +6812 another job, .., +7132 the keyboard, +7136 the
//          new text, .., +7648 the name is written, +7649 the description is}
//        r4 controller: the user
//        r5 wantsName: 1 for the name
//        r6 wantsDescription: 1 for the description
// (name unconfirmed)
H3_REPLACE_INT(824CA5C0, chooser_open_keyboard, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32, wantsName = ctx.r5.u32, wantsDescription = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4448);
    constexpr uint32_t kTitleLetters = 16, kDescriptionLetters = 128, kSettings = 0x4001;  // the last one: for the console, not understood
    const uint32_t present = frame.Address(0), title = frame.Address(256), explanation = frame.Address(2304);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSubitem);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list), file = data != 0 ? LitFile(ctx, base, list, data) : 0;
    // Only for a good file on this console
    if (file == 0 || True(CallMethod(ctx, base, file, kIsBroken)) || CallMethod(ctx, base, file, kGetPlace) != kIsOnThisConsole)
        return ctx.r3.u32;
    // Only one thing at a time
    if (Load32(screen + kDeleteWork) != kNone || Load32(screen + kChangeWork) != kNone || Load8(screen + kNameIsWritten) != 0
        || Load8(screen + kDescriptionIsWritten) != 0)
        return ctx.r3.u32;
    // The keyboard {.., +6 its state, 1 to 3 = in use, +8 the user, +12 settings, .., +1680 how many letters} may be in use on another page
    const uint32_t keyboard = screen + kKeyboard;
    if (Load32(keyboard) == 0)
        return ctx.r3.u32;
    if (const int32_t state = Short(Load32(keyboard) + 6); state >= 1 && state <= 3)
        return ctx.r3.u32;
    // The text can only be stored if the user is signed in
    if (!True(Call(ctx, base, allocation_is_live, StoredFilesOf(controller))))
        return Call(ctx, base, online_ask_to_sign_in, controller, Load32(screen + 64), Load32(screen + 200));
    Store16(title, 0);
    Store16(explanation, 0);
    Store16(present, 0);
    // What stands there now, how long the new text may be, and the texts that say what to write
    uint32_t letters = 0, titleName = 0, explanationName = 0;
    if (True(wantsName))
    {
        Call(ctx, base, text16_copy_128, present, CallMethod(ctx, base, file, kGetTitle));
        letters = kTitleLetters;
        titleName = menu::kEditTitle;
        explanationName = menu::kEditTitleMessage;
    }
    else if (True(wantsDescription))
    {
        Call(ctx, base, text16_copy_128, present, CallMethod(ctx, base, file, kGetDescription));
        letters = kDescriptionLetters;
        titleName = menu::kEditDescription;
        explanationName = menu::kEditDescriptionMessage;
    }
    CallMethod(ctx, base, screen, kPageGetText, titleName, title);
    CallMethod(ctx, base, screen, kPageGetText, explanationName, explanation);
    Store32(Load32(keyboard) + 8, controller);
    Call(ctx, base, keyboard_task_set_text, Load32(keyboard), present);
    Call(ctx, base, keyboard_task_set_title, Load32(keyboard), title);
    Call(ctx, base, keyboard_task_set_description, Load32(keyboard), explanation);
    Store32(Load32(keyboard) + 1680, letters);
    Store32(Load32(keyboard) + 12, kSettings);
    // Open it, and remember what the text is for. The page looks later whether it is written
    Store16(screen + kNewText, 0);
    if (!True(Call(ctx, base, shared_places_add, Load32(keyboard))))
        return CallMethod(ctx, base, Load32(keyboard), 28);  // no free place: empty it
    if (True(wantsName))
        Store8(screen + kNameIsWritten, 1);
    else if (True(wantsDescription))
        Store8(screen + kDescriptionIsWritten, 1);
    return ctx.r3.u32;
})

// Tells the user that the copy of a file couldn't be stored, and takes the window for waiting away.
//   In:  r3 screen: the page {.., +6820 which group of files: 0 a film, 2 a changed map, otherwise rules}
// (name unconfirmed)
H3_REPLACE_INT(824CAAE8, chooser_say_problem, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t group = Load32(screen + kCopiedGroup);
    const uint32_t message = group == 0 ? alerts::kSaveFilmFailed : group == 2 ? alerts::kSaveMapVariantFailed : alerts::kSaveGameVariantFailed;
    Call(ctx, base, player_message_show, kPlayerMessages, message, 0u, 0u, Call(ctx, base, widget_get_first_controller, screen), 0u, 1u);
    return Call(ctx, base, chooser_end_waiting, screen, 1u);
})

// Makes the list for the lit group once more.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824CAC38, chooser_refresh_group, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kCategory);
    const uint32_t groups = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    // Showing the group again throws the old list away and reads the files once more
    return groups != 0 ? Call(ctx, base, chooser_show_group, screen, groups, Call(ctx, base, chooser_get_lit_group, screen)) : 0;
})

// Empties the text for the chosen list of games.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is a list of games
// (name unconfirmed)
H3_REPLACE_INT(824CACA8, chooser_fill_game_list, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2176);
    const uint32_t gameList = frame.Address(0), itsText = frame.Address(96);
    if (!True(Call(ctx, base, session_find_game_list, Call(ctx, base, session_get_game_list_number), gameList)))
        return 0;
    // The list of games is known, but nothing is written for it
    Store16(itsText, 0);
    GiveText(ctx, base, text, itsText, size);
    return 1;
})
