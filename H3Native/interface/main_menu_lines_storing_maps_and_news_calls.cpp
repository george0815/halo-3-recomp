// Functions for menus: the lines of the main menu, answers of the pause menu, storing maps of the level editor, the news from the
// internet, and the page with a player's record.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "interface/widget_kinds.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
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
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219C310, saved_game_read_header);
H3_GAME_FUNCTION(8219F2F0, session_start_data_clear_second);
H3_GAME_FUNCTION(8219F818, shared_state_set_first_number);
H3_GAME_FUNCTION(8219F8A0, shared_state_set_next_game);
H3_GAME_FUNCTION(8219F938, shared_state_set_part);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BEC80, language_get_short_name);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEB10, saved_thing_set_name);
H3_GAME_FUNCTION(821D3820, map_variant_make_like_stored);
H3_GAME_FUNCTION(821D38F0, map_variant_give_places_to_all_games);
H3_GAME_FUNCTION(821D4038, forge_map_copy_for_storing);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E7CA8, stored_file_open_for_writing);
H3_GAME_FUNCTION(821E7D88, stored_file_create_begin);
H3_GAME_FUNCTION(821EADA8, save_texts_set);
H3_GAME_FUNCTION(821EAE38, save_texts_clear);
H3_GAME_FUNCTION(821EB020, stored_file_make_name_free);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(822114B0, statistics_get_step);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(82284128, stored_file_rename);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284E08, stored_file_get_path_by_number);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823B22F0, session_ask_to_end_match);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(8246F570, custom_music_show_message_once);
H3_GAME_FUNCTION(824790C8, lobby_open_of_kind);
H3_GAME_FUNCTION(82479300, lobby_set_network_kind);
H3_GAME_FUNCTION(824795F8, session_kind_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(82483608, menu_get_text);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(82484158, rank_get_full_text);
H3_GAME_FUNCTION(82484240, number_get_text_with_words);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486A48, screen_set_text_of_part);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(82492460, picture_widget_load_from_memory);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824A8B70, main_menu_count_users);
H3_GAME_FUNCTION(824AB428, screen_handle_leave_answer);
H3_GAME_FUNCTION(824ABD30, forge_page_prepare_map_file);
H3_GAME_FUNCTION(824AD848, forge_page_show_storing);
H3_GAME_FUNCTION(824ADA98, file_name_clean);
H3_GAME_FUNCTION(824AEBA8, joined_list_choose);
H3_GAME_FUNCTION(824E80B8, player_figure_set_look);
H3_GAME_FUNCTION(824E8828, main_page_update);
H3_GAME_FUNCTION(824E8A28, main_page_close_all);
H3_GAME_FUNCTION(8257B9B0, experience_get_next_grade);
H3_GAME_FUNCTION(8257BA88, experience_get_level_for_next_rank);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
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
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kAlmostNothing2 = 0x8202490C;  // 0.0001: a very small number
    constexpr uint32_t kFileRequestFunctions = 0x82044674;  // the functions of the request for a file
    constexpr uint32_t kNewsFile = 0x82045214;  // the name of the file with the news
    constexpr uint32_t kNewsPictureFile = 0x82045220;  // the name of the file with their picture
    constexpr uint32_t kScreenFunctions = 0x8204E940;  // the functions of the simplest screen
    constexpr uint32_t kNameFormat = 0x820512F4;  // how a name is written behind a word
    constexpr uint32_t kResumeUser = 0x828975A0;  // whose game
    constexpr uint32_t kRecordText1 = 0x8315BA58;  // its first text
    constexpr uint32_t kRecordText2 = 0x8315BC58;  // its second text
}

