// Functions for the pages of the pause menu in the level editor and in a film, and for the page with the files of a player on the
// internet.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/list_columns.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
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
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821CEBA0, map_variant_copy_details_cleanly);
H3_GAME_FUNCTION(821CECB8, map_variant_make_check_sum);
H3_GAME_FUNCTION(821D3820, map_variant_make_like_stored);
H3_GAME_FUNCTION(821D38F0, map_variant_give_places_to_all_games);
H3_GAME_FUNCTION(821D4038, forge_map_copy_for_storing);
H3_GAME_FUNCTION(821E1B58, film_end_if_playing);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821E92B0, stored_file_head_get_text);
H3_GAME_FUNCTION(821E9350, stored_file_get_number_for_text);
H3_GAME_FUNCTION(8220CDF8, game_kind_get_text);
H3_GAME_FUNCTION(822110C8, file_upload_end);
H3_GAME_FUNCTION(82243A08, game_rules_make_default);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(822841F8, content_catalogue_find_by_name);
H3_GAME_FUNCTION(82285958, text16_trim_end_256);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823AFE30, simulation_queue_add_forge_change);
H3_GAME_FUNCTION(823B22F0, session_ask_to_end_match);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823BB7C0, file_request_cancel);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246B8E8, lobby_count_players_here);
H3_GAME_FUNCTION(8246F138, test_version_has_few_levels);
H3_GAME_FUNCTION(82479300, lobby_set_network_kind);
H3_GAME_FUNCTION(824795F8, session_kind_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(82491EB0, picture_widget_create_2);
H3_GAME_FUNCTION(824A48E8, shop_page_show);
H3_GAME_FUNCTION(824AB0E0, user_change_team);
H3_GAME_FUNCTION(824AB1D8, screen_ask_before_leaving);
H3_GAME_FUNCTION(824AB428, screen_handle_leave_answer);
H3_GAME_FUNCTION(824AB5F8, user_may_change_team);
H3_GAME_FUNCTION(824AD220, forge_page_store_map);
H3_GAME_FUNCTION(824AD310, forge_page_begin_storing);
H3_GAME_FUNCTION(824AD4F0, forge_page_ask_for_name);
H3_GAME_FUNCTION(824AEE50, record_page_make_rank_list);
H3_GAME_FUNCTION(824B18E0, online_file_page_is_own);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824E8828, main_page_update);
H3_GAME_FUNCTION(824E89B8, main_page_go_back);
H3_GAME_FUNCTION(824E8A28, main_page_close_all);
H3_GAME_FUNCTION(824E8C08, main_page_press_line);
H3_GAME_FUNCTION(824E8E40, main_page_handle_event);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259FFA8, XShowMarketplaceUI);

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
    using h3::native::menu_lists::AddColumns;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory

    // The player who plays with a controller of this console, or kNone
    uint32_t PlayerOfUser(PPCContext& ctx, uint32_t user)
    {
        const uint32_t place = SignedShort(kUserPlayer + user * 2512);
        return place != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (place + 1) * 4) : kNone;
    }

    // Clears a change of the map by a player, 64 bytes: {what (see kinds below), .., +12 the player, .., +36 the kind of game, ..}. First the
    // settings of an object at +40 get their usual values, then everything becomes 0
    void ClearForgeChange(uint32_t change)
    {
        Store16(change + 40, 0);
        Store8(change + 47, 0);
        Store8(change + 45, 0);
        Store8(change + 44, 0);
        Store8(change + 46, 0);
        Store8(change + 42, 12);
        const double nothing = Real(kZero);
        StoreFloat(change + 60, nothing);
        StoreFloat(change + 56, nothing);
        StoreFloat(change + 52, nothing);
        StoreFloat(change + 48, nothing);
        Store8(change + 43, 9);
        SetToZero(change, 64);
    }
    constexpr uint32_t kChangeBody = 2, kSetKindOfGame = 7;  // kinds of changes

    // What a user can store files on, 672 bytes each. The game works the number of the user out of the address of their record again
    uint32_t StoredFilesOf(uint32_t user) { return uint32_t(int32_t(user * 2512) / 2512) * 672 + kStoredFiles; }
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(824AEB64, do_nothing_eb64, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(824AEBA4, do_nothing_eba4, {
    return ctx.r3.u32;
})

// Gives how many lines the list with a player's files on the internet has.
//   In:  r3 record: the list {.., +7880 how many}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824AF9E8, record_get_7880_af9e8, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 7880);
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(824AFD60, do_nothing_fd60, {
    return ctx.r3.u32;
})

// Makes the lists of the level editor's page: the things that can be done, without those that don't make sense now, and the kinds of
// game that a map can be tried with.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824AB928, forge_page_make_lists, {
    constexpr uint32_t kKindListFunctions = 0x82051040;
    constexpr uint32_t kMatchmaking = 2;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, screen_make_lists, screen);
    const uint32_t list = FindList(screen, menu::kSidebarItems);
    // Takes a line out of the list, by its name
    const auto Hide = [&](uint32_t line) { CallMethod(ctx, base, list, 96, names::kName, line); };
    const auto HideWhatMakesNoSense = [&] {
        // First all lines are there again
        CallMethod(ctx, base, list, 92);
        const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
        if (!True(Call(ctx, base, user_may_change_team, Call(ctx, base, widget_get_first_controller, screen))))
            Hide(names::kChangeTeams);
        const uint32_t player = PlayerOfUser(ctx, user);
        const uint32_t isEditor = player != kNone ? Call(ctx, base, player_is_forge_monitor, player, 0u, 0u) : 0;
        // Only the leading console may change the map
        if (!True(Call(ctx, base, network_session_is_host)))
        {
            Hide(menu::kResetMap);
            Hide(menu::kEndSession);
            Hide(menu::kChangeGametype);
            Hide(menu::kSelectNetworkMode);
        }
        else
        {
            // It can't leave the others alone: with nobody else there, it ends the session instead
            const uint32_t playersHere = Call(ctx, base, lobby_count_players_here);
            const uint32_t playerCount = Call(ctx, base, session_get_player_count);
            if (int32_t(playerCount) <= int32_t(playersHere))
                Hide(menu::kLeaveEditor);
            if (!True(isEditor))
                Hide(menu::kChangeGametype);
        }
        // One can become the editor, or a player again
        Hide(True(isEditor) ? menu::kEnterEditorMode : menu::kExitEditorMode);
        // Keep a copy of the changed map, to store it later
        const uint32_t forReading = Call(ctx, base, game_state_get_for_reading);
        Call(ctx, base, memory_copy, screen + 0xFF10, forReading + 0xE538, 0xE1A8u);
        // Only a map that was a file before can be stored under the same name
        if (Load32(screen + 122796) != 1)
            Hide(menu::kSaveMap);
        if (!True(Call(ctx, base, network_session_is_host)))
            Hide(questions::kInGameChangeNetworkPrivacy);
        if (Call(ctx, base, network_session_get_class) != kMatchmaking)
            Hide(questions::kInGameChangeNetworkPrivacy);
        // Guests can't store files
        const uint32_t userNow = Call(ctx, base, widget_get_first_controller, screen);
        if (userNow == kNone)
            return;
        const uint32_t userOffset = userNow * 2512;
        const uint32_t isOnlineGuest = Call(ctx, base, user_is_online_guest, userOffset + kConsoleUsers);
        if (True(isOnlineGuest) || ((uint32_t(Load16(kConsoleUsers + userOffset)) >> 2) & 1) != 0)
        {
            Hide(menu::kSaveMap);
            Hide(menu::kSaveMapAs);
        }
    };
    if (list != 0)
        HideWhatMakesNoSense();
    // The list of the kinds of game {.., +4 its name, .., +264 .., +396 how many lines}
    const uint32_t kindList = Call(ctx, base, menu_memory_allocate, 400u);
    if (kindList != 0)
    {
        Store32(kindList + 4, 0);
        Store32(kindList + 264, 0);
        Store32(kindList + 396, 0);
        Store32(kindList, kKindListFunctions);
    }
    const uint32_t isMade = CallMethod(ctx, base, kindList, 4, menu::kGametype);
    return KeepList(ctx, base, screen, kindList, isMade);
})

