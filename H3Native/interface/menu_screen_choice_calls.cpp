// Which screen of the menus belongs to what the player does now (main menu, lobby, looking for a match, game), and opening it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(820844F0, active_session_find);
H3_GAME_FUNCTION(82089778, menu_messages_find);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208B4F8, game_end_should_start);
H3_GAME_FUNCTION(8208C3D0, menu_screen_get_wanted);
H3_GAME_FUNCTION(8208C650, menu_screen_get_current);
H3_GAME_FUNCTION(8208C728, menu_screen_find_front);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208CC70, game_may_pause);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A2890, network_leave_all_sessions);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);  // network_session_is_in_squad
H3_GAME_FUNCTION(823B70E8, transfers_dispose);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246DDD8, session_get_active);
H3_GAME_FUNCTION(8247F008, menu_play_sound_for_event);
H3_GAME_FUNCTION(8247F6D8, menus_open_screen);
H3_GAME_FUNCTION(824825A8, menu_screen_get_behind);
H3_GAME_FUNCTION(82482698, menu_handle_answer);
H3_GAME_FUNCTION(82482C40, menu_messages_move_to_end);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82498C20, pause_menu_open_with_start);
H3_GAME_FUNCTION(824A6728, lobby_get_screen_of_kind);
H3_GAME_FUNCTION(824A67B0, lobby_switch_screen);
H3_GAME_FUNCTION(824A6E80, forge_open_menu_for_button);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    // What the menus should show
    enum : uint32_t { kMainMenu = 0, kLobby = 1, kSearching = 2, kMatchFound = 3, kInGame = 4, kAfterGame = 5 };

    // Numbers of the names main_menu, matchmaking_searching, matchmaking_match_found and postgame_lobby
    constexpr uint32_t kScreenMainMenu = menu::kMainMenu, kScreenSearching = menu::kMatchmakingSearching,
        kScreenMatchFound = menu::kMatchmakingMatchFound, kScreenAfterGame = menu::kPostgameLobby;

    constexpr uint32_t kScreens = 4;           // the group with the screens, such as main menu and lobby
    enum : uint32_t { kDelete = 0, kGetPurpose = 132, kIsClosed = 188, kClose = 192, kGetMode = 224 };  // functions of a window

    constexpr uint32_t kDescriptionSize = 248;
    constexpr uint32_t kIsMenuMap = 3;                                     // the game's kind of map

    uint32_t MapKind(PPCContext& ctx) { return Load32(TlsSlot(ctx, kGame) + 16); }
}