// Does what the chosen line of the main menu says: opens a lobby, begins a campaign or goes on with a stored one, or goes back to the title.
//   In:  r3 screen: the main menu {.., +64 its name, .., +200 where the light is, .., +6798 (byte) 1 = no campaign can begin now}
//        r4 event: what was pressed {.., +16 the user, .., +36 (byte)}
//        r5 listName: the name of the list
//        r6 the list
//        r7 data: the list's lines
//   Out: r3 = 1 if something was done
// (name unconfirmed)
H3_REPLACE_INT(824A9390, main_menu_press_line, {
    constexpr uint32_t kDifficultyRequestFunctions = 0x82050CB0, kUserBytes = 2512, kIsGuest = 4, kNothing = 255;
    constexpr uint32_t kLeaveGame = 262, kMultiplayer = 819;  // names of lines
    enum Lobby : uint32_t { kForCampaign = 0, kForMatchmaking = 1, kForOwnRules = 2, kForMapEditor = 3, kForFilms = 4 };
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 244128);
    const uint32_t isShownAt = frame.Address(0), actionAt = frame.Address(4), onlyUserAt = frame.Address(8);
    // Not while the picture gets dark
    if (Load8(kMenuFadeIsOn) != 0 || Real(kMenuFade) > Real(kAlmostNothing2) || listName != menu::kMainMenu)
        return 0;
    Store32(actionAt, kNone);
    const uint32_t line = CallMethod(ctx, base, list, 20);
    if (!True(CallMethod(ctx, base, data, 52, line, names::kName, actionAt)))
        return 0;
    const uint32_t action = Load32(actionAt);

    const auto User = [event] { return Load32(event + 16); };
    const auto OpenLobby = [&](Lobby lobby) {
        Call(ctx, base, shared_state_set_first_number, action);
        Call(ctx, base, lobby_open_of_kind, lobby);
        return 1u;
    };
    const auto Say = [&](uint32_t message) {
        Call(ctx, base, player_message_show, kPlayerMessages, message, 0u, 0u, User(), 0u, 1u);
        return 1u;
    };
    // Music of the player's own goes on in the campaign. That is said once, and then they have to press again
    const auto MusicMessageIsShown = [&] {
        Store8(isShownAt, 0);
        Call(ctx, base, custom_music_show_message_once, isShownAt);
        return Load8(isShownAt) != 0;
    };
    const auto SetResumingUser = [&](uint32_t user) {
        Barrier();
        Exchange(base, kResumingUser, user);
    };
    const auto CanBegin = [&] {
        if (Load8(screen + 6798) == 0)
        {
            Call(ctx, base, shared_state_set_first_number, action);
            return true;
        }
        Call(ctx, base, menu_play_sound, 0u, kNone);
        return false;
    };

    switch (action)
    {
    case menu::kCampaign:
        return MusicMessageIsShown() ? 0 : OpenLobby(kForCampaign);
    case menu::kMatchmaking:
        return OpenLobby(kForMatchmaking);
    case kMultiplayer:
        return OpenLobby(kForOwnRules);
    case menu::kMapeditor:
        return OpenLobby(kForMapEditor);
    case menu::kTheater:
        return OpenLobby(kForFilms);
    case kLeaveGame:
        // The picture gets dark, and when that is over the title is shown (main_menu_update)
        if (Load8(event + 36) == 0 && Load32(kMainMenuChoice) == kNone)
        {
            Store8(kMenuFadeIsOn, 1);
            Store32(kMainMenuChoice, Call(ctx, base, system_milliseconds));
        }
        return 1;
    case names::kLocked:
    {
        const uint32_t request = Call(ctx, base, menu_memory_allocate, 60u);
        if (request == 0)
            return 0;
        Call(ctx, base, screen_request_construct, request, menu::kAlphaLockedDown, kNothing, 4u, menu::kTopMost);
        Call(ctx, base, menu_message_post, request);
        return 1;
    }
    case menu::kStartNewCampaign:
    {
        if (!CanBegin())
            return 1;
        // Only for one player. Guests count, too
        uint32_t users = 0;
        for (uint32_t i = 0; i < 4; ++i)
            if (const uint32_t user = kConsoleUsers + i * kUserBytes;
                True(Call(ctx, base, user_is_signed_in, user)) || (Load16(user) & kIsGuest) != 0)
                ++users;
        if (users != 1)
            return Say(alerts::kCampaignStartNewCampaignOnlyOnePlayer);
        const uint32_t settings = User() * kUserBytes;
        if (kUserSettingsKept + settings == 0)
            return 1;
        SetResumingUser(kNone);
        if (MusicMessageIsShown())
            return 1;
        // Ask for the difficulty
        const uint32_t request = Call(ctx, base, menu_memory_allocate, 76u);
        if (request == 0)
            return 1;
        const uint32_t difficulty = Load32(kUserDifficulty + settings), above = Load32(screen + 64), user = User();
        const uint32_t window = Call(ctx, base, screen_get_window, screen);
        Call(ctx, base, screen_request_construct, request, menu::kCampaignSelectDifficulty, user, window, above);
        Store32(request + 60, 0);
        Store32(request + 64, 1);
        Store32(request + 72, difficulty);
        Store32(request + 68, 3005);  // the first mission's number
        Store32(request, kDifficultyRequestFunctions);
        Store32(request + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, request);
        return 1;
    }
    case menu::kResumeCampaign:
    {
        if (!CanBegin())
            return 1;
        if (Call(ctx, base, main_menu_count_users, screen, onlyUserAt) != 1)
            return Say(alerts::kCampaignResumeCampaignOnlyOnePlayer);
        const uint32_t user = Load32(onlyUserAt);
        if (User() != user)
            return 1;
        // Read the stored game's description
        const uint32_t description = frame.Address(16), next = frame.Address(63520);
        Call(ctx, base, game_description_clear, description);
        if (!True(Call(ctx, base, saved_game_read_header, user, description)))
            return Say(alerts::kCampaignResumeCampaignFailedToReadSavedGame);
        if (MusicMessageIsShown())
            return 1;
        // The next game is like the present one {(byte) there is something, +4 the campaign, +8 the mission, +12 the difficulty, ..}, except for
        // these
        Call(ctx, base, session_start_data_clear_second, next);
        Call(ctx, base, memory_copy, next, Call(ctx, base, game_state_get_for_reading), 0x2C120u);
        const uint32_t difficulty = SignedShort(description + 316);
        Store8(next, 1);
        Store32(next + 12, difficulty);
        Store32(next + 4, Load32(description + 28));
        Store32(next + 8, Load32(description + 32));
        Call(ctx, base, shared_state_set_next_game, next);
        SetResumingUser(user);
        if (!True(Call(ctx, base, lobby_open_of_kind, kForCampaign)))
            return 1;
        // The lobby goes on with it by itself (see kPendingJoin)
        Store8(kPendingJoinIsOn, 1);
        Store32(kResumeUser, user);
        Store32(kPendingJoinReason, 1);
        return 1;
    }
    default:
        return 0;
    }
})

// Handles the answers to the questions of the pause menu: end the match, leave with the changed map, or who may join.
//   In:  r3 the screen
//        r4 event: the event {.., +16 the user, .., +24 the answer, 0 = the first one, +28 which question}
//   Out: r3 = 1 if it was handled
// (name unconfirmed)
H3_REPLACE_INT(824AACD0, pause_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64096);
    constexpr uint32_t kMapState = 58680, kMapStateBytes = 57768;
    const auto Answer = [event] { return Load32(event + 24); };
    const auto Question = [event] { return Load32(event + 28); };
    // Leaving is the same for all pages
    if (const uint32_t isHandled = Call(ctx, base, screen_handle_leave_answer, screen, event); True(isHandled))
        return isHandled;
    switch (Question())
    {
    case questions::kInGameEndGame:
        // Only the leading console may end the match
        if (Answer() == 0)
        {
            if (True(Call(ctx, base, network_session_is_host)))
                Call(ctx, base, session_ask_to_end_match);
            Call(ctx, base, main_page_close_all, screen);
        }
        return 1;
    case questions::kInGameSaveMap:
        // The lobby gets the map as it was changed: {the kind of lobby, +4 what was chosen, +12 the map}. (The original doesn't set the kind here, so
        // it is what was on the stack before; forge_page_finish_storing sets it to the level editor)
        if (Answer() == 0)
        {
            const uint32_t choice = frame.Address(0), state = Call(ctx, base, game_state_get_for_reading);
            Call(ctx, base, memory_copy, choice + 4, state + kMapState, kMapStateBytes);
            Call(ctx, base, forge_map_copy_for_storing, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, choice + 12);
            Call(ctx, base, shared_state_set_part, choice);
            Call(ctx, base, main_page_close_all, screen);
        }
        return 1;
    case questions::kInGameChangeNetworkPrivacy:
    {
        // Who can join from now on: the first three answers, or it stays as it is
        const uint32_t kind = Call(ctx, base, session_kind_get), answer = Answer();
        Call(ctx, base, lobby_set_network_kind, answer < 3 ? answer : kind);
        return 1;
    }
    case questions::kNeedToSelectStorageDeviceToSave:
        if (Answer() == 0)
            Call(ctx, base, user_begin_sign_in_check, Load32(event + 16));
        return 1;
    }
    return 0;
})