// Gets a changed map ready to be stored: writes the file's description, and a copy of the map that is cleaned up.
//   In:  r3 screen: the page
//        r4 file: where to write both {.., +64 the description, .., +288 the file's number, .., +328 the map}
//        r5 the name
//        r6 description: a text about it
//        r7 idAt: a number for the file
//        r8 map: the changed map
// (name unconfirmed)
H3_REPLACE_INT(824ABD30, forge_page_prepare_map_file, {
    const uint32_t screen = ctx.r3.u32, file = ctx.r4.u32, name = ctx.r5.u32, description = ctx.r6.u32, idAt = ctx.r7.u32, map = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
    Call(ctx, base, map_variant_make_check_sum, map);
    // The check sum of the map becomes the file's number
    const h3::native::Whole checkSum{ctx.r3.u64};  // 64 bits
    const uint32_t head = file + 64;
    Call(ctx, base, saved_file_make_head, head, user, 10u, name, description, checkSum, 0xE1F0u);
    // The copy: what only means something in this game goes out, and every kind of game finds what it needs
    const uint32_t copy = file + 328;
    Call(ctx, base, forge_map_copy_for_storing, map, copy);
    Store32(file + 288, idAt);
    Call(ctx, base, map_variant_give_places_to_all_games, copy);
    // Pack and unpack it once: the copy is then exactly what a reader of the file will get
    Call(ctx, base, map_variant_make_like_stored, copy);
    const uint32_t result = Call(ctx, base, map_variant_copy_details_cleanly, copy, head);
    Store32(file + 584, idAt);
    return result;
})

// The answer to a question that the level editor's page asked: store the map, begin again, leave and so on.
//   In:  r3 screen: the page {.., +6924 the state of storing, +6928 what to do then}
//        r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824AC7D8, forge_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answerHandle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Was it the question whether to leave the game?
    const uint32_t hasLeft = Call(ctx, base, screen_handle_leave_answer, screen, answerHandle);
    if (True(hasLeft))
        return hasLeft;
    switch (Load32(answerHandle + 28))
    {
    case questions::kInGameEndForgeSession:
    {
        if (Load32(answerHandle + 24) != 0)
            return 1;
        const uint32_t isHost = Call(ctx, base, network_session_is_host);
        if (True(isHost))
            Call(ctx, base, session_ask_to_end_match);
        Call(ctx, base, main_page_close_all, screen);
        return 1;
    }
    case questions::kConfirmSavedGameOverwrite:
    {
        // There is a file of this map already
        const uint32_t choice = Load32(answerHandle + 24);
        if (choice < 1)
        {
            // Write over it, if the page has waited for this answer
            const uint32_t waitsFor = Load32(screen + 6924);
            Store32(screen + 6928, 1);
            if (waitsFor == 0)
            {
                Call(ctx, base, forge_page_begin_storing, screen, Load32(answerHandle + 16));
                Store32(screen + 6928, 0);
                Store32(screen + 6924, kNone);
            }
        }
        else if (choice == 1)
            Store32(screen + 6928, 2);
        return 1;
    }
    case questions::kInGameChangeNetworkPrivacy:
    {
        // 0 only this console, 1 the local network, 2 the internet; otherwise it stays as it is
        const uint32_t kindNow = Call(ctx, base, session_kind_get);
        const uint32_t choice = Load32(answerHandle + 24);
        Call(ctx, base, lobby_set_network_kind, choice < 3 ? choice : kindNow);
        return 1;
    }
    case questions::kInGameForgeResetMap:
    {
        if (Load32(answerHandle + 24) != 0)
            return 1;
        // Setting the kind of game, although it is the same as before, makes the map begin again on all consoles
        const uint32_t player = PlayerOfUser(ctx, Load32(answerHandle + 16));
        if (player != kNone)
        {
            const uint32_t change = frame.Address(0);
            ClearForgeChange(change);
            Store32(change, kSetKindOfGame);
            const uint32_t kindNow = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 404);
            Store32(change + 12, uint32_t(uint16_t(player)));
            Store32(change + 36, kindNow);
            Call(ctx, base, simulation_queue_add_forge_change, change);
        }
        Call(ctx, base, main_page_close_all, screen);
        return 1;
    }
    case questions::kNeedToSelectStorageDeviceToSave:
        if (Load32(answerHandle + 24) == 0)
            Call(ctx, base, user_begin_sign_in_check, Load32(answerHandle + 16));
        return 1;
    default:
        return 0;
    }
})

