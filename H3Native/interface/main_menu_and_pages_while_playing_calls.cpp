// Functions for the main menu and for the pages of the pause menu while the campaign or a multiplayer game is played.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_films.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(820909D8, test_version_lacks_matchmaking);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821D9B70, player_from_index);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E9D80, controller_get_storage);
H3_GAME_FUNCTION(822110C8, file_upload_end);
H3_GAME_FUNCTION(82278878, player_may_change_team);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(8239E078, user_show_friends_page);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A27C0, party_session_is_host);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823AF2C0, simulation_queue_add_game_event);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(823B2BA8, lobby_get_team_of_user);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246B8E8, lobby_count_players_here);
H3_GAME_FUNCTION(8246BC58, lobby_find_player_of_user);
H3_GAME_FUNCTION(8246C928, squad_player_get);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(8246F1F0, test_version_lacks_own_games);
H3_GAME_FUNCTION(8246F8F8, user_ask_for_team);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(82479300, lobby_set_network_kind);
H3_GAME_FUNCTION(824795F8, session_kind_get);
H3_GAME_FUNCTION(8247BD98, user_set_is_guest);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(824927D8, picture_widget_choose_file);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(82495888, objectives_write_list);
H3_GAME_FUNCTION(824959C8, objectives_write_second_list);
H3_GAME_FUNCTION(824A8AD0, main_menu_remember_users);
H3_GAME_FUNCTION(824A8B70, main_menu_count_users);
H3_GAME_FUNCTION(824A8C18, main_menu_update_list);
H3_GAME_FUNCTION(824AB0E0, user_change_team);
H3_GAME_FUNCTION(824AB1D8, screen_ask_before_leaving);
H3_GAME_FUNCTION(824AB428, screen_handle_leave_answer);
H3_GAME_FUNCTION(824AB5F8, user_may_change_team);
H3_GAME_FUNCTION(824E2DE8, list_widget_choose_by_number);
H3_GAME_FUNCTION(824E8828, main_page_update);
H3_GAME_FUNCTION(824E8A28, main_page_close_all);
H3_GAME_FUNCTION(824E8C08, main_page_press_line);
H3_GAME_FUNCTION(8257CF28, playlist_find_description);

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace game_events = h3::native::game_events;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNoText = 0x82000A74;  // an empty text
}

// Gives the number at +396 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824AB778, multiplayer_page_get_396, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 396);
})

// Opens the main menu and lights the line that was chosen last.
//   In:  r3 screen: the main menu {.., +404 its lists, .., +532 how many, .., +6792 what the version may do, +6797 (byte) a film runs, +6799 who
//        the users are}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A88A0, main_menu_open, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // A screen has up to 32 lists; +4 of each is its name. Look for the one of the main menu
    const uint32_t list = FindList(screen, menu::kMainMenu);
    uint32_t versionKind = 1;
    // Only in a test version of the game: there the server says what is allowed. The finished game always has 1
    if (Load8(kIsTestVersion) != 0)
    {
        const uint32_t noticeWasRead = Load8(kTestNoticeWasRead) != 0 ? 1u : 0u;
        versionKind = !True(noticeWasRead) ? 0 : Load32(kTestVersionAllows);
    }
    Store32(screen + 6792, versionKind);
    // Who is there now. The menu changes when somebody comes or goes
    Call(ctx, base, main_menu_remember_users, screen, screen + 6799);
    if (list != 0)
    {
        const uint32_t mustNotRead = Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == 3 ? 1u : 0u;
        uint32_t lastChoice = 0;
        if (!True(mustNotRead))
        {
            // What was chosen the last time is kept in the stored settings (+64). Not every thread may read them
            Call(ctx, base, shared_state_begin_reading, frame.Address(0));
            const uint32_t storedChoice = Load32(TlsSlot(ctx, tls::kPreferences) + 64);
            Call(ctx, base, stored_settings_release, frame.Address(0));
            lastChoice = storedChoice;
        }
        Call(ctx, base, main_menu_update_list, screen);
        // While a film plays the menu is dark
        const uint32_t filmRuns = Load8(kMoviesAreReady) == 0 || Load8(kMovieRuns) == 0 ? 0u : 1u;
        Store8(screen + 6797, filmRuns);
        if (True(filmRuns))
        {
            Store8(kMenuFadeIsOn, 1);
            StoreFloat(kMenuFade, Real(kOne));
        }
        if (lastChoice != kNone)
        {
            // Functions 6 and 7 of a list walk through its lines, 13 gives a column of a line as a number
            const uint32_t firstLine = CallMethod(ctx, base, list, 24);
            if (firstLine != kNone)
            {
                // Look for the line with that name, and note that it shall be lit
                for (uint32_t line = firstLine; line != kNone; line = CallMethod(ctx, base, list, 28, line))
                {
                    const uint32_t methods = Load32(list);
                    Store32(frame.Address(4), kNone);
                    const uint32_t hasName = CallIndirect(ctx, base, Load32(methods + 52), list, line, names::kName, frame.Address(4));
                    if (True(hasName) && Load32(frame.Address(4)) == lastChoice)
                    {
                        Store32(screen + 252, menu::kMainMenu);
                        Store32(screen + 256, line);
                        return Call(ctx, base, screen_open_with_script, screen);
                    }
                }
                return Call(ctx, base, screen_open_with_script, screen);
            }
        }
    }
    return Call(ctx, base, screen_open_with_script, screen);
})