namespace
{
    // The page of the level editor while a map is stored, which goes on in the background: the work that makes a new file, the one that writes
    // into it, and the one that writes over an old file (kNone: there is none); whether it worked and whether it is finished (1 = yes); and
    // which file it is
    constexpr uint32_t kMakesFile = 123064, kWritesNewFile = 123068, kWritesOldFile = 123072, kHasWorked = 123076, kIsFinished = 123080,
                       kFileOfMap = 123084;
    constexpr uint32_t kStoredListBytes = 672;  // the list of all that a user has stored

    // Reads a number that another thread writes
    uint32_t ReadShared(uint32_t at)
    {
        const uint32_t value = Load32(at);
        Barrier();
        return value;
    }

    // Tells the players that a map couldn't be stored
    void SayThatItFailed(PPCContext& ctx, uint8_t* base, uint32_t message)
    {
        Call(ctx, base, player_message_show, kPlayerMessages, message, 0u, 0u, 255u, 0u, 1u);
    }

    // Storing is over: lets the file go, and the page can do something else again
    void EndStoring(PPCContext& ctx, uint8_t* base, uint32_t page)
    {
        if (ReadShared(page + kFileOfMap) != kNone)
        {
            const uint32_t user = Load32(page + 64776), file = ReadShared(page + kFileOfMap);
            Call(ctx, base, content_file_let_go, kStoredFiles + user * kStoredListBytes, file, 0u);
            Barrier();
            Exchange(base, page + kFileOfMap, kNone);
        }
        Store32(page + 6920, 0);
        Store32(page + 6924, kNone);
        Store32(page + 6928, 0);
    }
}

// Looks whether a map was stored over its old file: tells it with a message if that failed, and closes the file.
//   In:  r3 page: the page {.., +6920 what it does, +6924 which question is open, +6928 the answer, .., +64776 the user, .., +123072 the work ..}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AC028, forge_page_finish_storing, {
    constexpr uint32_t kMapState = 58680, kMapStateBytes = 57768, kLevelEditor = 3;
    const uint32_t page = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64128);
    if (Load32(page + kWritesOldFile) == kNone)
        SayThatItFailed(ctx, base, alerts::kSaveMapVariantFailed);
    else
    {
        // Still being written?
        if (ReadShared(page + kIsFinished) != 1)
            return page;
        if (ReadShared(page + kHasWorked) == 1)
        {
            // The lobby gets the stored map, too {3 the level editor, +4 what was chosen {(byte) there is something, +1 (byte) 1, .., +8 the map}}
            const uint32_t choice = frame.Address(0), map = choice + 12, globals = TlsSlot(ctx, tls::kGameEngineGlobals);
            const uint32_t state = Call(ctx, base, game_state_get_for_reading);
            Store32(choice, kLevelEditor);
            Call(ctx, base, memory_copy, choice + 4, state + kMapState, kMapStateBytes);
            Call(ctx, base, forge_map_copy_for_storing, globals + 120, map);
            Call(ctx, base, map_variant_give_places_to_all_games, map);
            Call(ctx, base, map_variant_make_like_stored, map);
            Store8(choice + 5, 1);
            Call(ctx, base, shared_state_set_part, choice);
        }
        else
            SayThatItFailed(ctx, base, alerts::kSaveGameEditFailed);
        // This work is done; the page can begin with another
        Store32(page + kWritesOldFile, kNone);
    }
    EndStoring(ctx, base, page);
    return ctx.r3.u32;
})