// A line of the level editor's page was pressed: store the map, another kind of game, another team and so on.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 list: the list on the screen
//        r7 data: the list with the lines
//        r8 sixth, r9 only handed on
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824ACAE8, forge_page_press_line, {
    constexpr uint32_t kLegalNoteFunctions = 0x820510B0;
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t argument7 = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t chosen = frame.Address(0), change = frame.Address(16);

    // Another team was chosen from the list of the teams
    const auto ChangeTeam = [&] {
        const uint32_t functions = Load32(data);
        Store32(chosen, kNone);
        const uint32_t line = CallMethod(ctx, base, list, 20, event, listName, list, data, sixth, argument7, kNone);
        const uint32_t isThere = CallIndirect(ctx, base, Load32(functions + 44), data, line, names::kValue, chosen);
        // A team, or none: then the game chooses one
        if (True(isThere) && (Load32(chosen) < 16 || Load32(chosen) == kNone))
        {
            const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
            Call(ctx, base, user_change_team, user, Load32(chosen));
            Call(ctx, base, main_page_close_all, screen);
        }
    };

    // Another kind of game was chosen from the list of the kinds
    const auto ChangeKindOfGame = [&] {
        const uint32_t functions = Load32(data);
        const uint32_t line = CallMethod(ctx, base, list, 20, event, listName, list, data);
        const uint32_t isThere = CallIndirect(ctx, base, Load32(functions + 44), data, line, names::kName, chosen);
        const uint32_t player = True(isThere) ? PlayerOfUser(ctx, Load32(event + 16)) : kNone;
        if (player == kNone)
            return;
        // The list has the kinds in the order of the rules of games. The game that runs counts them in another order: 10 is all kinds together,
        // 8 the last one of the list
        constexpr uint32_t kNumbers[10] = {10, 0, 1, 2, 3, 10, 7, 4, 5, 6};
        ClearForgeChange(change);
        const uint32_t kind = Load32(chosen);
        const uint32_t number = kind < 10 ? kNumbers[kind] : 8;
        Store32(change, kSetKindOfGame);
        Store32(change + 36, number);
        Store32(change + 12, uint32_t(uint16_t(player)));
        // Nothing to do if it is this kind already
        if (number != Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 404))
            Call(ctx, base, simulation_queue_add_forge_change, change);
        Call(ctx, base, main_page_close_all, screen);
    };

    // Store the map: over the file that it comes from, or as a new one
    const auto StoreMap = [&](bool asNewMap) {
        const uint32_t user = Load32(event + 16);
        const uint32_t canStore = Call(ctx, base, allocation_is_live, StoredFilesOf(user));
        // This user has no place for files
        if (!True(canStore))
        {
            Call(ctx, base, online_ask_to_sign_in, user, Load32(screen + 64), Load32(screen + 200));
            return;
        }
        // The first time a page with a legal note is shown. It stores the map itself when the user has agreed
        if (Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59572) == 0)
        {
            // {.., +48 the page that it belongs to, .., +60 this page, +64 whether it becomes a new map}
            const uint32_t note = Call(ctx, base, menu_memory_allocate, 68u);
            if (note == 0)
                return;
            const uint32_t noteUser = Load32(event + 16);
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            Call(ctx, base, screen_request_construct, note, menu::kForgeLegal, noteUser, window, menu::kTopMost);
            Store32(note + 60, screen);
            Store8(note + 64, asNewMap ? 1 : 0);
            Store32(note, kLegalNoteFunctions);
            Store32(note + 48, Load32(screen + 200));
            Call(ctx, base, menu_message_post, note);
            return;
        }
        if (!asNewMap)
        {
            Call(ctx, base, forge_page_store_map, screen, event);
            return;
        }
        Call(ctx, base, forge_page_ask_for_name, screen, user);
        Store32(screen + 6924, kNone);
        Store32(screen + 6928, 0);
    };

    // Become the flying editor, or a player again
    const auto ChangeBody = [&] {
        const uint32_t player = PlayerOfUser(ctx, Load32(event + 16));
        if (player == kNone)
            return;
        ClearForgeChange(change);
        Store32(change, kChangeBody);
        Store32(change + 12, uint32_t(uint16_t(player)));
        Call(ctx, base, simulation_queue_add_forge_change, change);
        Call(ctx, base, main_page_close_all, screen);
    };

    // The main list of the page. Gives 0 if the line isn't one of these
    const auto PressLine = [&]() -> uint32_t {
        const uint32_t functions = Load32(data);
        Store32(chosen, kNone);
        const uint32_t line = CallMethod(ctx, base, list, 20, event, listName, list);
        const uint32_t isThere = CallIndirect(ctx, base, Load32(functions + 52), data, line, names::kName, chosen);
        if (!True(isThere))
            return 0;
        switch (Load32(chosen))
        {
        case menu::kSaveMap:
            StoreMap(false);
            return isThere;
        case menu::kSaveMapAs:
            StoreMap(true);
            return isThere;
        case menu::kResetMap:
            AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInGameForgeResetMap, false);
            return isThere;
        case menu::kEnterEditorMode:
        case menu::kExitEditorMode:
            ChangeBody();
            return isThere;
        case menu::kLeaveEditor:
            Call(ctx, base, screen_ask_before_leaving, screen, Load32(event + 16));
            return isThere;
        case menu::kEndSession:
            AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInGameEndForgeSession, false);
            return isThere;
        case questions::kInGameChangeNetworkPrivacy:
            AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInGameChangeNetworkPrivacy, true);
            return 1;
        default:
            return 0;
        }
    };

    if (listName == menu::kChangeGametype)
    {
        ChangeKindOfGame();
        return 1;
    }
    if (listName == names::kChangeTeams)
        ChangeTeam();
    else if (listName == menu::kSidebar)
    {
        const uint32_t isUsed = PressLine();
        if (True(isUsed))
            return isUsed;
    }
    // All else works as on every main page, such as lines that open a list inside
    return Call(ctx, base, main_page_press_line, screen, event, listName, list, data);
})