// Remembers who the four users are, to see later if somebody comes or goes.
//   In:  r3 screen: not used
//        r4 accounts: gets the number of each user's account, 8 bytes each; 0 for nobody
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A8AD0, main_menu_remember_users, {
    const uint32_t accounts = ctx.r4.u32;
    constexpr uint32_t kUsers = 4, kUserSize = 2512, kIsGuest = 4;
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = 0;
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        const uint32_t entry = kConsoleUsers + user * kUserSize, account = accounts + user * 8;
        // Guests count, too, although they have no account of their own
        answer = Call(ctx, base, user_is_signed_in, entry);
        if (True(answer) || (Load16(entry) & kIsGuest) != 0)
            answer = Call(ctx, base, controller_get_account_number, entry, account);
        else
            SetToZero(account, 8);
    }
    return answer;
})

// Counts the users who are there: signed in, or a guest.
//   In:  r3 screen: not used
//        r4 firstAt: gets the first of them, or kNone; can be 0
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824A8B70, main_menu_count_users, {
    const uint32_t firstAt = ctx.r4.u32;
    constexpr uint32_t kUsers = 4, kUserSize = 2512, kIsGuest = 4;
    GuestFrame frame(ctx, base, 48);
    if (firstAt != 0)
        Store32(firstAt, kNone);
    uint32_t count = 0;
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        const uint32_t entry = kConsoleUsers + user * kUserSize;
        if (!True(Call(ctx, base, user_is_signed_in, entry)) && (Load16(entry) & kIsGuest) == 0)
            continue;
        // Only the first one is noted
        if (firstAt != 0 && Load32(firstAt) == kNone)
            Store32(firstAt, user);
        ++count;
    }
    return count;
})

// Chooses which lines the main menu has: some are only there if they make sense now.
//   In:  r3 screen: the main menu {.., +404 its lists, .., +532 how many}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A8C18, main_menu_update_list, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kLeaveGame = 262, kLocked = 506, kMultiplayer = 819;  // names of lines
    GuestFrame frame(ctx, base, 48);
    const uint32_t lines = FindList(screen, menu::kMainMenu);
    if (lines != 0)
    {
        // One user alone may go on with a stored game, if there is a place where it can be stored
        const uint32_t controllerAt = frame.Address(0);
        Store32(controllerAt, kNone);
        const bool canGoOn = Call(ctx, base, main_menu_count_users, screen, controllerAt) == 1
            && Call(ctx, base, controller_get_storage, Load32(controllerAt), 0u) != kNone;
        // Function 23 shows all lines again, function 24 takes out those with a certain name
        const auto Hide = [&](uint32_t line) { CallMethod(ctx, base, lines, 96, names::kName, line); };
        CallMethod(ctx, base, lines, 92);
        // "Start new" and "resume" are never there together
        Hide(canGoOn ? menu::kStartNewCampaign : menu::kResumeCampaign);
        // A test version has no campaign and no level editor. The finished game takes out "leave game" instead
        if (True(Call(ctx, base, test_version_lacks_campaign)))
        {
            Hide(menu::kCampaign);
            Hide(menu::kMapeditor);
        }
        else
            Hide(kLeaveGame);
        // "Multiplayer" are matches that one makes up oneself
        if (True(Call(ctx, base, test_version_lacks_own_games)))
            Hide(kMultiplayer);
        if (True(Call(ctx, base, test_version_lacks_matchmaking)))
        {
            Hide(menu::kMatchmaking);
            Hide(menu::kTheater);
        }
        else
            Hide(kLocked);
    }
    // The sign for more than one user: count them, as in main_menu_count_users
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kMainMenu);
    const uint32_t sign = list != 0 ? Call(ctx, base, widget_find_child_by_type, list, widgets::kLine) : 0;
    if (sign == 0)
        return 0;
    uint32_t usersThere = 0;
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t user = kConsoleUsers + i * 2512;
        if (True(Call(ctx, base, user_is_signed_in, user)) || (Load16(user) & 4) != 0)
            ++usersThere;
    }
    return Call(ctx, base, widget_set_alternative_look, sign, usersThere > 1 ? 1u : 0u);
})

// Closes the main menu.
//   In:  r3 screen: the main menu
// (name unconfirmed)
H3_REPLACE_INT(824A8E80, main_menu_close, {
    const uint32_t screen = ctx.r3.u32;
    return Call(ctx, base, screen_close_and_free, screen);
})

// The answer to a question that the main menu asked: sign a guest out, or leave the game.
//   In:  r3 screen: not used
//        r4 answer: the answer {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824A91A8, main_menu_handle_answer, {
    const uint32_t answer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(answer + 28) == questions::kBackOutMainMenuNoProfile)
    {
        // Yes: the user isn't a guest any more
        if (Load32(answer + 24) == 0)
            Call(ctx, base, user_set_is_guest, Load32(answer + 16) * 2512 + kConsoleUsers, 0u);
        return 1;
    }
    if (Load32(answer + 28) != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    // Yes: the user may choose now where to store the game
    if (Load32(answer + 24) == 0)
        Call(ctx, base, user_begin_sign_in_check, Load32(answer + 16));
    return 1;
})