// Opens the right screen of the menus when the player's situation has changed, for example the lobby when somebody joined a group. If a map runs that
// doesn't fit any more, it is left first.
//   In:  r3 {(bool) in use, +4 the session: 1 it doesn't run, 2 other, +8 (bool) the main menu was asked for, +12 the number that is counted in each
//        step, +16 how often it was different}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208C028, menu_screen_choose, {
    constexpr uint32_t kMostDifferent = 30;
    constexpr uint32_t kPlays = 3, kPlaysToo = 15;
    const uint32_t choice = ctx.r3.u32;
    if (Load8(choice) == 0)
        return choice;
    GuestFrame frame(ctx, base, 320);
    const uint32_t wanted = Call(ctx, base, menu_screen_get_wanted);
    const uint32_t step = Load32(kMenuTime), different = Load32(choice + 16);
    atomics::Barrier();
    // Counts how many steps the right screen isn't there
    if (Load32(choice + 12) != step && int32_t(different) < int32_t(kMostDifferent))
        Store32(choice + 16, different + 1);
    Store32(choice + 12, step);
    // Not known, or somebody is about to join: change nothing
    if (wanted == kNone || Load8(kPendingJoinIsOn) != 0)
        return ctx.r3.u32;

    const uint32_t now = Call(ctx, base, menu_screen_get_current);
    const uint32_t window = Call(ctx, base, menu_screen_find_front);
    // Remember whether a session was there, for the time after it
    if (Load32(choice + 4) == 0 || wanted != kMainMenu)
        Store32(choice + 4, True(Call(ctx, base, session_is_active)) ? 1 : 2);
    const uint32_t session = frame.Address(0);
    const bool hasSession = True(Call(ctx, base, active_session_find, session));

    // The main menu's map runs, but the session says that a game is on: that can only be an old session, so it is left
    const auto IsOldSession = [&] {
        if (!True(Call(ctx, base, game_in_progress)) || MapKind(ctx) != kIsMenuMap || wanted != kInGame)
            return false;
        if (Load8(kLifeCycle) != 0)
            if (const uint32_t state = Load32(kLifeCycleState); state == kPlays || state == kPlaysToo)
                if ((Load8(Load32(kLifeCycleStates + state * 4) + 40) & 1) != 0)
                    return false;
        return !hasSession || True(Call(ctx, base, session_is_host, Load32(session)));
    };
    // There is a moment in which nothing should change: right after a game, or while the search for a match has nothing to tell yet
    const auto MustWait = [&] {
        if (wanted == kMainMenu && now == kInGame && Load32(choice + 4) == 2)
            return true;
        if (!True(Call(ctx, base, life_cycle_is_matchmaking)))
            return false;
        const uint32_t description = frame.Address(16);
        Call(ctx, base, session_describe_state, description);
        Call(ctx, base, memory_copy, kSearchDescription, description, kDescriptionSize);
        return Load32(description) == 0;
    };
    const auto Open = [&](uint32_t screen) { Call(ctx, base, lobby_switch_screen, choice, screen); };
    const auto OpenLobby = [&](uint32_t mode) { Open(Call(ctx, base, lobby_get_screen_of_kind, mode)); };

    if (IsOldSession())
        Call(ctx, base, network_leave_all_sessions);
    else if (now == wanted)
    {
        // The lobby has a screen for each mode
        if (now == kLobby)
            if (const uint32_t mode = Call(ctx, base, network_session_get_mode); mode != kNone)
                if (CallMethod(ctx, base, window, kGetMode) != mode)
                    OpenLobby(mode);
    }
    else if (!MustWait())
    {
        // A map still runs: go back to the menus first
        if (MapKind(ctx) != kIsMenuMap && (now == kInGame || wanted == kLobby))
        {
            Call(ctx, base, main_request_menu);
            Store8(choice + 8, 1);
        }
        else
        {
            // Files from the internet are only loaded in the main menu and in the lobby
            if (wanted >= kSearching)
                Call(ctx, base, transfers_dispose, kFileTransfers);
            else if (Load32(kFileTransfers + 24) != 0 && Load8(kFileTransfers) == 0)
            {
                Store8(kFileTransfers, 1);
                Store8(kFileTransfers + 8, 1);
                Store8(kFileTransfers + 21144, 1);
                Store32(kFileTransfers + 21140, Load32(kFileTransfers + 21140) + 1);
            }
            switch (wanted)
            {
            case kMainMenu:
                Open(kScreenMainMenu);
                break;
            case kLobby:
                OpenLobby(Call(ctx, base, network_session_get_mode));
                break;
            case kSearching:
                Open(kScreenSearching);
                break;
            case kMatchFound:
                Open(kScreenMatchFound);
                break;
            case kAfterGame:
                Open(kScreenAfterGame);
                break;
            default:
                Open(kNone);
                break;
            }
        }
    }

    // Screens behind this one aren't needed any more
    if (window != 0)
    {
        const auto Behind = [&](uint32_t screen) { return Call(ctx, base, menu_screen_get_behind, kMenus, kScreens, screen); };
        for (uint32_t screen = Behind(window); screen != 0; screen = Behind(screen))
        {
            if (True(CallMethod(ctx, base, screen, kIsClosed)))
                break;
            CallMethod(ctx, base, screen, kClose, 0u, 1u);
        }
    }
    return ctx.r3.u32;
})

// Which screen should the menus show now? It depends on the network session and on the search for a match.
//   In:  nothing
//   Out: r3 = 0 main menu, 1 lobby, 2 searching for a match, 3 a match was found, 4 in a game, 5 after a game, -1 not known
// (name unconfirmed)
H3_REPLACE_INT(8208C3D0, menu_screen_get_wanted, {
    constexpr uint32_t kIsLeaving = 2;
    constexpr uint32_t kSessionState = 0x679F8;
    enum : uint32_t { kNothing = 0, kMatchmaking = 1, kInLobby = 2, kPlaying = 3, kFinished = 4 };  // what the session does
    GuestFrame frame(ctx, base, 288);
    const uint32_t session = frame.Address(0);
    Store32(session, 0);
    // Is there a session that can be used? Then it tells
    if (True(Call(ctx, base, session_get_active, session)))
    {
        switch (Call(ctx, base, session_get_menu_state))
        {
        case kInLobby:
            return Load8(kPendingJoinIsOn) == 0 && Load32(kPendingJoinReason) != kIsLeaving ? kLobby : kNone;
        case kMatchmaking:
        {
            const uint32_t description = frame.Address(16);
            Call(ctx, base, session_describe_state, description);
            Call(ctx, base, memory_copy, kSearchDescription, description, kDescriptionSize);
            // How far is the search?
            switch (Load32(description))
            {
            case 1:
            case 2:
            case 3:
                return kSearching;
            case 4:
                return kMatchFound;
            case 5:
                return kAfterGame;
            default:
                return kNone;
            }
        }
        case kPlaying:
            return kInGame;
        case kFinished:
            return kAfterGame;
        case kNothing:
        default:
            return kNone;
        }
    }

    // No session that can be used. If this console is only joining the group of somebody else, wait for that
    if (Load8(kLifeCycle) != 0)
        if (const uint32_t group = Load32(kMatchSessionNext); Load32(group + kSessionState) != 0 && group != 0)
            if (!True(Call(ctx, base, session_is_leaving, group)) && Load32(group + 20) == 1)
                return kNone;
    return kMainMenu;
})