// Stores the changed map, or asks first if there is a file of it already.
//   In:  r3 screen: the page {.., +6924 the state of storing, +6928 what to do then}
//        r4 event: what happened: {.., +16 which controller}
// (name unconfirmed)
H3_REPLACE_INT(824AD220, forge_page_store_map, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Is there a file for this map already?
    const uint32_t oldFile = Call(ctx, base, content_catalogue_find_by_name, Load32(event + 16) * 672 + kStoredFiles,
        TlsSlot(ctx, tls::kGameEngineGlobals) + 128, 1u);
    // Ask whether to write over it
    if (oldFile != kNone)
    {
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
        if (memory == 0)
            return 0;
        const uint32_t pageName = Load32(screen + 64);
        const uint32_t controller = Load32(event + 16);
        const uint32_t window = Call(ctx, base, screen_get_window, screen);
        const uint32_t request = Call(ctx, base, question_request_construct, memory, controller, window, pageName,
            questions::kConfirmSavedGameOverwrite, pageName);
        if (request == 0)
            return 0;
        Store32(request + 48, Load32(screen + 200));
        const uint32_t result = Call(ctx, base, menu_message_post, request);
        Store32(screen + 6928, 0);
        Store32(screen + 6924, 0);
        return result;
    }
    // No: store it at once
    const uint32_t stored = Call(ctx, base, forge_page_begin_storing, screen, Load32(event + 16));
    Store32(screen + 6924, kNone);
    Store32(screen + 6928, 0);
    return stored;
})

// Copies the entry of a line in the list of the kinds of game.
//   In:  r3 list: the list {.., +268 the kinds, 4 bytes each}
//        r4 line: which line
//        r5 to: where to put it, 4 bytes
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824AD8E0, game_kind_list_copy_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, to = ctx.r5.u32;
    const uint32_t color = list + 268 + line * 4;
    CopyBytes(to, color, 4);
    return 1;
})

// Makes the list of the kinds of game that a map can be tried with: all eleven but the level editor itself.
//   In:  r3 list: the list {.., +268 the kinds, .., +396 how many}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824AD918, game_kind_list_begin, {
    constexpr uint32_t kKinds = 11, kForge = 5;
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    // The name of the list, by which its page finds it
    Store32(list + 4, name);
    // The level editor itself (5) isn't a game that a map can be tried with
    uint32_t count = 0;
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        if (kind == kForge)
            continue;
        Store32(list + 268 + count * 4, kind);
        ++count;
    }
    Store32(list + 396, count);
    return 1;
})

// Gives the kind of game in a line.
//   In:  r3 list: the list {.., +268 the kinds}
//        r4 line: which line
//        r6 numberAt: where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824AD968, game_kind_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, numberAt = ctx.r6.u32;
    Store32(numberAt, Load32(((line + 67) << 2) + list));
    return 1;
})

// Writes the name of the kind of game in a line. The first line, 0, says "all kinds of games".
//   In:  r3 list: the list {.., +268 the kinds}
//        r4 line: which line
//        r6 textAt: where to write
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824AD988, game_kind_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 640);
    const uint32_t kind = Load32(((line + 67) << 2) + list);
    if (kind != 0)
    {
        // The usual rules of this kind know the name of their text (the original clears them twice)
        Store32(frame.Address(0), 0);
        Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
        Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
        Call(ctx, base, game_rules_make_default, frame.Address(0), kind);
        const uint32_t nameOfText = CallMethod(ctx, base, frame.Address(4), 0);
        Call(ctx, base, game_kind_get_text, nameOfText, textAt);
        return 1;
    }
    // Not one kind: a text from the list of the game's common texts
    const uint32_t globals = Load32(kGameGlobalsTag);
    Store16(textAt, 0);
    // The tag with all common texts may be missing: then the text stays empty
    if (globals == 0)
        return 1;
    const uint32_t textList = Load32(globals + 416);
    if (textList == kNone)
        return 1;
    const uint32_t definition = TagData(textList);
    if (int32_t(Load32(definition)) > 0)
        Call(ctx, base, text_list_read, Load32(Load32(definition + 4) + 68), names::kAllGametypes, textAt);
    return 1;
})

// A message gives a screen a number and a yes or no.
//   In:  r3 the message
//        r4 the screen
// (name unconfirmed)
H3_REPLACE_INT(824ADA80, answer_message_apply_two, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    Store32(screen + 6792, Load32(message + 60));
    Store8(screen + 6796, Load8(message + 64));
    return ctx.r3.u32;
})

// Takes the empty letters at the beginning out of a name that the user has written, and checks it.
//   In:  r3 the name
// (name unconfirmed)
H3_REPLACE_INT(824ADA98, file_name_clean, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t length = Call(ctx, base, ustrnlen_256, name);
    // The first letter that isn't a space, a tab or the end of a line
    const auto IsEmpty = [](uint32_t letter) { return letter == ' ' || letter == '\t' || letter == '\r' || letter == '\n'; };
    uint32_t first = 0;
    while (int32_t(first) < int32_t(length) && IsEmpty(Load16(name + first * 2)))
        ++first;
    // Move the rest to the front
    if (first != 0)
    {
        const uint32_t bytes = (length - first) * 2;
        Call(ctx, base, memory_move, name, name + first * 2, bytes);
        Store16(name + bytes, 0);
    }
    return Call(ctx, base, text16_trim_end_256, name);
})

// Makes the list of the page for a film. Lines that don't make sense now are taken out.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824ADB48, film_page_make_list, {
    constexpr uint32_t kLeaveGame = 262;  // the name "leave_game"
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, screen_make_lists, screen);
    const uint32_t list = FindList(screen, menu::kSidebarItems);
    if (list == 0)
        return result;
    // Takes a line out of the list, by its name
    const auto Hide = [&](uint32_t line) { return CallMethod(ctx, base, list, 96, names::kName, line); };
    // First all lines are there again
    CallMethod(ctx, base, list, 92);
    // The leading console ends the film for all, the others only leave
    const uint32_t isHost = Call(ctx, base, network_session_is_host);
    Hide(True(isHost) ? kLeaveGame : menu::kLeaveFilm);
    // Who may join can't be changed here (the original has the question for the leading console first, but then always takes the line out)
    const uint32_t isHostToo = Call(ctx, base, network_session_is_host);
    if (!True(isHostToo))
        Hide(questions::kInGameChangeNetworkPrivacy);
    return Hide(questions::kInGameChangeNetworkPrivacy);
})