// A button was pressed in the main menu: B asks a guest whether to sign out, Y opens the page with the friends.
//   In:  r3 screen: the main menu
//        r4 event: what happened {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824A9250, main_menu_handle_event, {
    constexpr uint32_t kNearlyClear = 0x8202490C;  // 0.0001
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t isFading = Load8(kMenuFadeIsOn);
    const uint32_t mustWait = isFading != 0 || Real(kMenuFade) > Real(kNearlyClear) ? 1u : 0u;
    // Not while the menu fades out
    if (!True(mustWait) && Load32(event + menu_events::kInput) == menu_events::kButtonPressed)
    {
        const uint32_t button = Load32(event + menu_events::kButton);
        if (button != menu_events::kB)
        {
            if (button != menu_events::kY)
                return Call(ctx, base, screen_press_button, screen, event);
            // Y: only with the internet
            const uint32_t isOnline = Call(ctx, base, console_is_online);
            if (!True(isOnline))
                return Call(ctx, base, screen_press_button, screen, event);
            Call(ctx, base, user_show_friends_page, Load32(event + menu_events::kController));
            return 1;
        }
        // B: a guest can sign out
        if (((uint32_t(Load16(kConsoleUsers + Load32(event + menu_events::kController) * 2512)) >> 2) & 1) != 0)
        {
            // Take memory for it; without memory it is left out
            AskQuestion(ctx, base, screen, Load32(event + menu_events::kController), questions::kBackOutMainMenuNoProfile, false);
            return 1;
        }
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// Makes the three pieces of text that the campaign's page fills in: both lists of objectives, and who can join.
//   In:  r3 screen: the page
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A9B18, campaign_page_make_fill_ins, {
    constexpr uint32_t kPrimaryObjectivesWord = 0x82050CC0, kSecondaryObjectivesWord = 0x82050CE8, kLobbyPrivacyWord = 0x82050D14,
        kLobbyGetPrivacyText = 0x82484A18, kCampaignPageFillObjectives = 0x824AA498, kCampaignPageFillSecondObjectives = 0x824AA500;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // A text of the page can have marks such as "<primary-objectives>". For each there is a helper of 20 bytes {functions, +4
    // the mark, .., +12 the page, +16 the function that writes the text}
    AddFillIn(ctx, base, screen, kPrimaryObjectivesWord, kCampaignPageFillObjectives);
    // The second list of objectives
    AddFillIn(ctx, base, screen, kSecondaryObjectivesWord, kCampaignPageFillSecondObjectives);
    // Who can join
    return AddFillIn(ctx, base, screen, kLobbyPrivacyWord, kLobbyGetPrivacyText);
})

// Opens a page that needs the internet. If the user isn't connected a window says so.
//   In:  r3 screen: the page
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A9C40, online_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t controller = Call(ctx, base, widget_get_controller, screen);
    if (controller <= 3)
    {
        const uint32_t userOffset = controller * 2512;
        const uint32_t userAt = userOffset + kConsoleUsers;
        const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, userAt);
        if (True(isSignedIn))
        {
            // Which user it is, from the place of the data
            const uint32_t userDistance = userAt - kConsoleUsers;
            const uint32_t isLive = Call(ctx, base, allocation_is_live, uint32_t(int32_t(userDistance) / 2512) * 672 + kStoredFiles);
            // While a sign-in still runs nothing is asked
            if (!True(isLive))
            {
                const uint32_t isOnlineGuest = Call(ctx, base, user_is_online_guest, userAt);
                // Guests can't connect on their own (bit 2 = a guest at this console)
                if (!True(isOnlineGuest) && ((uint32_t(Load16(kConsoleUsers + userOffset)) >> 2) & 1) == 0)
                    Call(ctx, base, online_ask_to_sign_in, controller, Load32(screen + 64), Load32(screen + 200));
            }
        }
    }
    return Call(ctx, base, screen_open_with_script, screen);
})