// Goes on with storing a map as a new file, a step at each call: waits until the name is typed, makes the file, writes the map into it, and
// then tells the lobby.
//   In:  r3 page: the page {.., +6920 what it does, +6924 1 = a question is open, +6928 the answer: 1 yes, 2 no, .., +6936 the head of the
//        file, .., +64776 the user, +64780 the console's page for writing, +64784 the name, .., +123064 the work ..}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AC1E0, forge_page_continue_storing, {
    constexpr uint32_t kMapState = 58680, kMapStateBytes = 57768, kLevelEditor = 3, kMapFileBytes = 57840, kKindMap = 10;
    const uint32_t page = ctx.r3.u32, name = page + 64784, header = page + 6936;
    GuestFrame frame(ctx, base, 64976);
    const auto User = [page] { return Load32(page + 64776); };
    const auto Keyboard = [page] { return Load32(page + 64780); };
    const auto Match = [&ctx] { return TlsSlot(ctx, tls::kGameEngineGlobals); };  // {.., +120 the map, .., +160 its author, .., +376 the level}
    const auto SayFailed = [&] { SayThatItFailed(ctx, base, alerts::kSaveMapVariantFailed); };
    // Begins to make the file, in the background
    const auto BeginFile = [&] {
        const uint32_t work = Call(ctx, base, stored_file_create_begin, User(), name, kKindMap, page + kHasWorked, page + kIsFinished,
            page + kFileOfMap);
        Store32(page + kMakesFile, work);
        return work != kNone;
    };
    // Uses the name that the player has typed, if there is one. Out: whether it goes on
    const auto TakeTypedName = [&] {
        const uint32_t typed = frame.Address(0);
        if (Load16(Keyboard() + 6) != 4)
            return false;
        const uint32_t files = kStoredFiles + Call(ctx, base, widget_get_first_controller, page) * kStoredListBytes;
        Call(ctx, base, wide_string_copy_256, typed, Keyboard() + 16);
        Call(ctx, base, file_name_clean, typed);
        if (!True(Call(ctx, base, allocation_is_live, files)))
            return false;
        const uint32_t user = Call(ctx, base, widget_get_first_controller, page);
        if (!True(Call(ctx, base, stored_file_rename, files, user, typed, 1u)))
            return false;
        Call(ctx, base, ustrncpy, name, typed, 256u);
        if (!BeginFile())
        {
            SayFailed();
            return false;
        }
        Call(ctx, base, saved_thing_set_name, Match() + 120, name);
        Call(ctx, base, forge_page_show_storing, page, User());
        return true;
    };

    bool isOver = false;
    if (const uint32_t keyboard = Keyboard(); keyboard != 0 && Load32(keyboard + 8) < 4)
    {
        // The console's page for writing: 1 to 3 it is still open, 4 a text was written
        if (Short(keyboard + 6) >= 1 && Short(keyboard + 6) <= 3)
            return page;
        isOver = !TakeTypedName();
        CallMethod(ctx, base, Keyboard(), 28);
        Store32(Keyboard() + 8, kNone);
    }
    else if (Load32(page + 6924) == 1)
    {
        // The player was asked something, and has answered
        const uint32_t answer = Load32(page + 6928);
        if (answer != 1 && answer != 2)
            return page;
        if (answer == 2)
            isOver = true;
        else if (BeginFile())
            Call(ctx, base, forge_page_show_storing, page, User());
        else
        {
            SayFailed();
            isOver = true;
        }
        Store32(page + 6924, kNone);
        Store32(page + 6928, 0);
    }
    else if (Load32(page + kMakesFile) != kNone)
    {
        if (ReadShared(page + kIsFinished) != 1)
            return page;
        // The new file is there: write the map into it. (If it couldn't be made, that is told twice: here, and with the next call, which finds
        // no work at all)
        if (ReadShared(page + kHasWorked) != 1)
            SayFailed();
        else if (ReadShared(page + kFileOfMap) == kNone)
        {
            SayFailed();
            isOver = true;
        }
        else
        {
            const uint32_t author = frame.Address(512), typed = Keyboard() + 16;
            Call(ctx, base, utf8_string_to_wide, Match() + 160, author, 128u);
            Call(ctx, base, forge_page_prepare_map_file, page, header, typed, author, Load32(Match() + 376), Match() + 120);
            const uint32_t file = ReadShared(page + kFileOfMap);
            const uint32_t work = Call(ctx, base, stored_file_open_for_writing, User(), file, 0u, header, kMapFileBytes, page + kHasWorked,
                page + kIsFinished);
            Store32(page + kWritesNewFile, work);
            if (work == kNone)
            {
                SayFailed();
                isOver = true;
            }
        }
        Store32(page + kMakesFile, kNone);
    }
    else if (Load32(page + kWritesNewFile) == kNone)
    {
        SayFailed();
        isOver = true;
    }
    else
    {
        if (ReadShared(page + kIsFinished) != 1)
            return page;
        if (ReadShared(page + kHasWorked) != 1)
            SayFailed();
        else if (ReadShared(page + kFileOfMap) != kNone && ReadShared(page + kFileOfMap) != kNone)  // (twice, as in the original)
        {
            // It is stored: the lobby gets the map and where its file is {3 the level editor, +4 what was chosen {(byte) there is something, +1
            // (byte) 1, .., +8 the map, .., +57496 (byte) 1 there is a file, +57500 1 (which kind of place), .., +57512 its path}}
            const uint32_t choice = frame.Address(768), map = choice + 12, user = User();
            const uint32_t state = Call(ctx, base, game_state_get_for_reading);
            Store32(choice, kLevelEditor);
            Call(ctx, base, memory_copy, choice + 4, state + kMapState, kMapStateBytes);
            Call(ctx, base, stored_file_get_path_by_number, kStoredFiles + user * kStoredListBytes, ReadShared(page + kFileOfMap), choice + 57516);
            Store8(choice + 57500, 1);
            Store32(choice + 57504, 1);
            Store8(choice + 5, 1);
            Call(ctx, base, forge_map_copy_for_storing, Match() + 120, map);
            Call(ctx, base, map_variant_give_places_to_all_games, map);
            Call(ctx, base, map_variant_make_like_stored, map);
            Call(ctx, base, shared_state_set_part, choice);
        }
        Store32(page + kWritesNewFile, kNone);
        isOver = true;
    }
    if (isOver)
        EndStoring(ctx, base, page);
    return ctx.r3.u32;
})

// Begins to store the map of the level editor over its old file, if it has one.
//   In:  r3 page: the page {.., +6920 what it does, .., +6936 the head of the file, .., +64776 the user, .., +65296 the map, .., +122792 the
//          file from which the map comes {(byte) there is one, .., +4 on what, 1 = a memory unit, ..}, .., +123072 the work that writes, .., +123084
//          the file in the list}
//        r4 user: which user
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AD310, forge_page_begin_storing, {
    const uint32_t page = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 592);
    constexpr uint32_t kDoes = 6920, kHead = 6936, kUser = 64776, kMap = 65296, kSource = 122792;
    constexpr uint32_t kStores = 1, kIsOnMemoryUnit = 1, kUserListBytes = 672, kMapState = 58680, kMapStateBytes = 57768, kMapFileBytes = 57840;
    // One thing at a time
    if (Load32(page + kDoes) != 0 || Load32(page + kWritesOldFile) != kNone)
        return page;
    // Is there a place where this user stores things? If not, they must choose one first
    const uint32_t stored = kStoredFiles + user * kUserListBytes;
    if (!True(Call(ctx, base, allocation_is_live, stored)))
        return Call(ctx, base, online_ask_to_sign_in, user, Load32(page + 64), Load32(page + 200));
    const uint32_t state = Call(ctx, base, game_state_get_for_reading);
    uint32_t last = Call(ctx, base, memory_copy, page + kMap, state + kMapState, kMapStateBytes);
    // The map has a file already: look for it in the list of all that the user has stored
    if (Load8(page + kSource) != 0 && Load32(page + kSource + 4) == kIsOnMemoryUnit)
    {
        const uint32_t name = frame.Address(0), path = frame.Address(256);
        const uint32_t file =
            Call(ctx, base, content_catalogue_find_by_path, stored, Call(ctx, base, file_reference_make, path, page + kSource + 8, 0u));
        Barrier();
        Exchange(base, page + kFileOfMap, file);
        last = file;
        if (ReadShared(page + kFileOfMap) != kNone)
        {
            // The head of the file {.., the map}, with its name and its description, and then it is written
            const uint32_t head = page + kHead;
            const auto Rules = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
            Call(ctx, base, utf8_string_to_wide, Rules() + 160, name, 128u);
            Call(ctx, base, forge_page_prepare_map_file, page, head, Rules() + 128, name, Load32(Rules() + 376), Rules() + 120);
            const uint32_t fileNow = ReadShared(page + kFileOfMap);
            last = Call(ctx, base, stored_file_open_for_writing, user, fileNow, 0u, head, kMapFileBytes, page + kHasWorked, page + kIsFinished);
            Store32(page + kWritesOldFile, last);
        }
    }
    if (Load32(page + kWritesOldFile) == kNone)
        return last;
    Store32(page + kDoes, kStores);
    Store32(page + kUser, user);
    return Call(ctx, base, forge_page_show_storing, page, user);
})