// Keeps the film's page up to date: shows the sign for "pause" while the film stands still.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824ADC78, film_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, main_page_update, screen, time);
    // The film stands still if the game's clock is halted, or if the film's speed is 0
    const uint32_t isPaused = Load8(TlsSlot(ctx, kGameTime)) != 0 ? (uint32_t(Load16(TlsSlot(ctx, kGameTime) + 2)) >> 2) & 1 : 0;
    const uint32_t standsStill = True(isPaused) || Real(kFilmSpeed) == Real(kZero) ? 1u : 0u;
    // Show or hide the sign, if the page has one
    const uint32_t pauseSign = Call(ctx, base, widget_find_child, screen, widgets::kGroup, names::kPause);
    uint32_t answer = pauseSign;
    if (pauseSign != 0)
        return Call(ctx, base, widget_set_visible, pauseSign, standsStill);
    return answer;
})

// The answer to a question that the film's page asked: end the film, with or without storing the new piece.
//   In:  r3 screen: the page
//        r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824ADD30, film_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Was it the question whether to leave the game?
    const uint32_t hasLeft = Call(ctx, base, screen_handle_leave_answer, screen, answerHandle);
    if (True(hasLeft))
        return hasLeft;
    const auto EndFilm = [&] {
        Call(ctx, base, film_end_if_playing);
        Call(ctx, base, main_page_close_all, screen);
    };
    switch (Load32(answerHandle + 28))
    {
    case questions::kInGameExitFilmPlayback:
        if (Load32(answerHandle + 24) == 0)
            EndFilm();
        return 0;
    case questions::kScreenshotUploadingEndSession:
        // A picture is still being sent to the internet: that ends, too
        if (Load32(answerHandle + 24) == 0)
        {
            Call(ctx, base, file_upload_end, Load32(kNetworkHelper));
            EndFilm();
        }
        return 1;
    case questions::kInGameChangeNetworkPrivacy:
    {
        // 0 only this console, 1 the local network, 2 the internet; otherwise it stays as it is
        const uint32_t kindNow = Call(ctx, base, session_kind_get);
        const uint32_t choice = Load32(answerHandle + 24);
        Call(ctx, base, lobby_set_network_kind, choice < 3 ? choice : kindNow);
        return 1;
    }
    case questions::kNeedToSelectStorageDeviceToSave:
        if (Load32(answerHandle + 24) == 0)
            Call(ctx, base, user_begin_sign_in_check, Load32(answerHandle + 16));
        return 1;
    default:
        return 0;
    }
})

// A line of the film's page was pressed: leave the film, or change who may join.
//   In:  r3 screen: the page {.., +6920 who was asked}
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 list: the list on the screen
//        r7 data: the list with the lines
//        r8 sixth, r9 only handed on
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824ADE58, film_page_press_line, {
    constexpr uint32_t kLeaveGame = 262;  // the name "leave_game"
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t argument7 = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The main list of the page. Gives 0 if no line was chosen
    const auto PressLine = [&]() -> uint32_t {
        const uint32_t chosen = frame.Address(0), functions = Load32(data);
        Store32(chosen, kNone);
        const uint32_t line = CallMethod(ctx, base, list, 20, event, listName, list, data, sixth, argument7, kNone);
        const uint32_t isThere = CallIndirect(ctx, base, Load32(functions + 52), data, line, names::kName, chosen);
        if (!True(isThere))
            return 0;
        switch (Load32(chosen))
        {
        case kLeaveGame:
            Call(ctx, base, screen_ask_before_leaving, screen, Load32(event + 16));
            return isThere;
        case menu::kLeaveFilm:
        {
            // Is a picture of the film still being sent to the internet? Otherwise the usual question
            if (Load32(Load32(kNetworkHelper) + 3020) == 0)
            {
                AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInGameExitFilmPlayback, true);
                return isThere;
            }
            const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
            if (memory == 0)
                return isThere;
            const uint32_t pageName = Load32(screen + 64), user = Load32(event + 16);
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            const uint32_t request = Call(ctx, base, question_request_construct, memory, user, window, pageName,
                questions::kScreenshotUploadingEndSession, pageName);
            if (request != 0)
            {
                // The page remembers who was asked
                Store32(screen + 6920, Load32(event + 16));
                Call(ctx, base, menu_message_post, request);
            }
            return isThere;
        }
        case questions::kInGameChangeNetworkPrivacy:
            AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInGameChangeNetworkPrivacy, true);
            return 1;
        // Any other line does nothing, but the press is used up
        default:
            return isThere;
        }
    };
    if (listName == menu::kSidebar)
    {
        const uint32_t isUsed = PressLine();
        if (True(isUsed))
            return isUsed;
    }
    // Otherwise it works as on every main page
    return Call(ctx, base, main_page_press_line, screen, event, listName, list, data);
})

// Makes the two pieces of text that a page with data from the internet fills in.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824AE0F8, web_page_make_fill_ins, {
    constexpr uint32_t kBnetProButtonWord = 0x8205118C, kBnetProMessageWord = 0x820511B0, kRecordPageGetText1 = 0x824AE8C0,
        kRecordPageGetText2 = 0x824AE980;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    AddFillIn(ctx, base, screen, kBnetProButtonWord, kRecordPageGetText1);
    return AddFillIn(ctx, base, screen, kBnetProMessageWord, kRecordPageGetText2);
})

// Makes a text part for the page with files; the part 0x10325 shows a picture.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824AE6D8, file_page_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == menu::kFlavorImage)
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