// Makes the list of the campaign's page: save, go back to the last stored place, end the game and so on. Lines that don't make sense now
// are taken out.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A9D08, campaign_page_make_list, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t wasMade = Call(ctx, base, screen_make_lists, screen);
    uint32_t leftover = wasMade;
    // A screen has up to 32 lists; +4 of each is its name
    const uint32_t lines = FindList(screen, menu::kSidebarItems);
    if (lines != 0)
    {
        // Function 23 shows all lines again, function 24 takes out those with a certain name
        CallMethod(ctx, base, lines, 92);
        // Only the leader may go back to the last stored place (287) or begin the level again (288)
        const uint32_t isPartyHost = Call(ctx, base, party_session_is_host);
        if (True(isPartyHost))
        {
            if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
            {
                const uint32_t hasSeveralCoopPlayers = Call(ctx, base, game_has_several_coop_players);
                if (!True(hasSeveralCoopPlayers))
                {
                    // Alone with the skull Iron (bit 0) there is no way back to the last stored place either
                    const uint32_t skulls = Load32(TlsSlot(ctx, kGame) + 16) == 1 ? Load32(TlsSlot(ctx, kGame) + 340) : 0;
                    if ((skulls & 1) != 0)
                        CallMethod(ctx, base, lines, 96, names::kName, 287u);
                }
            }
        }
        else
        {
            CallMethod(ctx, base, lines, 96, names::kName, 287u);
            CallMethod(ctx, base, lines, 96, names::kName, 288u);
        }
        // Either "leave game" (262) or "save and quit" (289): nobody loses anything if the user is alone
        const uint32_t isInSession = Call(ctx, base, session_is_active);
        uint32_t lineToHide = 0;
        if (True(isInSession))
        {
            const uint32_t playerCount = Call(ctx, base, session_get_player_count);
            lineToHide = playerCount == 1 ? 262 : 289;
        }
        else
            lineToHide = 262;
        CallMethod(ctx, base, lines, 96, names::kName, lineToHide);
        const uint32_t isHost = Call(ctx, base, network_session_is_host);
        // Only the host may say who can join
        if (!True(isHost))
            CallMethod(ctx, base, lines, 96, names::kName, questions::kInGameChangeNetworkPrivacy);
        // .., and only in a session of kind 2 with a single player so far
        const uint32_t sessionKind = Call(ctx, base, network_session_get_class);
        if (sessionKind == 2)
        {
            const uint32_t isTogether = Call(ctx, base, game_has_several_coop_players);
            if (!True(isTogether))
            {
                leftover = isTogether;
                return leftover;
            }
        }
        return CallMethod(ctx, base, lines, 96, names::kName, questions::kInGameChangeNetworkPrivacy);
    }
    return leftover;
})

// Keeps the campaign's page up to date: the sign that the game stands still, and the picture of the level.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A9EE8, campaign_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, main_page_update, screen, time);
    const uint32_t levelPicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kMapImage);
    // Bit 2 of the time's state: the game stands still
    const uint32_t isPaused = Load8(TlsSlot(ctx, kGameTime)) != 0 ? (uint32_t(Load16(TlsSlot(ctx, kGameTime) + 2)) >> 2) & 1 : 0;
    // The sign that the game stands still
    const uint32_t pausedPart = Call(ctx, base, widget_find_child, screen, widgets::kGroup, names::kPause);
    uint32_t leftover = pausedPart;
    if (pausedPart != 0)
        leftover = Call(ctx, base, widget_set_visible, pausedPart, isPaused);
    // The picture of the level (+48 of the game: its number), but only while a game runs
    if (levelPicture == 0)
        return leftover;
    uint32_t isPlaying = 0;
    if (TlsSlot(ctx, kGame) != 0 && (Load8(TlsSlot(ctx, kGame)) != 0 || Load8(TlsSlot(ctx, kGame) + 1) != 0))
        isPlaying = 1;
    if (True(isPlaying))
        return Call(ctx, base, picture_widget_choose_file, levelPicture, 0u, Load32(TlsSlot(ctx, kGame) + 48), 1u);
    return leftover;
})

// The answer to a question that the campaign's page asked: end the game, begin the level again and so on.
//   In:  r3 screen: the page
//        r4 the answer: {.., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824A9FC8, campaign_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The questions about leaving a game are the same on all pages
    const uint32_t wasAboutLeaving = Call(ctx, base, screen_handle_leave_answer, screen, answer);
    if (True(wasAboutLeaving))
        return wasAboutLeaving;
    // The answer is a number: 0 the first line, which is mostly "yes"
    const uint32_t choice = Load32(answer + 24);
    switch (Load32(answer + 28))
    {
    // Back to the main menu, through a dark picture
    case questions::kInCampaignSaveAndQuit:
    case questions::kInCoopEndGame:
        if (choice == 0)
        {
            Store8(kMenuFadeIsOn, 1);
            Store8(kMenuFadeEnds, 1);
            Call(ctx, base, main_page_close_all, screen);
        }
        return 1;
    // Go back to the last stored place
    case questions::kInCampaignRevertToLastSave:
        if (choice == 0)
        {
            Call(ctx, base, simulation_queue_add_game_event, game_events::kRevert);
            Call(ctx, base, main_page_close_all, screen);
        }
        return 1;
    case questions::kInCampaignRestartLevel:
        if (choice == 0)
        {
            Call(ctx, base, simulation_queue_add_game_event, game_events::kRestart);
            Call(ctx, base, main_page_close_all, screen);
        }
        return 1;
    // Who can join: 0 to 2; everything else leaves it as it is
    case questions::kInGameChangeNetworkPrivacy:
    {
        const uint32_t kindNow = Call(ctx, base, session_kind_get);
        Call(ctx, base, lobby_set_network_kind, choice < 3 ? choice : kindNow);
        return 1;
    }
    // The question where to store the game
    case questions::kNeedToSelectStorageDeviceToSave:
        if (choice == 0)
            Call(ctx, base, user_begin_sign_in_check, Load32(answer + 16));
        return 1;
    // Everything else belongs to other pages
    default:
        return 0;
    }
})