// Counts the players at this console: those who are signed in, and their guests.
//   In:  nothing
//   Out: r3 = how many, 0 to 4
// (name unconfirmed)
H3_REPLACE_INT(8208C580, users_count, {
    constexpr uint32_t kUserSize = 2512, kMostUsers = 4, kIsGuest = 4;
    GuestFrame frame(ctx, base, 48);
    uint32_t count = 0;
    for (uint32_t i = 0; i < kMostUsers; ++i)
    {
        const uint32_t user = kConsoleUsers + i * kUserSize;
        // A guest plays along without a profile
        if (True(Call(ctx, base, user_is_signed_in, user)) || (Load16(user) & kIsGuest) != 0)
            ++count;
    }
    return count;
})

// Which screen do the menus show now?
//   In:  nothing
//   Out: r3 = 0 main menu, 1 lobby, 2 searching for a match, 3 a match was found, 4 in a game, 5 after a game, -1 none
// (name unconfirmed)
H3_REPLACE_INT(8208C650, menu_screen_get_current, {
    constexpr uint32_t kIsRunning = 0xF820;
    GuestFrame frame(ctx, base, 16);
    const uint32_t game = TlsSlot(ctx, kGame);
    // Does a map run? The menus have a map of their own, which does not count
    const bool isRunning = game != 0 && Load8(game + kIsRunning) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    if (isRunning && Load32(game + 16) != kIsMenuMap)
        return kInGame;
    const uint32_t window = Call(ctx, base, menu_screen_find_front);
    return window != 0 ? CallMethod(ctx, base, window, kGetPurpose) : kNone;
})

// Finds the screen of the menus that is in front: one that isn't closed, and that stands for something the player does.
//   In:  nothing
//   Out: r3 = the window, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208C728, menu_screen_find_front, {
    constexpr uint32_t kCount = kMenus + 208 + kScreens * 4, kGroup = kMenus + 8 + kScreens * 40;
    GuestFrame frame(ctx, base, 32);
    uint32_t window = 0;
    atomics::Barrier();
    // From the last one, which is on top, down to the first one
    if (int32_t(Load32(kCount)) > 0)
        window = Load32(kGroup + (Load32(kCount) - 1) * 4);
    for (; window != 0; window = Call(ctx, base, menu_screen_get_behind, kMenus, kScreens, window))
    {
        if (True(CallMethod(ctx, base, window, kIsClosed)))
            continue;
        // It says what it is for: that is the one
        if (CallMethod(ctx, base, window, kGetPurpose) != kNone)
            break;
    }
    return window;
})

// Works through the messages of the menus that are for no window in particular, such as "leave the game". Those that are too old are removed.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208CA78, menu_messages_handle, {
    enum : uint32_t { kButton = 1, kOpenScreen = 3, kAnswer = 6 };  // kinds of messages
    constexpr uint32_t kAny = 255;
    if (True(Call(ctx, base, game_may_pause)))
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // The time in the game, or 0 if none runs
    const uint32_t time = TlsSlot(ctx, kGameTime), next = frame.Address(0);
    const uint32_t tick = time != 0 && Load8(time) != 0 ? Load32(time + 12) : 0;
    const auto Find = [&] { return True(Call(ctx, base, menu_messages_find, kNone, kAny, kAny, next)); };
    Store32(next, 0);
    for (bool isMore = Find(); isMore;)
    {
        // {functions, when, what kind, .., +16 for which player, +20, +24 and +28 what depends on the kind}
        const uint32_t message = Load32(next), kind = Load32(message + 8), player = Load32(message + 16);
        bool isDone = int32_t(tick - Load32(message + 4)) > 1;
        Store32(next, message);
        isMore = Find();
        if (kind == kButton)
        {
            // Presses of buttons. While a game is about to go to its next step they only count in a film
            const auto MayBeUsed = [&] {
                if (!True(Call(ctx, base, game_end_should_start, 0u)))
                    return true;
                return True(Call(ctx, base, game_in_progress)) && True(Call(ctx, base, game_is_playback));
            };
            if (MayBeUsed())
            {
                const bool wasUsed = True(Call(ctx, base, pause_menu_open_with_start, message)),
                    wasUsedToo = True(Call(ctx, base, forge_open_menu_for_button, message));
                if (wasUsed || wasUsedToo)
                    Call(ctx, base, menu_play_sound_for_event, kNone, Load32(message + 24), Load32(message + 28));
            }
            isDone = true;
        }
        else if (kind == kOpenScreen)
        {
            Call(ctx, base, menus_open_screen, kMenus, player, 0u, message, Load32(message + 20));
            isDone = true;
        }
        else if (kind == kAnswer)
            isDone = True(Call(ctx, base, menu_handle_answer, message));
        if (!isDone)
            continue;
        Call(ctx, base, menu_messages_move_to_end, message);
        CallMethod(ctx, base, message, kDelete, 0u);
        Call(ctx, base, menu_memory_free, message);
    }
    return ctx.r3.u32;
})