// A line of the page with data from the internet was pressed.
//   In:  r3 screen: the page
//        r4 event: what happened
//        r5 listName: the list's name
//        r6 list: the list on the screen
//        r7 data: the list with the lines
//        r8 sixth, r9 only handed on
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824AE760, web_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t argument7 = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The main list of the page. Gives 1 if the press is used up
    const auto PressLine = [&]() -> uint32_t {
        const uint32_t chosen = frame.Address(0), functions = Load32(data);
        Store32(chosen, kNone);
        const uint32_t line = CallMethod(ctx, base, list, 20, event, listName, list, data, sixth, argument7, kNone);
        const uint32_t isThere = CallIndirect(ctx, base, Load32(functions + 52), data, line, names::kName, chosen);
        if (!True(isThere))
            return 0;
        switch (Load32(chosen))
        {
        // The console shows its own window with things to buy
        case menu::kMarketplace:
        {
            const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
            Call(ctx, base, XShowMarketplaceUI, user, 0u, 0u, kNone);
            return 0;
        }
        // A test version with few levels can't show the files that the makers of the game have chosen
        case menu::kFileShareBungie:
        {
            const uint32_t hasFewLevels = Call(ctx, base, test_version_has_few_levels);
            return True(hasFewLevels) ? 1u : 0u;
        }
        // "Bungie Pro", more room for files, has to be paid: show it in the shop. For this the user's record must be there
        case menu::kBnetPro:
        {
            const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
            const uint32_t userOffset = user * 4176;
            const uint32_t record = userOffset + kUserRecords;
            Store32(record, user);
            if (Load8(kUserRecordIsThere + userOffset) == 0)
                return 0;
            if (Load8(kUserRecordLoads + userOffset) == 0)
                Call(ctx, base, shop_page_show, record, h3::native::Whole{Load64(kUserRecordAccount + userOffset)});
            else
                Call(ctx, base, shop_page_show, record, 0u);
            return 0;
        }
        default:
            return 0;
        }
    };
    if (listName == menu::kSidebar)
    {
        const uint32_t isUsed = PressLine();
        if (True(isUsed))
            return isUsed;
    }
    // Otherwise it works as on every main page
    return Call(ctx, base, main_page_press_line, screen, event, listName, list, data);
})

// Tells which columns a list has that is put together from four others.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824AEAA0, joined_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kName, names::kImage, names::kTitle, menu::kMessage, names::kEnabled });
    return ctx.r3.u32;
})

// Looks up a text in the line of one of the four lists that a list is put together from.
//   In:  r3 list: the list {.., +272 the four lists, +288 the chosen line of each}
//        r4 line: which of the four
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824AEB28, joined_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    if (line > 3)
        return 0;
    const uint32_t value = Load32(((line + 68) << 2) + list);
    return CallMethod(ctx, base, value, 44, Load32(((line + 72) << 2) + list));
})

// Looks up a number in the line of one of the four lists that a list is put together from.
//   In:  r3 list: the list {.., +272 the four lists, +288 the chosen line of each}
//        r4 line: which of the four
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824AEB68, joined_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    if (line > 3)
        return 0;
    const uint32_t value = Load32(((line + 68) << 2) + list);
    return CallMethod(ctx, base, value, 52, Load32(((line + 72) << 2) + list));
})

// Chooses a line of the record page's list of ranks. The list is put together from four others; one of these gets a chosen line, by the
// number in its column "value".
//   In:  r3 list: the list {.., +272 the four lists, .., +288 the chosen line of each}
//        r4 which: which of the four
//        r5 the number
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AEBA8, joined_list_choose, {
    const uint32_t list = ctx.r3.u32, which = ctx.r4.u32, number = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    if (int32_t(which) >= 4)
        return list;
    // The part, one of the four lists
    const uint32_t part = Load32(((which + 68) << 2) + list);
    if (part == 0)
        return list;
    const uint32_t firstLine = CallMethod(ctx, base, part, 24, which, number);
    if (firstLine == kNone)
        return firstLine;
    // Look for the line
    // Look for the line with this number, from the first one on
    for (uint32_t line = firstLine; line != kNone; line = CallMethod(ctx, base, part, 28, line))
    {
        const uint32_t hasNumber = CallMethod(ctx, base, part, 44, line, names::kValue, frame.Address(0));
        if (!True(hasNumber) || Load32(frame.Address(0)) != number)
            continue;
        if (line == kNone)
            return hasNumber;
        // Found: remember it
        Store32(((which + 72) << 2) + list, line);
        return hasNumber;
    }
    return ctx.r3.u32;
})

// Makes the lists of the record page and puts the four lists with the insignia of the ranks together: recruits, Spartans, officers, and
// those of the campaign.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824AEE50, record_page_make_rank_list, {
    constexpr uint32_t kJoinedListFunctions = 0x820513D8;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t result = Call(ctx, base, screen_make_lists, screen);
    const uint32_t training = FindList(screen, menu::kInsigniaTraining);
    const uint32_t spartan = FindList(screen, menu::kInsigniaSpartan);
    const uint32_t officer = FindList(screen, menu::kInsigniaOfficer);
    const uint32_t campaign = FindList(screen, menu::kInsigniaCampaign);
    // Only if all four are there
    if (training == 0 || spartan == 0 || officer == 0 || campaign == 0)
        return result;
    // {.., +4 its name, .., +272 the four lists, +288 which line of each}
    const uint32_t joined = Call(ctx, base, menu_memory_allocate, 304u);
    if (joined == 0)
        return 0;
    Store32(joined + 4, 0);
    Store32(joined + 264, 0);
    Store32(joined + 272, training);
    Store32(joined + 276, spartan);
    Store32(joined + 280, officer);
    Store32(joined + 284, campaign);
    Store32(joined, kJoinedListFunctions);
    FillWords(joined + 288, kNone, 4);
    // It gets its name, and the page keeps it with its other lists
    const uint32_t isMade = CallMethod(ctx, base, joined, 4, menu::kInsigniaData);
    return KeepList(ctx, base, screen, joined, isMade);
})

// Gives parts of the record page the color of the player whom the record is about.
//   In:  r3 screen: the page {.., +6849 (byte) the color}
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824AF688, record_page_refresh_colors, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, widget_refresh_inside, screen, second);
    // All pictures with the name "base_color" get it. The first is found by its name
    const uint32_t first = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kBaseColor);
    if (first == 0)
        return 0;
    for (uint32_t picture = first; picture != 0; picture = Call(ctx, base, widget_find_child_by_type_second_list, picture, widgets::kPicture))
    {
        if (Load32(picture + 64) == menu::kBaseColor)
            Call(ctx, base, widget_color_apply, picture, Signed8(Load8(screen + 6849)), 0u);
        // The next picture of the page
    }
    return ctx.r3.u32;
})