// A line of the campaign's page was pressed. Nearly all of them ask first whether one is certain.
//   In:  r3 screen: the page
//        r4 event: what happened {.., +16 which controller}
//        r5 listName: the list's name
//        r6 list: the list on the screen
//        r7 data: the list with the lines
//        r8 sixth: this and the rest are only handed on
//        r9 seventh
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824AA1A8, campaign_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 96);
    if (listName == menu::kSidebar)
    {
        const uint32_t listMethods = Load32(list);
        const uint32_t dataMethods = Load32(data);
        const uint32_t getLine = Load32(listMethods + 20);
        Store32(frame.Address(0), kNone);
        // Function 5 of the list on the screen says which line it is, function 13 of the data gives its name
        const uint32_t pressedLine = CallIndirect(ctx, base, getLine, list, event, listName, list, data, sixth, seventh, kNone);
        const uint32_t hasName = CallIndirect(ctx, base, Load32(dataMethods + 52), data, pressedLine, names::kName, frame.Address(0));
        if (True(hasName))
        {
            const uint32_t line = Load32(frame.Address(0));
            // The original looks for the line by halves
            if (int32_t(line) > 289)
            {
                if (line == menu::kResume)
                {
                    // "Resume": only close the pages
                    Call(ctx, base, main_page_close_all, screen);
                    return 1;
                }
                // Who can join. The window belongs to this page (+48), so that the answer comes back here
                if (line == questions::kInGameChangeNetworkPrivacy)
                {
                    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
                    if (memory == 0)
                        return 1;
                    const uint32_t menuKindA = Load32(screen + 64);
                    const uint32_t user = Load32(event + 16);
                    const uint32_t window = Call(ctx, base, screen_get_window, screen);
                    const uint32_t privacyQuestion = Call(ctx, base, question_request_construct, memory, user, window, menuKindA,
                        questions::kInGameChangeNetworkPrivacy, menuKindA);
                    if (privacyQuestion != 0)
                    {
                        Store32(privacyQuestion + 48, Load32(screen + 200));
                        Call(ctx, base, menu_message_post, privacyQuestion);
                    }
                    return 1;
                }
            }
            // "Save and quit"
            else
            {
                switch (line)
                {
                case 289:
                    // Each question is a request of 76 bytes; without memory it is left out
                    AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInCampaignSaveAndQuit, false);
                    return 1;
                case 262:
                    // "Leave game", when others are there
                    AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInCoopEndGame, false);
                    return 1;
                case 287:
                    // 287, "revert to last save"
                    AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInCampaignRevertToLastSave, false);
                    return 1;
                default:
                    // "Restart level"
                    if (line == 288)
                    {
                        AskQuestion(ctx, base, screen, Load32(event + 16), questions::kInCampaignRestartLevel, false);
                        return 1;
                    }
                    break;
                }
            }
        }
    }
    return Call(ctx, base, main_page_press_line, screen, event, listName, list, data);
})

// Writes the campaign's objectives.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there are some
// (name unconfirmed)
H3_REPLACE_INT(824AA498, campaign_page_fill_objectives, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    Store16(frame.Address(0), 0);
    Call(ctx, base, objectives_write_list, frame.Address(0));
    Call(ctx, base, ustrncpy, text, frame.Address(0), size);
    return (uint32_t(Load16(text)) != 0 ? 1u : 0u);
})

// Writes the campaign's objectives of the second kind.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there are some
// (name unconfirmed)
H3_REPLACE_INT(824AA500, campaign_page_fill_second_objectives, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    Store16(frame.Address(0), 0);
    Call(ctx, base, objectives_write_second_list, frame.Address(0));
    Call(ctx, base, ustrncpy, text, frame.Address(0), size);
    return (uint32_t(Load16(text)) != 0 ? 1u : 0u);
})

// Makes the pieces of text that the page of a multiplayer game fills in: the name and the description of the game, and who can join.
//   In:  r3 screen: the page {.., +6920 the name, 32 letters, .., +6984 the description, 256 letters}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AA568, multiplayer_page_make_fill_ins, {
    constexpr uint32_t kLobbyPrivacyWord = 0x82050D14, kGametypeWord = 0x82050E04, kGametypeDescriptionWord = 0x82050E18,
        kLobbyGetPrivacyText = 0x82484A18, kMultiplayerPageFillName = 0x824AB708, kMultiplayerPageFillDescription = 0x824AB740;
    constexpr uint32_t kNameLetters = 32, kDescriptionLetters = 256;
    const uint32_t screen = ctx.r3.u32, name = screen + 6920, description = screen + 6984;
    GuestFrame frame(ctx, base, 656);
    const uint32_t gameList = frame.Address(0), listDescription = frame.Address(96);
    const uint32_t gameListNumber = Call(ctx, base, session_get_game_list_number);
    Call(ctx, base, screen_open, screen);
    // A text of the page can have marks such as "<gametype>": the name of the game, its description, and who can join
    AddFillIn(ctx, base, screen, kGametypeWord, kMultiplayerPageFillName);
    AddFillIn(ctx, base, screen, kGametypeDescriptionWord, kMultiplayerPageFillDescription);
    AddFillIn(ctx, base, screen, kLobbyPrivacyWord, kLobbyGetPrivacyText);
    // At first there is no name and no description
    CopyText(name, kNoText, kNameLetters);
    CopyText(description, kNoText, kDescriptionLetters);

    // Only while searching for matches (1) there is a list of games. Its name and its description come from the network
    const uint32_t mode = Call(ctx, base, network_session_get_mode);
    if (mode != 1 || (gameListNumber & 0xFFFF) == 0xFFFF)
        return mode;
    if (!True(Call(ctx, base, session_find_game_list, gameListNumber, gameList)))
        return ctx.r3.u32;
    // (The original's limit is one letter too far for both texts. They end before that)
    const auto CopyWithEnd = [](uint32_t to, uint32_t from, uint32_t letters) {
        for (uint32_t i = 0; i <= letters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
    };
    CopyWithEnd(name, gameList, kNameLetters);
    const uint32_t found = Call(ctx, base, playlist_find_description, uint32_t(Load16(gameList + 64)));
    if (found != 0)
    {
        // The description comes with one byte for most letters: make letters of 2 bytes out of it
        Call(ctx, base, utf8_string_to_wide, found, listDescription, kDescriptionLetters);
        CopyWithEnd(description, listDescription, kDescriptionLetters);
    }
    return found;
})