// Asks for the name under which a map is to be stored, with the console's page for writing.
//   In:  r3 page: the page of the level editor {.., +6920 what it does, .., +64776 the user, +64780 the page for writing {.., +6 its state (2
//        bytes): 1 to 3 = it is open, +8 the user, +12 bits, .., +1680 how many letters}, .., +65296 the map}
//        r4 user: which user
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AD4F0, forge_page_ask_for_name, {
    constexpr uint32_t kDoes = 6920, kUser = 64776, kKeyboard = 64780, kMap = 65296;
    constexpr uint32_t kAsksForName = 2;                                                  // what the page does
    constexpr uint32_t kLevelEditor = 3, kMapState = 58680, kMapStateBytes = 57768;       // in the lobby's choice
    constexpr uint32_t kSaveTexts = 0x73617665, kNameForMap = 0x70000, kKindMap = 10;     // "save", the texts about storing
    constexpr uint32_t kNameLetters = 256, kMostTyped = 16, kKeyboardBits = 0x4001;
    const uint32_t page = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 69664);
    const auto Keyboard = [page] { return Load32(page + kKeyboard); };
    // Only when nothing else is going on
    if (Load32(page + kDoes) != 0 || Keyboard() == 0)
        return page;
    if (const int32_t state = Short(Keyboard() + 6); state >= 1 && state <= 3)
        return page;
    // The settings of the match have a copy of the map {the name, .., +248 the level}
    const uint32_t matchMap = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
    const uint32_t lobby = Call(ctx, base, game_state_get_for_reading);
    if (Load8(lobby + kMapState) == 0)
    {
        // The lobby knows of no map yet: tell it that it is this level, without any changes
        const uint32_t choice = frame.Address(5520), file = choice + 57500;
        Call(ctx, base, memory_fill, choice, 0u, 64068u);
        Store32(choice, kLevelEditor);
        Call(ctx, base, map_variant_begin, choice + 12, Load32(matchMap + 256));
        Call(ctx, base, memory_fill, file, 0u, 272u);
        Store8(file, 1);
        Store32(file + 4, kNone);
        Store8(choice + 4, 1);
        Call(ctx, base, shared_state_set_part, choice);
    }
    const uint32_t name = frame.Address(48), title = frame.Address(1424), description = frame.Address(3472);
    Store16(title, 0);
    Store16(description, 0);
    const uint32_t levelAt = frame.Address(0), level = Load32(matchMap + 256);
    Store32(levelAt, level);
    Call(ctx, base, memory_copy, page + kMap, lobby + kMapState, kMapStateBytes);
    // Which name has the map so far? One that has none is called as its level
    uint32_t oldName = matchMap + 8;
    if (Load16(oldName) == 0 || level == kNone)
        if (const uint32_t facts = frame.Address(560); True(Call(ctx, base, network_session_get_map_ids, frame.Address(36), levelAt))
            && True(Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(levelAt), facts)))
            oldName = facts + 8;
    // Propose a new one, with a number behind it if there is such a file already. The words for the text: {the player, the map's name, ..}
    const uint32_t words = frame.Address(16), player = SignedShort(kUserPlayer + user * 2512);
    Store32(words + 4, oldName);
    Store32(words + 8, 0);
    Store32(words + 12, 0);
    Store32(words + 16, kNone);
    Store32(words, player);
    Call(ctx, base, save_texts_set, words);
    const bool isMade = True(Call(ctx, base, menu_get_text, player, kSaveTexts, kNameForMap, name, kNameLetters));
    if (isMade)
        Call(ctx, base, stored_file_make_name_free, user, kKindMap, name, kNameLetters);
    Call(ctx, base, save_texts_clear);
    if (!isMade)
        CopyText(name, oldName, kNameLetters);
    // Open the page for writing with this name and two texts
    CallMethod(ctx, base, page, 124, menu::kSaveGameSettingsName, title);
    CallMethod(ctx, base, page, 124, menu::kSaveGameSettingsDescription, description);
    Store32(Keyboard() + 8, user);
    Call(ctx, base, keyboard_task_set_text, Keyboard(), name);
    Call(ctx, base, keyboard_task_set_title, Keyboard(), title);
    Call(ctx, base, keyboard_task_set_description, Keyboard(), description);
    Store32(Keyboard() + 1680, kMostTyped);
    Store32(Keyboard() + 12, kKeyboardBits);
    if (const uint32_t isOpen = Call(ctx, base, shared_places_add, Keyboard()); True(isOpen))
    {
        Store32(page + kDoes, kAsksForName);
        Store32(page + kUser, user);
        return isOpen;
    }
    return CallMethod(ctx, base, Keyboard(), 28);
})