// A line of the record page was pressed. The list of the ranks does nothing then.
//   In:  r3 screen: the page
//        r4 event: what happened
//        r5 listName: the list's name
//        r6 list: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824AF700, record_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32;
    // The ranks are only there to be looked at
    if (listName == menu::kInsigniaData)
        return 0;
    return Call(ctx, base, main_page_press_line, screen, event, listName, list, data);
})

// A button was pressed on the record page: B goes back.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824AF738, record_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // B: back to the page before
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kB)
    {
        Call(ctx, base, main_page_go_back, screen);
        return 1;
    }
    // All other buttons work as on every main page
    return Call(ctx, base, main_page_handle_event, screen, event);
})

// Gives the player's emblem and its colors to a picture on the record page. The page with shared files uses this, too.
//   In:  r3 screen: the page {.., +6854 the emblem and its colors}
//        r4 part: the part that asks: {.., +64 its name}
//        r5 lookAt: where to put them, 8 bytes
//   Out: r3 = 1 if this part shows them
// (name unconfirmed)
H3_REPLACE_INT(824AF870, record_page_get_player_look, {
    const uint32_t screen = ctx.r3.u32, part = ctx.r4.u32, lookAt = ctx.r5.u32;
    if (Load32(part + 64) != menu::kPlayerEmblem)
        return 0;
    // Four numbers of 2 bytes
    for (uint32_t offset = 0; offset < 8; offset += 2)
        Store16(lookAt + offset, Load16(screen + 6854 + offset));
    return 1;
})

// The message that opens the page where a player chooses what kind of file to store. It tells the page whose place is filled, and how
// much room there is.
//   In:  r3 message: {.., +64 whose files, +72 the user's own account, +80 which place, +84 how much is stored, +88 how much fits}
//        r4 screen: the page {.., +6792 the same in the same order}
// (name unconfirmed)
H3_REPLACE_INT(824AF8C8, file_category_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Everything goes from the message to the page as it is
    const uint32_t used = Load32(message + 84);
    const uint32_t place = Load32(message + 80);
    const uint64_t ownAccount = Load64(message + 72);
    const uint64_t owner = Load64(message + 64);
    Store32(screen + 6816, Load32(message + 88));
    Store32(screen + 6812, used);
    // Which place, and whose files these are
    Store32(screen + 6808, place);
    Store64(screen + 6800, ownAccount);
    Store64(screen + 6792, owner);
    return ctx.r3.u32;
})

// The message that opens the page where a player chooses which file to store. It tells the page whose place is filled, how much room
// there is, and which kind of file it is.
//   In:  r3 message: {.., +64 whose files, +72 the user's own account, +80 which place, +84 how much is stored, +88 how much fits, +92 the kind}
//        r4 screen: the page {.., +6792 the same in the same order}
// (name unconfirmed)
H3_REPLACE_INT(824AF8F8, file_choice_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Everything goes from the message to the page as it is
    const uint32_t room = Load32(message + 88);
    const uint32_t used = Load32(message + 84);
    const uint32_t place = Load32(message + 80);
    const uint64_t ownAccount = Load64(message + 72);
    const uint64_t owner = Load64(message + 64);
    Store32(screen + 6820, Load32(message + 92));
    Store32(screen + 6816, room);
    Store32(screen + 6812, used);
    // Which place, and whose files these are
    Store32(screen + 6808, place);
    Store64(screen + 6792, owner);
    Store64(screen + 6800, ownAccount);
    return ctx.r3.u32;
})

// The message that opens the page with the details of a shared file gives it all that is known of the file and of its owner.
//   In:  r3 message: {.., +64 whose files, +72 the user's own account, +80 which place, .., +88 the file, 304 bytes, +392 the owner's record, 92
//        bytes}
//        r4 screen: the page {.., +6792 the accounts, +6808 the place, .., +6816 the file, +7120 the record}
// (name unconfirmed)
H3_REPLACE_INT(824AF930, file_details_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint64_t ownAccount = Load64(message + 72);
    const uint64_t owner = Load64(message + 64);
    Store32(screen + 6808, Load32(message + 80));
    Store64(screen + 6800, ownAccount);
    Store64(screen + 6792, owner);
    // The file, and what the record page knows of its owner
    Call(ctx, base, memory_copy, screen + 6816, message + 88, 304u);
    return Call(ctx, base, memory_copy, screen + 7120, message + 392, 92u);
})

// The message that opens the page with a file that is being sent or fetched gives it the file's name and what is known of it.
//   In:  r3 message: {.., +60 the name, +80 what is known, 296 bytes, .., +376 (byte) it is the first one in the row}
//        r4 screen: the page {.., +6792 the name, .., +6816 what is known, .., +7112 (byte) the first one}
// (name unconfirmed)
H3_REPLACE_INT(824AF9A0, transfer_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isFirst = Load8(message + 376);
    // At most 16 letters of the name
    Call(ctx, base, csstrncpy, screen + 6792, message + 60, 17u);
    const uint32_t result = Call(ctx, base, memory_copy, screen + 6816, message + 80, 296u);
    Store8(screen + 7112, isFirst);
    return result;
})

// Tells which columns the list of a player's files on the internet has: 11 of them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = 0x1002C, one of the columns
// (name unconfirmed)
H3_REPLACE_INT(824AF9F0, online_file_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kName, names::kDescription, menu::kAuthor, menu::kFilename });
    // The next ones
    AddColumns(columns, countAt, { menu::kSize, menu::kDate, menu::kType, menu::kGameEngineIndex });
    // The last ones
    AddColumns(columns, countAt, { menu::kMapId, menu::kBnetPro, menu::kBnetProImportant });
    return menu::kType;
})