// Makes the list of the page of a multiplayer game: change the team, end the game, leave and so on. Lines that don't make sense now are
// taken out.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AA840, multiplayer_page_make_list, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kChangeTeam = 263, kEndGame = 264, kLeaveGame = 262;
    GuestFrame frame(ctx, base, 32);
    const uint32_t wasMade = Call(ctx, base, screen_make_lists, screen);
    // A screen has up to 32 lists; +4 of each is its name
    const uint32_t lines = FindList(screen, menu::kSidebarItems);
    if (lines == 0)
        return wasMade;
    // Function 23 shows all lines again, function 24 takes out those with a certain name
    const auto Remove = [&](uint32_t line) { return CallMethod(ctx, base, lines, 96, names::kName, line); };
    CallMethod(ctx, base, lines, 92);
    // May the player change the team?
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
    if (!True(Call(ctx, base, user_may_change_team, controller)))
        Remove(kChangeTeam);
    // The host can end the game, but not in matchmaking. If all players are at this console, it can't also be left
    if (True(Call(ctx, base, network_session_is_host)) && !True(Call(ctx, base, life_cycle_is_matchmaking)))
    {
        const uint32_t playersHere = Call(ctx, base, lobby_count_players_here), playerCount = Call(ctx, base, session_get_player_count);
        if (int32_t(playerCount) <= int32_t(playersHere))
            Remove(kLeaveGame);
    }
    else
    {
        Remove(menu::kSelectNetworkMode);
        Remove(kEndGame);
    }
    // Nobody can change the kind of network while playing
    Remove(menu::kSelectNetworkMode);
    // Only the host may say who can join, only in a session of kind 2, and not in matchmaking (1)
    if (!True(Call(ctx, base, network_session_is_host)))
        Remove(questions::kInGameChangeNetworkPrivacy);
    if (Call(ctx, base, network_session_get_class) != 2 || Call(ctx, base, network_session_get_mode) == 1)
        Remove(questions::kInGameChangeNetworkPrivacy);
    // The level editor (kind 5) has two lines of its own, for storing the map
    const uint32_t engine = EngineOfMatch(ctx);
    if (CallMethod(ctx, base, engine, 0) == 5)
        return 5;
    Remove(menu::kSaveMap);
    return Remove(menu::kSaveMapAs);
})

// A line of the page of a multiplayer game was pressed: another team, or one of the things that are asked about first.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 list: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824AAE38, multiplayer_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, list = ctx.r6.u32, data = ctx.r7.u32;
    constexpr uint32_t kMostTeams = 16, kLeaveGame = 262, kEndGame = 264;  // the last two: names of lines
    GuestFrame frame(ctx, base, 96);
    const uint32_t valueAt = frame.Address(0);
    // Puts the player into the team of the pressed line, if it has one; -1 = no team is allowed, too. Function 5 of the list on the screen says which
    // line it is, function 11 of the data gives one of its numbers
    const auto ChangeTeam = [&] {
        Store32(valueAt, kNone);
        const uint32_t line = CallMethod(ctx, base, list, 20);
        if (!True(CallMethod(ctx, base, data, 44, line, names::kValue, valueAt)))
            return;
        const uint32_t team = Load32(valueAt);
        if (team >= kMostTeams && team != kNone)
            return;
        const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
        Call(ctx, base, user_change_team, controller, Load32(valueAt));
        Call(ctx, base, main_page_close_all, screen);
    };
    if (listName == names::kChangeTeams)
        ChangeTeam();
    else if (listName == menu::kSidebar)
    {
        // The other lines: function 13 of the data gives the name
        Store32(valueAt, kNone);
        const uint32_t line = CallMethod(ctx, base, list, 20);
        const bool hasName = True(CallMethod(ctx, base, data, 52, line, names::kName, valueAt));
        const uint32_t name = hasName ? Load32(valueAt) : kNone, controller = Load32(event + 16);
        bool isUsed = true;
        switch (name)
        {
        // What is asked depends on what is played
        case kLeaveGame:
            Call(ctx, base, screen_ask_before_leaving, screen, controller);
            break;
        case kEndGame:
            AskQuestion(ctx, base, screen, controller, questions::kInGameEndGame, false);
            break;
        // Storing the map of the level editor, two lines
        case menu::kSaveMap:
        case menu::kSaveMapAs:
            AskQuestion(ctx, base, screen, controller, questions::kInGameSaveMap, false);
            break;
        // Who can join. The window belongs to this page (+48), so that the answer comes back here
        case questions::kInGameChangeNetworkPrivacy:
            AskQuestion(ctx, base, screen, controller, questions::kInGameChangeNetworkPrivacy, true);
            break;
        default:
            isUsed = false;
            break;
        }
        // A line of this list can have a team, too
        ChangeTeam();
        if (isUsed)
            return 1;
    }
    // Everything else is the same on all pages
    return Call(ctx, base, main_page_press_line, screen, event, listName, list, data);
})