// Shows the window that tells that a map is being stored.
//   In:  r3 page: the page {.., +200 its number, .., +123088 since when the window is there}
//        r4 user: which user
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AD848, forge_page_show_storing, {
    const uint32_t page = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t request = Call(ctx, base, menu_memory_allocate, 72u);
    if (request == 0)
        return 0;
    const uint32_t place = Call(ctx, base, screen_get_window, page);
    Call(ctx, base, wait_window_request_construct, request, user, place, menu::kGameVariantSaveProgressTitle, menu::kGameVariantSaveProgressMessage);
    Store32(request + 48, Load32(page + 200));
    const uint32_t last = Call(ctx, base, menu_message_post, request), now = Load32(kMenuTime);
    Barrier();
    // It must stay for a moment, even if storing is over sooner
    Store32(page + 123088, now);
    return last;
})

// Takes the page with the news apart, and gives its memory back if that is wanted.
//   In:  r3 page: the page {functions, .., +6920 the request for the text, .., +11336 the request for the picture, ..}
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(824AE088, news_page_delete, {
    const uint32_t page = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t textRequest = page + 6920, pictureRequest = page + 11336;
    // First the picture, then the text: nothing more is loaded for them
    Store32(pictureRequest, kFileRequestFunctions);
    Call(ctx, base, wanted_file_end, pictureRequest);
    Store32(textRequest, kFileRequestFunctions);
    Call(ctx, base, wanted_file_end, textRequest);
    // What is left is a screen like all others
    Store32(page, kScreenFunctions);
    Call(ctx, base, menu_delete_parts, page);
    if ((options & 1) != 0)
        Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, page);
    return page;
})

// Keeps the page with the news up to date: loads the text and the picture from the internet in the language of the console, and shows them.
//   In:  r3 page: the page {.., +6920 the request for the text, .., +11328 the text, .., +11336 the request for the picture, .., +74456 (byte)
//        1 = the picture is there, +74460 and +74464 for which version of the files on the internet the text and the picture were asked for}
//        r4 time
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AE1E0, news_page_update, {
    constexpr uint32_t kIsLoading = 1, kIsThere = 2, kHasFailed = 3, kIsMissing = 4;  // states of a file from the internet
    constexpr uint32_t kNewsMark = 0x6D6F7464;                                        // "motd", message of the day
    constexpr uint32_t kMostLetters = 511, kAppear = 30, kUserBytes = 2512, kRecordBytes = 4176;
    const uint32_t page = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3216);
    const auto FindPart = [&](uint32_t kind, uint32_t name) { return Call(ctx, base, widget_find_child, page, kind, name); };
    const auto Show = [&](uint32_t kind, uint32_t name, bool isWanted) {
        if (const uint32_t part = FindPart(kind, name); part != 0)
            Call(ctx, base, widget_set_visible, part, isWanted ? 1u : 0u);
    };
    // Is there another version of the files on the internet than the one that this page knows?
    const auto IsNew = [](uint32_t versionAt) {
        const uint32_t version = Load32(kNetworkFilesVersion);
        if (Load32(versionAt) == version)
            return false;
        Store32(versionAt, version);
        return true;
    };
    // Asks for a file in the language of the console {its path, .., +256 0, +260 2, +264 600, +268 1}
    const auto AskFor = [&](uint32_t request, uint32_t file, uint32_t format) {
        Store8(file, 0);
        Store32(file + 256, 0);
        Store32(file + 260, 0);
        Store32(file + 264, 600);
        Store32(file + 268, 0);
        Call(ctx, base, storage_format_path, file);
        if (Load32(kConsoleLanguage) == kNone)
            Store32(kConsoleLanguage, Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage)));
        const uint32_t language = Call(ctx, base, language_get_short_name, Load32(kConsoleLanguage), 0u);
        Call(ctx, base, text_print_more_256, file, format, language);
        Store32(file + 260, 2);
        Store32(file + 268, 1);
        Call(ctx, base, wanted_file_set, request, file);
    };

    Call(ctx, base, main_page_update, page, time);
    // The text of the news. It comes packed
    if (IsNew(page + 74460))
        AskFor(page + 6920, frame.Address(16), kNewsFile);
    const uint32_t dataAt = frame.Address(0), bytesAt = frame.Address(4);
    Store32(bytesAt, 0);
    Store32(dataAt, 0);
    const uint32_t textState = Call(ctx, base, wanted_file_get_state, page + 6920, dataAt, bytesAt);
    if (textState != kIsThere || Load32(dataAt) == 0)
    {
        Store32(page + 11328, 0);
        Store32(page + 11332, 0);
    }
    else if (Load32(page + 11324) != Load32(page + 8596))
        Store32(page + 11328, Call(ctx, base, network_message_unpack, Load32(dataAt), Load32(bytesAt), kNewsMark, 1u, 0u, page + 11332));
    // Show it: {how many bytes, +4 the letters}
    if (const uint32_t text = Load32(page + 11328); textState == kIsThere && text != 0)
    {
        const uint32_t letters = frame.Address(560), wideLetters = frame.Address(1072), count = std::min(Load32(text), kMostLetters);
        Call(ctx, base, memory_copy, letters, text + 4, count);
        Store8(letters + count, 0);
        Call(ctx, base, utf8_string_to_wide, letters, wideLetters, count + 1);
        Call(ctx, base, screen_set_text_of_part, page, menu::kMessage, wideLetters);
    }

    // The picture of the news. Until it is there, a sign says that it loads; if there is none, there is one that always works
    const uint32_t picture = FindPart(widgets::kPicture, menu::kFlavorImage);
    if (Load8(kHasStorage) != 0 && picture != 0)
    {
        const uint32_t pictureBytesAt = frame.Address(0), pictureAt = frame.Address(4);
        Store32(pictureBytesAt, 0);
        Store32(pictureAt, 0);
        if (IsNew(page + 74464))
            AskFor(page + 11336, frame.Address(288), kNewsPictureFile);
        const uint32_t state = Call(ctx, base, wanted_file_get_state, page + 11336, pictureAt, pictureBytesAt);
        if (state != kIsThere || Load32(pictureAt) == 0)
            Store8(page + 74456, 0);
        else if (Load8(page + 74456) == 0)
        {
            Call(ctx, base, picture_widget_load_from_memory, picture, 1u, Load32(pictureAt), Load32(pictureBytesAt), 0u);
            Call(ctx, base, widget_start_animation, picture, kAppear, kNone, 1u);
            Store8(page + 74456, 1);
        }
        // (+300 of the picture: the work that unpacks it)
        Show(widgets::kGroup, menu::kInProgress, state == kIsLoading || Load32(picture + 300) != kNone);
        Show(widgets::kPicture, menu::kFileShareBungie, state == kHasFailed || state == kIsMissing);
    }
    else
    {
        Store8(page + 74456, 0);
        Show(widgets::kGroup, menu::kInProgress, false);
        Show(widgets::kPicture, menu::kFileShareBungie, true);
    }

    // The lines at the side. Two of them go away: the one for subscribers, unless it is known that this player is one, and the marketplace
    // for somebody who isn't online
    if (const uint32_t list = FindList(page, menu::kSidebarItems); list != 0)
    {
        const uint32_t userOffset = Call(ctx, base, widget_get_first_controller, page) * kUserBytes, userAt = kConsoleUsers + userOffset;
        CallMethod(ctx, base, list, 92);
        const uint32_t user = uint32_t(int32_t(userOffset) / int32_t(kUserBytes)), record = user * kRecordBytes;
        Store32(kUserRecords + record, user);
        if (!True(Call(ctx, base, local_user_is_online, userAt)) || Load8(kUserRecordIsThere + record) == 0
            || Load8(kUserRecordLoads + record) != 0 || Load64(kUserRecordAccount + record) == 0)
            CallMethod(ctx, base, list, 96, names::kName, menu::kBnetPro);
        if (!True(Call(ctx, base, local_user_is_online, userAt)))
            CallMethod(ctx, base, list, 96, names::kName, menu::kMarketplace);
    }
    return ctx.r3.u32;
})