// Looks up a text in the list of a player's files on the internet, such as the name of a file.
//   In:  r3 list: the list {.., +280 304 bytes for each line, .., +7880 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824AFD08, online_file_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    // No such line
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 7880)))
        return 0;
    // What is in the line: 1 a file that is on its way, with its head at +312; 2 a file, with its head at +304; otherwise no file
    const uint32_t lineEntry = line * 304 + list;
    const uint32_t lineKind = Load32(lineEntry + 280);
    if (lineKind == 1)
        return Call(ctx, base, stored_file_head_get_text, lineEntry + 312, column, textAt);
    if (lineKind == 2)
        return Call(ctx, base, stored_file_head_get_text, lineEntry + 304, column, textAt);
    return 0;
})

// Looks up a number in the list of a player's files on the internet.
//   In:  r3 list: the list {.., +272 the user, .., +280 304 bytes for each line, .., +7880 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824AFD68, online_file_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 7880)))
        return 0;
    // What is in the line: 1 a file that is on its way, with its head at +312, 2 a file, with its head at +304, 3 an empty place that one can
    // only use with "Bungie Pro", which has to be paid
    const uint32_t lineEntry = line * 304 + list;
    const uint32_t lineKind = Load32(lineEntry + 280);
    switch (column)
    {
    case menu::kItem:
        Store32(numberAt, line + 1);
        return 1;
    // How far sending or fetching it is
    case menu::kStatus:
        if (lineKind != 1)
            return 0;
        Store32(numberAt, Load32(lineEntry + 564));
        return 1;
    case menu::kBnetPro:
        Store32(numberAt, lineKind == 3 ? 1u : 0u);
        return 1;
    // The same, but only once the record of the user was fetched (state 3)
    case menu::kBnetProImportant:
    {
        const uint32_t user = Load32(list + 272);
        const uint32_t userOffset = user * 4176;
        Store32(kUserRecords + userOffset, user);
        Store32(numberAt, Load32(lineEntry + 280) == 3 && Load32(kUserRecordState + userOffset) == 3 ? 1u : 0u);
        return 1;
    }
    // All else is in the head of the file
    default:
        if (lineKind == 1)
            return Call(ctx, base, stored_file_get_number_for_text, lineEntry + 312, column, numberAt);
        if (lineKind != 2)
            return 0;
        return Call(ctx, base, stored_file_get_number_for_text, lineEntry + 304, column, numberAt);
    }
})

// Gives the name of the text that says what is with a file: which kind it is, that it is fetched, or that the place is empty.
//   In:  r3 list: the list {.., +280 304 bytes for each line, .., +7880 how many, +7884 they are one's own}
//        r4 line: which line
//        r5 column: which column; only 0x1002B
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824AFE88, online_file_list_get_state_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 7880)) || column != menu::kStatus)
        return 0;
    const uint32_t lineEntry = line * 304 + list;
    // What is in the line: 1 a file that is on its way, 2 a file, 3 a place that one can only use with "Bungie Pro", otherwise nothing
    switch (Load32(lineEntry + 280))
    {
    case 1:
        break;
    case 2:
        Store32(textAt, menu::kDownload);
        return 1;
    case 3:
        Store32(textAt, menu::kBnetProHelp);
        return 1;
    default:
        // An empty place among the user's own files says how to fill it
        Store32(textAt, Load8(list + 7884) == 0 ? menu::kEmpty : menu::kEmptyOwner);
        return 1;
    }
    Store32(textAt, kNone);
    // How far sending or fetching it is, 1 to 8
    constexpr uint32_t kTexts[8] = {menu::kUploadPending, menu::kPreparingBeforeUpload, menu::kUploading, menu::kUploading,
        menu::kDownloadPending, menu::kDownloading, menu::kPreparingAfterDownload, menu::kPreparingAfterDownload};
    const uint32_t step = Load32(lineEntry + 564) - 1;
    if (step < 8)
        Store32(textAt, kTexts[step]);
    return Load32(textAt) != kNone ? 1u : 0u;
})

// Makes the lists of the page with a player's files on the internet: those of every record page, and the files.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824B03F0, online_file_page_make_lists, {
    constexpr uint32_t kFileListFunctions = 0x820515F8, kFileListBegin = 0x820515FC;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, record_page_make_rank_list, screen);
    // The list with the files {.., +268 the files, +272 the user, .., +7880 how many, +7884 (byte) they are the user's own}
    const uint32_t fileList = Call(ctx, base, menu_memory_allocate, 7888u);
    if (fileList == 0)
        return 0;
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t isOwn = Call(ctx, base, online_file_page_is_own, screen);
    Store32(fileList + 272, firstController);
    Store8(fileList + 7884, isOwn);
    Store32(fileList, kFileListFunctions);
    Store32(fileList + 4, 0);
    Store32(fileList + 264, 0);
    Store32(fileList + 7880, 0);
    Store32(fileList + 268, screen + 6936);
    // It gets its name, and the page keeps it
    const uint32_t isMade = CallIndirect(ctx, base, Load32(kFileListBegin), fileList, menu::kSlots);
    return KeepList(ctx, base, screen, fileList, isMade);
})

// Closes the page with a player's files on the internet, and stops what it fetches.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824B04D8, online_file_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, file_request_cancel, screen + 6936);
    return Call(ctx, base, screen_close_and_free, screen);
})

// Is a user signed in to the online service with an own account? Guests of somebody else can't share files.
//   In:  r3 controller: which user
//        r4 hasNoStorageAt: gets 1 if there is no place for files on this console, otherwise 0; may be 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824B09E0, user_has_online_account, {
    const uint32_t controller = ctx.r3.u32, hasNoStorageAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Answer = [&](uint32_t hasAccount, uint32_t hasNoStorage) {
        if (hasNoStorageAt != 0)
            Store32(hasNoStorageAt, hasNoStorage);
        return hasAccount;
    };
    // Without a place for files on this console nothing can be fetched or sent
    if (Load8(kHasStorage) == 0)
        return Answer(0, 1);
    const uint32_t userOffset = controller * 2512;
    const uint32_t user = userOffset + kConsoleUsers;
    // Only a user with an account of the online service, who isn't the guest of somebody else, can share files
    const uint32_t isOnline = Call(ctx, base, local_user_is_online, user);
    // Not signed in
    if (!True(isOnline))
        return Answer(0, 0);
    const uint32_t isOnlineGuest = Call(ctx, base, user_is_online_guest, user);
    return Answer(True(isOnlineGuest) ? 0 : 1, 0);
})