// A user wants to change to another team; the others are told.
//   In:  r3 controller: which user
//        r4 the team, 0 to 7, or kNone
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AB0E0, user_change_team, {
    const uint32_t controller = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if ((int32_t(team) < 0 || int32_t(team) >= 8) && team != kNone)
        return controller;
    // The user must be in the lobby
    const uint32_t member = Call(ctx, base, lobby_find_player_of_user, controller);
    if (member == kNone)
        return member;
    const uint32_t memberData = Call(ctx, base, squad_player_get, member);
    // +232 is the team that was chosen last: nothing to do if it is the same
    if (Load32(memberData + 232) == team)
        return memberData;
    Call(ctx, base, user_ask_for_team, controller, team);
    return Call(ctx, base, user_send_looks, controller);
})

// Lights the team of the player in the list of teams.
//   In:  r3 screen: the page
//        r4 list: the list on the screen {.., +64 its name}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AB160, multiplayer_page_light_team, {
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // 263 is "change_teams"
    if (Load32(list + 64) != 263)
        return screen;
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // Which player the first user of the page controls, and in which team that one is
    const uint32_t player = SignedShort(kUserPlayer + firstController * 2512);
    if (player == kNone)
        return player;
    const uint32_t team = Call(ctx, base, lobby_get_team_of_user, player);
    if (team == kNone)
        return team;
    return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, team, 0u);
})

// Asks whether the user really wants to leave the game. The question depends on what is played and who would leave with them.
//   In:  r3 the screen
//        r4 controller: the user
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AB1D8, screen_ask_before_leaving, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    // Does only one user of this console play (or none)? Then nobody else has to leave with them
    const bool isAlone = Call(ctx, base, lobby_count_players_here) == 1 || Call(ctx, base, lobby_count_players_here) == 0;
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, controller * 2512 + kConsoleUsers),
                   mode = Call(ctx, base, network_session_get_mode);
    // A question is a request of 76 bytes; without memory it is left out
    const auto Ask = [&](uint32_t question) {
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
        if (memory == 0)
            return;
        const uint32_t menuKind = Load32(screen + 64), window = Call(ctx, base, screen_get_window, screen);
        const uint32_t request = Call(ctx, base, question_request_construct, memory, controller, window, menuKind, question, menuKind);
        if (request != 0)
            Call(ctx, base, menu_message_post, request);
    };
    // Three questions for each kind of game: for the only user, for a guest (who could also just sign out), for a user with others at this console
    const auto AskOneOf = [&](uint32_t alone, uint32_t guest, uint32_t others) { Ask(isAlone ? alone : !True(isSignedIn) ? guest : others); };
    switch (mode)
    {
    case 1:
    {
        // Matchmaking: leaving can cost skill (+82 of the list of games) and points (+83). Without the list nothing is asked
        const uint32_t gameList = frame.Address(0);
        if (!True(Call(ctx, base, session_find_game_list, Call(ctx, base, session_get_game_list_number), gameList)))
            break;
        const bool costsSkill = Load8(gameList + 82) != 0, costsPoints = Load8(gameList + 83) != 0;
        if (costsSkill && costsPoints)
            Ask(isAlone ? questions::kInMatchLeaveGameOneProfileLoseSkillAndXp : questions::kInMatchLeaveGameMultiProfileLoseSkillAndXp);
        else if (costsSkill)
            Ask(isAlone ? questions::kInMatchLeaveGameOneProfileLoseSkill : questions::kInMatchLeaveGameMultiProfileLoseSkill);
        else if (costsPoints)
            Ask(isAlone ? questions::kInMatchLeaveGameOneProfileLoseXp : questions::kInMatchLeaveGameMultiProfileLoseXp);
        else
            Ask(isAlone ? questions::kInMatchLeaveGameOneProfile : questions::kInMatchLeaveGameMultiProfile);
        break;
    }
    case 3:
        // The level editor
        AskOneOf(questions::kInForgeLeaveGameOneProfile, questions::kInForgeLeaveGameTempProfile, questions::kInForgeLeaveGameMultiProfile);
        break;
    case 4:
    {
        // A stored film, of which a picture may still be on its way
        const uint32_t helper = Load32(kNetworkHelper);
        if (helper != 0 && Load32(helper + 3020) != 0)
            Ask(questions::kScreenshotUploadingLeaveSession);
        else
            AskOneOf(questions::kInTheaterLeaveGameOneProfile, questions::kInTheaterLeaveGameTempProfile, questions::kInTheaterLeaveGameMultiProfile);
        break;
    }
    default:
        // One's own games
        AskOneOf(questions::kInGameLeaveGameLastPlayer, questions::kInGameLeaveGameMorePlayersNoProfile,
            questions::kInGameLeaveGameMorePlayersWithProfile);
        break;
    }
    return ctx.r3.u32;
})