namespace
{
    // Gives one of the two texts of the record of the user to whom the page belongs. `copy` is room for 256 letters, `texts` where the text of user 0
    // is
    uint32_t GetRecordText(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t textAt, uint32_t capacity, uint32_t copy, uint32_t texts)
    {
        constexpr uint32_t kUsers = 4, kUserBytes = 2512, kRecordBytes = 4176, kMostLetters = 256;
        const uint32_t user = Call(ctx, base, widget_get_first_controller, page);
        if (user >= kUsers || !True(Call(ctx, base, user_is_present, kConsoleUsers + user * kUserBytes)))
            return 0;
        // The record comes from the internet: it must be there, not be loading anew, and belong to an account
        const uint32_t offset = user * kRecordBytes;
        Store32(kUserRecords + offset, user);
        if (Load8(kUserRecordIsThere + offset) == 0 || Load8(kUserRecordLoads + offset) != 0 || Load64(kUserRecordAccount + offset) == 0)
            return 0;
        Call(ctx, base, wide_string_copy_256, copy, texts + offset);
        Call(ctx, base, ustrncpy, textAt, copy, capacity > kMostLetters ? kMostLetters : capacity);
        return 1;
    }

}

// Gives the first text of a user's record.
//   In:  r3 screen: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824AE8C0, record_page_get_text1, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    return GetRecordText(ctx, base, screen, textAt, capacity, frame.Address(0), kRecordText1);
})

// Gives the second text of a user's record.
//   In:  r3 screen: the page
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824AE980, record_page_get_text2, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    return GetRecordText(ctx, base, screen, textAt, capacity, frame.Address(0), kRecordText2);
})

// Gives the account of the user of a page.
//   In:  r3 screen: the page
//   Out: r3 = a half of the account, or 0
// (name unconfirmed)
H3_REPLACE_INT64(824AEA40, screen_get_account, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t player = SignedShort(kUserPlayer + firstController * 2512);
    if (int32_t(player) < 0)
        return 0;
    if (int32_t(player) >= 4)
        return 0;
    return Load64(kOwnUserAccounts + player * 392);
})