// The answer to the question whether to leave the game.
//   In:  r3 the screen
//        r4 the answer: {.., +16 controller, .., +24 0 = yes, 1 = another choice, +28 which question}
//   Out: r3 = 1 if it was one of these questions
// (name unconfirmed)
H3_REPLACE_INT(824AB428, screen_handle_leave_answer, {
    const uint32_t screen = ctx.r3.u32, answer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t choice = Load32(answer + 24);
    bool mustLeave = false;
    switch (Load32(answer + 28))
    {
    // The only user leaves. If nobody of this console is in the lobby any more, go to the main menu at once
    case questions::kInGameLeaveGameLastPlayer:
    case questions::kInMatchLeaveGameOneProfile:
    case questions::kInMatchLeaveGameOneProfileLoseSkill:
    case questions::kInMatchLeaveGameOneProfileLoseSkillAndXp:
    case questions::kInMatchLeaveGameOneProfileLoseXp:
    case questions::kInForgeLeaveGameOneProfile:
    case questions::kInTheaterLeaveGameOneProfile:
        if (choice == 0)
        {
            mustLeave = Call(ctx, base, lobby_count_players_here) != 0;
            if (!mustLeave)
                Call(ctx, base, main_request_menu);
        }
        break;
    // Several users leave
    case questions::kInGameLeaveGameMorePlayersWithProfile:
    case questions::kInMatchLeaveGameMultiProfile:
    case questions::kInMatchLeaveGameMultiProfileLoseSkill:
    case questions::kInMatchLeaveGameMultiProfileLoseSkillAndXp:
    case questions::kInMatchLeaveGameMultiProfileLoseXp:
    case questions::kInForgeLeaveGameMultiProfile:
    case questions::kInTheaterLeaveGameMultiProfile:
        mustLeave = choice == 0;
        break;
    // A guest: 0 = all leave, 1 = only this guest signs out
    case questions::kInGameLeaveGameMorePlayersNoProfile:
    case questions::kInForgeLeaveGameTempProfile:
    case questions::kInTheaterLeaveGameTempProfile:
        mustLeave = choice == 0;
        if (choice == 1)
            Call(ctx, base, user_set_is_guest, Load32(answer + 16) * 2512 + kConsoleUsers, 0u);
        break;
    // A picture is still being sent: stop that, and then ask whether to leave
    case questions::kScreenshotUploadingLeaveSession:
        if (choice == 0)
        {
            Call(ctx, base, file_upload_end, Load32(kNetworkHelper));
            Call(ctx, base, screen_ask_before_leaving, screen, Load32(answer + 16));
        }
        break;
    // Everything else belongs to other pages
    default:
        return 0;
    }
    if (mustLeave)
    {
        Call(ctx, base, network_request_leaving, 0u);
        Call(ctx, base, main_page_close_all, screen);
    }
    return 1;
})

// May a user change their team now? Not in matchmaking, and only if the game's rules allow it.
//   In:  r3 controller: which user
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824AB5F8, user_may_change_team, {
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isPlaying = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (!True(isPlaying) || Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return 0;
    const uint32_t isMatchmaking = Call(ctx, base, life_cycle_is_matchmaking);
    if (True(isMatchmaking) || controller > 3)
        return 0;
    const uint32_t userOffset = controller * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return 0;
    // The user must be there, control a player, and be one of the 16 of the lobby
    const uint32_t player = SignedShort(kUserPlayer + userOffset);
    if (int32_t(player) < 0 || int32_t(player) >= 4)
        return 0;
    const uint32_t member = Call(ctx, base, lobby_find_player_of_user, controller);
    if (member > 15 || member == kNone)
        return 0;
    const uint32_t otherIndex = Call(ctx, base, player_from_index, member);
    // The rules of the match, and whether the player still can
    if (otherIndex != kNone)
        return Call(ctx, base, player_may_change_team, otherIndex);
    return 0;
})

// Writes the name of the game.
//   In:  r3 screen: the page {.., +6920 the name, 32 letters}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824AB708, multiplayer_page_fill_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t name = screen + 6920;
    // (Always true: a place in the page is never 0)
    if (name != 0)
        Call(ctx, base, ustrncpy, text, name, size);
    return 1;
})

// Writes the description of the game.
//   In:  r3 screen: the page {.., +6984 the description, 256 letters}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824AB740, multiplayer_page_fill_description, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t description = screen + 6984;
    // (Always true: a place in the page is never 0)
    if (description != 0)
        Call(ctx, base, ustrncpy, text, description, size);
    return 1;
})

// Makes the piece of text that the page of the level editor fills in: who can join.
//   In:  r3 screen: the page
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824AB8A0, forge_page_make_fill_ins, {
    constexpr uint32_t kLobbyPrivacyWord = 0x82050D14, kLobbyGetPrivacyText = 0x82484A18;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    // The text has the mark "<lobby-privacy>". The helper for it has 20 bytes; without memory it is left out
    return AddFillIn(ctx, base, screen, kLobbyPrivacyWord, kLobbyGetPrivacyText);
})