// Shows a player's record: name, figure, rank, grade and how much is missing for the next one.
//   In:  r3 page: the page {.., +6816 the name, .., +6848 the looks {.., +4 (byte) 1 = an Elite, .., +22 the service tag}, .., +6880 the step
//        on the last bar, +6884 the skill, +6888 the experience, .., +6896 the rank, +6900 the grade}
//        r4 time
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AF090, record_page_update, {
    constexpr uint32_t kRanks = 14, kGrades = 4, kLists = 4, kSetText = 140;
    const uint32_t page = ctx.r3.u32, time = ctx.r4.u32, looks = page + 6848;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 8848);
    // Texts and pictures are written by other functions in between, so the page is read anew each time
    const auto Skill = [page] { return Load32(page + 6884); };
    const auto Experience = [page] { return Load32(page + 6888); };
    const auto Rank = [page] { return Load32(page + 6896); };
    const auto Grade = [page] { return Load32(page + 6900); };
    const auto FindPart = [&](uint32_t kind, uint32_t name) { return Call(ctx, base, widget_find_child, page, kind, name); };
    // Writes a text into its part of the page. Without a text the part can't be seen
    const auto ShowText = [&](uint32_t part, uint32_t text, bool hasText) {
        Call(ctx, base, widget_set_visible, part, hasText ? 1u : 0u);
        if (hasText)
            CallMethod(ctx, base, part, kSetText, text);
    };

    Call(ctx, base, main_page_update, page, time);
    if (const uint32_t part = FindPart(widgets::kText, names::kPlayerName); part != 0)
        CallMethod(ctx, base, part, kSetText, page + 6816);
    // The service tag, with one of two words in front of it, depending on what the player's figure is
    const uint32_t word = frame.Address(560), tag = frame.Address(48);
    const uint32_t wordName = Load8(looks + 4) == 1 ? names::kDervish : names::kMasterchief;
    Store16(word, 0);
    uint32_t hasWord = 0;
    if (const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get); globals != 0)
        if (const uint32_t texts = Load32(globals + 28); texts != kNone)
            hasWord = Call(ctx, base, text_list_read, texts, wordName, word);
    if (True(hasWord))
    {
        Store16(tag, 0);
        Call(ctx, base, wide_text_print_256, tag, kNameFormat, word, looks + 22);
        if (const uint32_t part = FindPart(widgets::kText, menu::kServiceTag); part != 0)
            CallMethod(ctx, base, part, kSetText, tag);
    }
    // The figure of the player with the player's colors
    if (const uint32_t figure = FindPart(widgets::kModel, menu::kPlayerModel); figure != 0)
        Call(ctx, base, player_figure_set_look, figure, looks, kNone);
    // The rank as a picture, the skill as a picture, and the rank as a text
    if (const uint32_t picture = FindPart(widgets::kPicture, menu::kExperience); picture != 0)
        Store32(picture + 204, Rank() < kRanks && Grade() < kGrades ? Load32(kRankTable + (Rank() * kGrades + Grade()) * 4) : kNone);
    // The pictures of the skills are in the order of the skills themselves
    if (const uint32_t picture = FindPart(widgets::kPicture, menu::kSkillLevel); picture != 0)
        Store32(picture + 204, Skill());
    if (const uint32_t part = FindPart(widgets::kText, menu::kPlayerRankAndGrade); part != 0)
    {
        const uint32_t text = frame.Address(4656);
        Store16(text, 0);
        ShowText(part, text, True(Call(ctx, base, rank_get_full_text, Rank(), Grade(), 0u, text)));
    }
    if (const uint32_t part = FindPart(widgets::kText, menu::kTotalXp); part != 0)
    {
        const uint32_t text = frame.Address(6704);
        Store16(text, 0);
        ShowText(part, text, True(Call(ctx, base, number_get_text_with_words, Experience(), text)));
    }
    // What is missing for the next grade: experience, more skill for the next rank, both, or nothing
    if (const uint32_t part = FindPart(widgets::kText, menu::kNextRating); part != 0)
    {
        const uint32_t text = frame.Address(2608);
        Store16(text, 0);
        const uint32_t experience = Experience(), skill = Skill();
        const bool needsExperience = Call(ctx, base, experience_get_next_grade, experience, 0u, skill) != kNone;
        const bool needsSkill = Call(ctx, base, experience_get_level_for_next_rank, experience, 0u, skill) != kNone;
        const uint32_t textName = needsExperience ? (needsSkill ? menu::kNextRatingBoth : menu::kNextRatingXp)
                                                  : (needsSkill ? menu::kNextRatingSkill : menu::kNextRatingNeither);
        CallMethod(ctx, base, page, 124, textName, text);
        ShowText(part, text, true);
    }

    // The bar that shows how far it is. It is put together from four lists, and in each one entry is chosen
    const uint32_t lists = FindList(page, menu::kInsigniaData), bar = FindPart(widgets::kList, menu::kInsigniaData);
    if (lists == 0 || bar == 0)
        return bar;
    const uint32_t record = frame.Address(16);
    Store32(record, Rank());
    Store32(record + 4, Grade());
    Store32(record + 8, Skill());
    Store32(record + 12, Load32(page + 6904));
    Store32(record + 16, Load32(page + 6892));
    // How far the player is, in steps: each of the first three lists has a second picture for "reached"
    const int32_t step = int32_t(Call(ctx, base, statistics_get_step, record));
    const uint32_t lastChoice = Load32(page + 6880);
    Call(ctx, base, joined_list_choose, lists, 0u, step >= 2 ? 1u : 0u);
    Call(ctx, base, joined_list_choose, lists, 1u, step >= 3 ? 1u : 0u);
    Call(ctx, base, joined_list_choose, lists, 2u, step >= 4 ? 1u : 0u);
    Call(ctx, base, joined_list_choose, lists, 3u, lastChoice);
    Call(ctx, base, widget_set_visible, bar, 1u);
    // Each line has a picture for each of the four lists; only that of its own list can be seen
    const auto NameOfList = [lists](uint32_t i) { return Load32(Load32(lists + 272 + i * 4) + 4); };
    const uint32_t imageAt = frame.Address(0), anyImageAt = frame.Address(36);
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, bar, widgets::kLine); line != 0;
         line = Call(ctx, base, widget_find_child_by_type_second_list, line, widgets::kLine))
    {
        for (uint32_t i = 0; i < kLists; ++i)
        {
            const uint32_t picture = Call(ctx, base, widget_find_child, line, widgets::kPicture, NameOfList(i));
            if (picture == 0)
                continue;
            const uint32_t name = Load32(picture + 64), number = CallMethod(ctx, base, line, 20);
            const bool isOwn = number < kLists && NameOfList(number) == name;
            Call(ctx, base, widget_set_visible, picture, isOwn ? 1u : 0u);
            if (!isOwn)
                continue;
            Store32(imageAt, kNone);
            if (True(CallMethod(ctx, base, lists, 44, CallMethod(ctx, base, line, 20), names::kImage, imageAt)))
                Store32(picture + 204, Load32(imageAt));
        }
        const uint32_t number = CallMethod(ctx, base, line, 20);
        const bool hasImage = number < kLists && True(CallMethod(ctx, base, lists, 44, number, names::kImage, anyImageAt));
        Call(ctx, base, widget_set_alternative_look, line, hasImage ? 0u : 1u);
    }
    return 0;
})

// Writes how much experience is needed for the next grade.
//   In:  r3 page: the page {.., +6884 the skill, +6888 the experience}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is a next one
// (name unconfirmed)
H3_REPLACE_INT(824AF7B0, record_page_get_next_grade_text, {
    const uint32_t page = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t needed = Call(ctx, base, experience_get_next_grade, Load32(page + 6888), 0u, Load32(page + 6884));
    // The highest grade has no next one
    if (needed == kNone)
        return 0;
    Call(ctx, base, wide_text_print, textAt, capacity, kNumberFormat, needed);
    return 1;
})

// Writes how much skill is needed for the next rank.
//   In:  r3 page: the page {.., +6884 the skill, +6888 the experience}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is a next one
// (name unconfirmed)
H3_REPLACE_INT(824AF810, record_page_get_next_rank_text, {
    const uint32_t page = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t needed = Call(ctx, base, experience_get_level_for_next_rank, Load32(page + 6888), 0u, Load32(page + 6884));
    // The highest rank has no next one
    if (needed == kNone)
        return 0;
    Call(ctx, base, wide_text_print, textAt, capacity, kNumberFormat, needed);
    return 1;
})
