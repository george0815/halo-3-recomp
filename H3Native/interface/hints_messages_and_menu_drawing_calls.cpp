// Functions for the menus and what lies over the game: messages about signing in and joining, hints on the screen, the lines between the
// parts of a split screen, drawing the menus' parts, and what the console tells the game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/menu_names.h"
#include "types/network_names.h"

#include <cstdint>

namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(82089778, menu_messages_find);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208B418, output_user_count_clamped);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208D9C8, network_get_game_mode);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(820909D8, test_version_lacks_matchmaking);
H3_GAME_FUNCTION(820929E8, notifications_may_show);
H3_GAME_FUNCTION(82095E28, player_message_find);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8212FD70, weapon_get_display_values);
H3_GAME_FUNCTION(82130438, unit_get_weapon_to_switch_to);
H3_GAME_FUNCTION(82134408, output_user_get_prompt);
H3_GAME_FUNCTION(82134490, list_line_set_text);
H3_GAME_FUNCTION(82134638, player_get_screen_message);
H3_GAME_FUNCTION(8218E8C0, lock_37_take);
H3_GAME_FUNCTION(8218E918, loaded_entries_remove);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8218FF60, screen_area_draw_color);
H3_GAME_FUNCTION(821913A0, view_draw_fade);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821DDD78, reference_object_is_type);
H3_GAME_FUNCTION(82282C80, users_storage_has_changed);
H3_GAME_FUNCTION(8239E2A8, console_gamercard_changed);
H3_GAME_FUNCTION(8239E3D8, console_action_handle);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823A2890, network_leave_all_sessions);
H3_GAME_FUNCTION(823B0B28, session_get_player_limit);
H3_GAME_FUNCTION(823B2110, session_is_closed);
H3_GAME_FUNCTION(823B2788, network_connection_changed);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(82406D00, remote_join_cancel);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8246B750, lobby_get_privacy);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246F0B0, user_interface_get_shared_reals);
H3_GAME_FUNCTION(82478FD0, saving_indicator_is_shown);
H3_GAME_FUNCTION(824797F8, lobby_join_game);
H3_GAME_FUNCTION(8247AF80, chud_set_hint);
H3_GAME_FUNCTION(8247B7D8, hud_meter_is_empty);
H3_GAME_FUNCTION(824827B8, widget_add_to_drawing_list);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(824831C0, menu_event_construct_notice);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485640, screen_make_part);
H3_GAME_FUNCTION(824858D8, menu_screen_remove_part);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248A510, widget_update_inside);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B540, menu_thing_draw);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82494920, player_message_remove);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(826BC890, XInviteGetAcceptedInfo);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace names = h3::native::names;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kAllUsers = 255;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Shows and takes away the messages about players who sign in: "sign in first", or why somebody can't join in now.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82478648, sign_in_messages_update, {
    constexpr uint32_t kUserSize = 392, kLeaving = 0x679F8, kPartSize = 76;
    constexpr int32_t kClosingTicks = 500;  // milliseconds after the console's own menu has closed
    // What a user (or all) needs. The larger ones are more important
    enum State : int32_t { kNothing = 0, kDone = 2, kNeedsPermission = 3, kContentForbidden = 4, kFailed = 5, kInMatchmaking = 6, kInTheater = 7,
                           kInCampaign = 8, kGameFull = 9, kNoSplitScreen = 10, kNoProfile = 11, kNotSignedIn = 12, kTemporaryAccount = 13 };
    // The messages' names. Those of the second kind are questions with an answer
    enum Message : uint32_t { kNoSplitScreenText = alerts::kAlphaSignInFailedNoSplitScreen, kNoProfileText = alerts::kNoProfileSentToMainMenu,
        kGameFullText = alerts::kSignInFailedGameFull,
                kFailedText = alerts::kSignInFailedGeneric, kCampaignText = alerts::kSignInGameInCampaign,
                              kMatchmakingText = alerts::kSignInGameInMatchmaking, kTheaterText = alerts::kSignInGameInTheater,
                                  kContentText = alerts::kSignInUserContentNotPermitted };
    enum Question : uint32_t { kUseGuide = 0x30000, kUseGuideOrTemporary = questions::kNotSignedInBringUpGuideOrUseTemporaryAccount,
        kConfirmTemporary = questions::kConfirmTheUseOfATemporaryAccount, kPermissionsQuestion = questions::kSignInFailedOnlinePermissions1Player };
    // {.., +36 how important, +40 for whom, +44 the question's screen, +48 message, +52 question, +56 (byte) the console's menu was open,
    // +60 when it closed, +64 (byte) a question was taken away, +65 (byte) show nothing}
    const auto Forget = [&] {
        Store32(kPendingJoin + 36, 0);
        Store32(kPendingJoin + 40, kNone);
    };

    // What is still shown?
    if (const uint32_t message = Load32(kPendingJoin + 48); message != kNone
        && Call(ctx, base, player_message_find, kPlayerMessages, kAllUsers, message, 0u) == 0)
    {
        for (uint32_t i = 0; i < 4; ++i)
        {
            if (const uint32_t state = kOwnReports + 176 + i * kUserSize; int32_t(Load32(state)) >= kNeedsPermission)
                Store32(state, kDone);
        }
        Store32(kPendingJoin + 48, kNone);
        Forget();
    }
    if (const uint32_t question = Load32(kPendingJoin + 52); question != kNone)
    {
        const uint32_t screen = Call(ctx, base, slot_list_find_last, kMenus, 4u, Load32(kPendingJoin + 44));
        bool isShown = screen != 0 && Load32(screen + 6792) == question;
        if (!isShown)
        {
            // It may also be about to open
            GuestFrame frame(ctx, base, 96);
            const uint32_t entryAt = frame.Address(0);
            Store32(entryAt, 0);
            while (!isShown && True(Call(ctx, base, menu_messages_find, kNone, kAllUsers, kAllUsers, entryAt)))
                isShown = Load32(Load32(entryAt) + 8) == 6 && Load32(Load32(entryAt) + 28) == question;
        }
        if (!isShown)
        {
            Store32(kPendingJoin + 52, kNone);
            Forget();
            Store32(kPendingJoin + 44, kNone);
        }
    }

    // What is the most important thing now?
    int32_t most = 0, waiting = 0;
    uint32_t user = kNone;
    for (uint32_t i = 0; i < 4; ++i)
    {
        const int32_t state = int32_t(Load32(kOwnReports + 176 + i * kUserSize));
        if (state != kNothing && state != kDone)
            ++waiting;
        if (state >= most)
        {
            most = state;
            user = kAllUsers;
        }
    }
    const bool isSaving = True(Call(ctx, base, saving_indicator_is_shown));
    uint32_t message = Load32(kPendingJoin + 48), wantedMessage = kNone, wantedQuestion = kNone;
    if (!isSaving && waiting == 0 && most < kNoProfile)
    {
        const bool isLeaving = Load8(kLifeCycle) != 0 && Load32(Load32(kLifeCycle + 88) + kLeaving) != 0;
        if (isLeaving || message == kNoProfileText)
        {
            // In the main menu without a profile: say so. In a game: leave it
            const uint32_t game = TlsSlot(ctx, kGame);
            if (game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0)
            {
                if (Load32(game + 16) == 3)
                    most = kNoProfile;
                else
                    Call(ctx, base, network_request_leaving, 0u);
            }
        }
    }
    if (most >= kNeedsPermission)
    {
        if (most < int32_t(Load32(kPendingJoin + 36)))
        {
            wantedQuestion = Load32(kPendingJoin + 52);
            wantedMessage = message;
        }
        else
        {
            switch (most)
            {
                case kNeedsPermission: wantedQuestion = kPermissionsQuestion; break;
                case kContentForbidden: wantedMessage = kContentText; break;
                case kFailed: wantedMessage = kFailedText; break;
                case kInMatchmaking: wantedMessage = kMatchmakingText; break;
                case kInTheater: wantedMessage = kTheaterText; break;
                case kInCampaign: wantedMessage = kCampaignText; break;
                case kGameFull: wantedMessage = kGameFullText; break;
                case kNoSplitScreen: wantedMessage = kNoSplitScreenText; break;
                case kNoProfile: wantedMessage = kNoProfileText; break;
                case kNotSignedIn: wantedQuestion = Call(ctx, base, network_session_get_class) == 2 ? kUseGuide
                    : kUseGuideOrTemporary; break;
                case kTemporaryAccount: wantedQuestion = kConfirmTemporary; break;
                default: break;
            }
        }
    }

    // Nothing while the console's own menu is open, and for a moment after it
    uint32_t now = 0;
    const auto Now = [&] { return now = Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds); };
    const auto WantNothing = [&] { wantedMessage = wantedQuestion = kNone; };
    if (Load8(kMenuMessages + 204) == 0)
    {
        if (Load8(kPendingJoin + 56) == 0)
        {
            if (const uint32_t closed = Load32(kPendingJoin + 60); int32_t(Now() - closed) < kClosingTicks)
                WantNothing();
        }
        else
        {
            Store32(kPendingJoin + 60, Now());
            Store8(kPendingJoin + 56, 0);
            WantNothing();
        }
        if (Load8(kPendingJoin + 65) != 0)
            WantNothing();
    }
    else
    {
        WantNothing();
        Store8(kPendingJoin + 65, 0);
        Store8(kPendingJoin + 56, 1);
        Store32(kPendingJoin + 60, Now());
    }

    // Take away what isn't wanted any more
    if (const uint32_t whose = Load32(kPendingJoin + 40); message != kNone && (message != wantedMessage || whose != user))
    {
        Call(ctx, base, player_message_remove, kPlayerMessages, message, whose, 0u);
        message = kNone;
        Store32(kPendingJoin + 48, kNone);
        Forget();
    }
    if (const uint32_t question = Load32(kPendingJoin + 52); question != kNone && (question != wantedQuestion || Load32(kPendingJoin + 40) != user))
    {
        if (const uint32_t screen = Call(ctx, base, slot_list_find_last, kMenus, 4u, Load32(kPendingJoin + 44)); screen != 0)
        {
            CallMethod(ctx, base, screen, 192, 0u, 1u);
            Store8(kPendingJoin + 64, 1);
            Store32(kPendingJoin + 52, kNone);
            Forget();
            Store32(kPendingJoin + 44, kNone);
        }
        message = Load32(kPendingJoin + 48);
    }
    if (message != kNone || Load32(kPendingJoin + 52) != kNone)
        return now;

    // And show what is
    if (wantedMessage == kNone)
    {
        if (wantedQuestion == kNone)
            return now;
        uint32_t screen = Call(ctx, base, menu_memory_allocate, kPartSize);
        if (screen != 0)
            screen = Call(ctx, base, question_request_construct, screen, user, 4u, menu::kTopMost, wantedQuestion, menu::kNetworking);
        if (screen == 0)
        {
            most = 0;
            user = kNone;
            wantedQuestion = kNone;
        }
        else
        {
            Store32(kPendingJoin + 44, Load32(screen + 12));
            Call(ctx, base, menu_message_post, screen);
        }
    }
    else
    {
        Call(ctx, base, player_message_show, kPlayerMessages, wantedMessage, 0u, 0u, user, 0u, 1u);
        if (wantedMessage == kNoProfileText)
            Call(ctx, base, network_leave_all_sessions);
    }
    Store32(kPendingJoin + 36, uint32_t(most));
    Store32(kPendingJoin + 40, user);
    Store32(kPendingJoin + 48, wantedMessage);
    Store32(kPendingJoin + 52, wantedQuestion);
    return now;
})

// Shows why a game couldn't be joined, once the attempt has ended.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247A2A8, join_failure_show, {
    constexpr uint32_t kJoining = 1;
    // The messages' names ("join_failed_.."), one for each result of an attempt; 0: it is no failure
    static constexpr uint32_t kTexts[] = {
        0,        0,        alerts::kJoinFailedGenericError,  // -, -, generic_error
        // failed_to_find_session, not_enough_space, game_not_open
        alerts::kJoinFailedFailedToFindSession,  alerts::kJoinFailedNotEnoughSpace,  alerts::kJoinFailedGameNotOpen,
        // target_is_matchmaking, host_timed_out, peer_version_too_low
        alerts::kJoinFailedTargetIsMatchmaking,  alerts::kJoinFailedHostTimedOut,  alerts::kJoinFailedPeerVersionTooLow,
        // host_version_too_low, unable_to_connect_open_nat, .._moderate_nat
        alerts::kJoinFailedHostVersionTooLow,  alerts::kJoinFailedUnableToConnectOpenNat,  alerts::kJoinFailedUnableToConnectModerateNat,
        // .._closed_nat, .._party_open_nat, .._party_moderate_nat
        alerts::kJoinFailedUnableToConnectClosedNat,  alerts::kJoinFailedUnableToConnectPartyOpenNat,
            alerts::kJoinFailedUnableToConnectPartyModerateNat,
        // .._party_strict_nat, party_member_not_online_enabled, film_in_progress
        alerts::kJoinFailedUnableToConnectPartyStrictNat,  alerts::kJoinFailedPartyMemberNotOnlineEnabled,  alerts::kJoinFailedFilmInProgress,
        // campaign_in_progress, user_content_not_permitted
        alerts::kJoinFailedCampaignInProgress,  alerts::kJoinFailedUserContentNotPermitted,
    };
    const uint32_t gameMode = Call(ctx, base, network_get_game_mode), waitsAt = kPendingJoin + 8;
    if (gameMode == kJoining)
    {
        bool isRunning = false;
        if (Load8(kLifeCycle) != 0)
        {
            const uint32_t state = Load32(kLifeCycle + life_cycle::kState);
            isRunning = state == life_cycle::kJoining ? Load32(kLifeCycle + 39536) == 17 : state == life_cycle::kPostMatch
                && (Load16(kLifeCycle + 78296) & 8) != 0;
        }
        if (!isRunning)
            Store8(waitsAt, 1);
        return gameMode;
    }
    if (Load8(waitsAt) == 0)
        return gameMode;
    if (const uint32_t text = gameMode < std::size(kTexts) ? kTexts[gameMode] : alerts::kJoinFailedGenericError; text != 0)
    {
        Call(ctx, base, player_message_show, kPlayerMessages, text, 0u, 0u, kAllUsers, 0u, 1u);
        Store32(kPendingJoin + 12, text);
    }
    const uint32_t left = Call(ctx, base, remote_join_cancel);
    Store8(waitsAt, 0);
    return left;
})

// Puts a hint in one of the lines on a player's screen, such as "Hold X to pick up".
//   In:  r3 which player at this console; r4 the text's name; r6 which line
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247AF80, chud_set_hint, {
    constexpr uint32_t kDisplaySize = 10368, kLines = 8112;
    const uint32_t user = ctx.r3.u32, line = ctx.r6.u32;
    GuestFrame frame(ctx, base, 544);
    const uint32_t text = frame.Address(0);
    Store16(text, 0);
    Call(ctx, base, output_user_get_prompt, user, ctx.r4.u32, text);
    return Call(ctx, base, list_line_set_text, TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize + kLines, text, kNone, kNone, line);
})

// Chooses the hints on a player's screen: what the button would do here (get in, pick up, change weapons), why nobody comes back to life,
// and the message in the middle.
//   In:  r3 which player at this console, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247AFF0, chud_update_hints, {
    constexpr uint32_t kDisplaySize = 10368, kLines = 8112, kPlayerSize = 880;
    constexpr uint32_t kUnits = 4099, kWeapon = 4, kEquipment = 8, kDevices = 272, kVehicle = 2;  // kinds of objects, one bit each
    constexpr uint32_t kNoHints = 0x828C48DA, kEmptyText = 0x82000A74;
    enum Line : uint32_t { kFirst = 0, kSecond = 1, kMiddle = 2 };
    // What the button would do now
    enum Action : uint32_t { kNothing = 0, kSwapWeapon = 1, kUseEquipment = 2, kUseDevice = 3, kEnterSeat = 4, kBoardSeat = 5,
                kReload = 7, kPlantSeat = 8,
                             kTakeWeapon = 9, kFlipVehicle = 10 };
    const uint32_t user = ctx.r3.u32, player = user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4) : kNone;
    // {what (2 bytes), +2 which seat (2 bytes), or bits, +4 the object}
    const uint32_t action = TlsSlot(ctx, tls::kPlayerControlGlobals) + user * 108 + 1004;
    const uint32_t record = TlsElement(ctx, kPlayers, player, kPlayerSize), whyNot = Load16(TlsSlot(ctx, tls::kPlayersGlobals) + 122);
    GuestFrame frame(ctx, base, 736);
    const uint32_t scratch = frame.Address(0), middle = frame.Address(112);
    bool hasFirst = false, hasSecond = false;
    const auto ShowFirst = [&](uint32_t text) {
        Call(ctx, base, chud_set_hint, user, text, kNone, uint32_t(kFirst));
        hasFirst = true;
    };
    const auto ShowSecond = [&](uint32_t text) {
        Call(ctx, base, chud_set_hint, user, text, kNone, uint32_t(kSecond));
        hasSecond = true;
    };
    const auto Definition = [&](uint32_t object) { return TagOf(Load32(Data(ctx, object))); };
    const auto Is = [&](uint32_t kinds) { return True(Call(ctx, base, reference_object_is_type, action, kinds, action)); };
    // One of a unit's two weapons: +602 and +603 tell which of its four places
    const auto WeaponIn = [&](uint32_t data, uint32_t hand) {
        const int32_t place = int8_t(Load8(data + 602 + hand));
        return place != -1 ? Load32(data + (uint32_t(place) + 152) * 4) : kNone;
    };
    const auto IsEmpty = [&] { return True(Call(ctx, base, hud_meter_is_empty, scratch)); };

    // Nothing to do here: something about the seat or the weapons
    const auto HintForUnit = [&] {
        const uint32_t unit = Load32(record + 40);
        if (unit == kNone)
            return;
        const uint32_t data = Data(ctx, unit), right = WeaponIn(data, 0), left = WeaponIn(data, 1), vehicle = Load32(data + 16);
        bool maySwap = true;
        if (const int32_t seat = Short(data + 582); vehicle != kNone && seat != -1)
        {
            // {bits: 4 drives, 8 shoots, 2048 has something special, .., +16 a marker, +20 and +24 hints for the special thing: while it can be
            // used and while it can't, +28 the usual hint}
            const uint32_t entry = Load32(Definition(vehicle) + 676) + uint32_t(seat) * 228, bits = Load32(entry);
            maySwap = (bits & 12) == 0;
            uint32_t text = 0;
            if ((bits & 2048) != 0)
            {
                const int32_t which = int8_t(Load8(data + 650));
                const int32_t level = which != -1 ? int8_t(Load8(data + uint32_t(which) + 652)) : 0;
                if (const uint32_t marker = Load32(entry + 16); level > 0 && marker != 0)
                    if (int16_t(Call(ctx, base, object_markers_get, vehicle, marker, scratch, 1u, 0u)) == 1)
                        text = Load32(entry + 20);
            }
            for (uint32_t at = (bits & 2048) != 0 ? 24 : 28; at <= 28 && text == 0; at += 4)
                text = Load32(entry + at);
            if (text != 0)
            {
                ShowFirst(text);
                return;
            }
        }
        if (right == kNone || !maySwap)
            return;

        // Are the weapons in its hands empty?
        Call(ctx, base, weapon_get_display_values, right, scratch);
        bool areEmpty = IsEmpty();
        if (left != kNone)
        {
            Call(ctx, base, weapon_get_display_values, left, scratch);
            areEmpty = areEmpty && IsEmpty();
        }
        if (!areEmpty)
            return;
        const uint32_t other = Call(ctx, base, unit_get_weapon_to_switch_to, Load32(record + 40));
        if (other != kNone)
        {
            Call(ctx, base, weapon_get_display_values, other, scratch);
            if (!IsEmpty())
            {
                ShowFirst(Load32(Definition(other) + 284));  // change to the other one
                return;
            }
        }
        ShowFirst(Load32(Definition(right) + 292));  // no ammunition at all
    };

    const uint32_t object = Load32(action + 4);
    switch (Load16(action))
    {
        case kNothing: HintForUnit(); break;
        case kSwapWeapon:
        case kTakeWeapon:
            if (Is(kWeapon))
            {
                const uint32_t bits = Load8(action + 2), definition = Definition(object);
                const uint32_t first = (bits & 1) != 0 ? Load32(definition + 264) : (bits & 2) != 0 ? Load32(definition + 268) : 0;
                const uint32_t second = (bits & 4) != 0 ? Load32(definition + 272) : (bits & 8) != 0 ? Load32(definition + 276) : 0;
                if (second != 0)
                    ShowSecond(second);
                if (first != 0)
                    ShowFirst(first);
            }
            break;
        case kUseEquipment:
            if (Is(kEquipment))
                if (const uint32_t text = Load32(Definition(object) + 268); text != 0)
                    ShowFirst(text);
            break;
        case kUseDevice:
            if (Is(kDevices))
            {
                const uint32_t type = Load8(ObjectEntry(ctx, object) + 3);
                const uint32_t text = type == 4 ? Load32(Definition(object) + 404) : type == 8 ? Load32(Definition(object) + 408) : 0;
                if (text != 0)
                    ShowFirst(text);
            }
            break;
        case kEnterSeat:
        case kBoardSeat:
        case kPlantSeat:
            if (Is(kUnits))
            {
                const uint32_t definition = Definition(object);
                const int32_t seat = Short(action + 2);
                const bool exists = seat >= 0 && seat < int32_t(Load32(definition + 672));
                ShowFirst(exists ? Load32(Load32(definition + 676) + uint32_t(seat) * 228 + 176) : 0);
            }
            break;
        case kReload:
            if (Call(ctx, base, object_try_and_get_and_verify_type, object, kUnits) != 0)
                if (const uint32_t weapon = WeaponIn(Data(ctx, object), 0); weapon != kNone)
                {
                    const uint32_t text = Load32(Definition(weapon) + 288);
                    if (text != 0 && text != kNone)
                        ShowFirst(text);
                    else
                        hasFirst = true;
                }
            break;
        case kFlipVehicle:
            if (Is(kVehicle))
                ShowFirst(Load32(Definition(object) + 1032));
            break;
        default: break;
    }

    // Playing together: why can't the others come back to life now?
    if (!hasSecond)
        switch (int16_t(whyNot))
        {
            case 3: case 6: case 10: case 11: ShowSecond(names::kHudRespawnFailureUnsafe); break;
            case 5: ShowSecond(names::kHudRespawnFailureCombat); break;
            case 7: ShowSecond(names::kHudRespawnFailureMoving); break;
            case 8: ShowSecond(names::kHudRespawnFailureVehicle); break;
            default: break;
        }

    const auto SetLine = [&](Line line, uint32_t text) {
        return Call(ctx, base, list_line_set_text, TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize + kLines, text, kNone, kNone,
            uint32_t(line));
    };
    if (Load8(kNoHints) == 0)
    {
        if (!hasSecond)
            SetLine(kSecond, kEmptyText);
        if (!hasFirst)
            SetLine(kFirst, kEmptyText);
    }
    const bool hasMiddle = True(Call(ctx, base, player_get_screen_message, user, middle, 256u, 1u));
    return SetLine(kMiddle, hasMiddle ? middle : kEmptyText);
})

// Draws the black lines between the parts of a split screen. On a wide screen two or three players don't get its whole width: then also
// what is left.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247C3F8, split_screen_draw_borders, {
    constexpr uint32_t kBlack = 0xFF000000;
    // {.., +400 where the picture begins, +408 where it ends, +412 how high it is}, of 1
    const int32_t users = int32_t(Call(ctx, base, output_user_count_clamped));
    // Nothing to separate
    if (users <= 1)
        return uint32_t(users);
    const auto IsWide = [&] { return Load32(Call(ctx, base, video_mode_get) + 12) != 0; };
    // An old television has always this size
    int32_t width = 640, height = 480;
    if (IsWide())
    {
        width = int16_t(Load32(kScreenWidth));
        height = int16_t(Load32(kScreenWidth + 4));
    }
    GuestFrame frame(ctx, base, 144);
    const uint32_t corners = frame.Address(16);  // four corners {x, y}, 2 bytes each
    const auto Draw = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
        const int32_t values[] = { left, top, right, top, right, bottom, left, bottom };
        for (uint32_t i = 0; i < 8; ++i)
            Store16(corners + i * 2, uint32_t(values[i]));
        return Call(ctx, base, screen_area_draw_color, corners, kBlack);
    };
    const int32_t middleX = width >> 1, middleY = height >> 1;
    uint32_t result = 0;
    // Four players: a cross. Two: only the line across. Three: the upper one has all the width, below there are two
    if (users == 4)
        Draw(middleX - 1, 0, width - middleX + 1, height);
    if (users == 2 || users == 3 || users == 4)
        result = Draw(0, middleY - 1, width, height - middleY + 1);
    if (users == 3)
        result = Draw(middleX - 1, middleY, width - middleX + 1, height);
    if (!IsWide() || (users != 2 && users != 3))
        return result;

    // Beside the picture of the players that have less than the whole width
    const auto Whole = [](double value) { return int32_t(ppc::Fctiwz(value)); };
    const double wide = Single(double(width)), high = Single(double(height));
    const int32_t bottom = users == 2 ? height : Whole(Single(high * Real(kSplitScreenParts + 412)));
    Draw(-1, -1, Whole(Single(wide * Real(kSplitScreenParts + 400))), bottom);
    return Draw(Whole(Single(wide * Real(kSplitScreenParts + 408) - Real(kOne))), -1, width, bottom);
})

// Draws the menus that lie over the game in one view: copies their lists of things to draw, which another thread has made, and draws what
// is near enough.
//   In:  r3 view {screens, .., +8 for each user up to ten of them, 40 bytes, .., +208 how many each has, +228 the area of each}; r4 which
//        user; r5 passed on for drawing; r6 the area {4 corners, 2 bytes each}; r7 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247F168, view_draw_menus, {
    constexpr uint32_t kFadingUser = 4;
    constexpr uint32_t kDataSize = 61440, kEntriesSize = 6144, kEntrySize = 16;
    const uint32_t view = ctx.r3.u32, user = ctx.r4.u32, target = ctx.r5.u32, area = ctx.r6.u32, seventh = ctx.r7.u32;
    if (Load8(kMovieRuns + 1) != 0 && (Load32(kMovieRuns + 32) & 8) != 0)
        return view;
    // The copy of one list: its things, one after the other; then how many bytes they need; then for each {kind, +4 where in the copy, +8
    // how far away, +12 layer}
    GuestFrame frame(ctx, base, 67808);
    const uint32_t lockNote = frame.Address(0), farAt = frame.Address(4), nearAt = frame.Address(8), backAt = frame.Address(12),
        handles = frame.Address(16);
    const uint32_t things = frame.Address(64), entries = things + kDataSize + 4;

    // Which screens are there?
    uint32_t count = 0;
    Call(ctx, base, lock_37_take, lockNote);
    uint32_t result = Call(ctx, base, loaded_entries_remove, kDynamicPictures);
    Copy(view + 228 + user * 8, area, 8);
    const uint32_t countAt = view + (user + 52) * 4;
    for (int32_t i = 0; i < int32_t(Load32(countAt)); ++i)
    {
        if (const uint32_t screen = Load32(view + user * 40 + 8 + uint32_t(i) * 4); screen != 0)
            Store32(handles + count++ * 4, Load32(screen + 200));
    }
    result = Call(ctx, base, font_lock_release, lockNote);

    for (uint32_t i = 0; i < count; ++i)
    {
        // Copy the screen's list while nobody can change it
        uint32_t number = 0;
        Call(ctx, base, lock_37_take, lockNote);
        const uint32_t handle = Load32(handles + i * 4), table = Load32(view);
        if (handle != kNone && int32_t(handle & 0xFFFF) < int32_t(Load32(table + 56)))
        {
            const uint32_t entry = Load32(table + 68) + Load32(table + 36) * (handle & 0xFFFF);
            const int32_t check = Short(entry);
            if (check != 0 && check == int32_t(handle) >> 16 && Load32(entry + 4) != 0)
            {
                CallMethod(ctx, base, Load32(entry + 4), 156);
                // {things, how much fits, how much there is, entries, .., +6156 how many, +6160 the area}
                const uint32_t list = Load32(entry + 4) + 620;
                if (Load32(list) != 0 && Load32(list + 6160) == Load32(area) && Load32(list + 6164) == Load32(area + 4))
                {
                    Call(ctx, base, memory_copy, things, Load32(list), Load32(list + 8));
                    Store32(things + kDataSize, Load32(list + 8));
                    Call(ctx, base, memory_copy, entries, list + 12, kEntriesSize);
                    number = Load32(list + 6156);
                }
            }
        }
        result = Call(ctx, base, font_lock_release, lockNote);
        if (int32_t(number) <= 0)
            continue;

        // Draw what is neither too near nor too far away
        Call(ctx, base, user_interface_get_shared_reals, nearAt, backAt, farAt);
        const double nearest = Single(Real(nearAt) - Real(backAt)), farthest = Single(Real(farAt) - Real(backAt));
        for (uint32_t k = 0; k < (number & 511); ++k)
        {
            const uint32_t entry = entries + k * kEntrySize;
            const double distance = Real(entry + 8);
            if (!(nearest > distance) && !(distance > farthest))
                result = Call(ctx, base, menu_thing_draw, target, things + Load32(entry + 4), area, seventh);
        }
    }
    if (user == kFadingUser)
        return Call(ctx, base, view_draw_fade, view);
    return result;
})

// Adds a part of a menu, and everything inside it, to the list of things to draw.
//   In:  r3 given: passed on to the parts
//        r4 part: {functions, .., +8 its kind, .., +28 what is inside, .., +40 the next one, .., +136 how far away}
//        r5 list: {things, +4 how much fits, +8 how much there is, +12 for each one {kind, where, how far away, layer}, .., +6156 how many}
//        r6 last: passed on to the parts
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824827B8, widget_add_to_drawing_list, {
    enum Kind : uint32_t { kText = 0, kPicture = 1, kGroup = 2, kList = 8 };
    constexpr uint32_t kMost = 384;
    const uint32_t given = ctx.r3.u32, part = ctx.r4.u32, list = ctx.r5.u32, last = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t isVisibleAt = frame.Address(0);
    // First what is inside it
    for (uint32_t inside = Call(ctx, base, triple_value_get, part + 28); inside != 0; inside = Call(ctx, base, triple_value_get,
        inside + 40)) if (Load32(inside + 8) != kList && True(CallMethod(ctx, base, inside, 48, 0u))) Call(ctx, base,
        widget_add_to_drawing_list, given, inside, list, last);
    // Is the part itself to be drawn, and is there still an entry for it?
    uint32_t result = CallMethod(ctx, base, part, 48, isVisibleAt);
    if (!True(result) || Load8(isVisibleAt) == 0 || Load32(list + 6156) >= kMost)
        return result;

    // How much room does its description need?
    uint32_t size = 44;
    switch (Load32(part + 8))
    {
        case kText:
            switch (result = CallMethod(ctx, base, part, 132))  // the longest text it can have
            {
                case 48: size = 248; break;
                case 256: size = 664; break;
                case 1024: size = 2200; break;
                default: size = 0; break;
            }
            break;
        case kPicture: size = 76; break;
        case kGroup: size = 124; break;
        default: break;
    }
    const uint32_t used = Load32(list + 8);
    if (int32_t(used + size) >= int32_t(Load32(list + 4)))
        return result;
    // The part describes itself. Then the list gets an entry that says where this is
    CallMethod(ctx, base, part, 104, Load32(list) + used, given, last, 1u, 1u, 1u);
    const auto Entry = [&] { return list + 12 + Load32(list + 6156) * 16; };
    Store32(Entry(), Load32(part + 8));
    Store32(Entry() + 4, Load32(list + 8));
    Store32(Entry() + 8, Load32(part + 136));
    result = CallMethod(ctx, base, part, 36);
    Store32(Entry() + 12, uint32_t(int32_t(int16_t(Load32(result + 12)))));
    Store32(list + 8, Load32(list + 8) + size);
    Store32(list + 6156, Load32(list + 6156) + 1);
    return result;
})

// Reads what the console tells the game: its own menu opens or closes, somebody signs in or out, the connection is lost, an invitation,
// other music...
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82482CE8, console_notifications_handle, {
    constexpr uint32_t kUserSize = 4176;
    // The numbers that the console gives these things (the last one's meaning is a guess)
    enum Notification : uint32_t { kGuideOpens = 9, kSignInChanged = 10, kStorageChanged = 11, kProfileChanged = 14, kControllersChanged = 18,
                                   kConnectionChanged = 0x02000001, kInviteAccepted = 0x02000002, kContentInstalled = 0x02000007,
                                       kVoiceChatChanged = 0x02000009,
                                   kGuideButtonPressed = 0x06000003, kGuideOther = 0x06010004 };
    enum Connection : uint32_t { kLogonRefused = 0x80151004, kLogonDuplicate = 0x80151005, kLogonConnected = 0x001510F0,
                kLogonDisconnected = 0x001510F1 };
    const uint32_t listener = Load32(kMenuMessages + 200);  // {.., +204 (byte) the console's menu is open}
    // The game has no place yet where the console leaves its messages
    if (listener == 0 || listener == kNone)
        return listener;
    GuestFrame frame(ctx, base, 256);
    const uint32_t valueAt = frame.Address(0), whatAt = frame.Address(4), invite = frame.Address(16);

    // Opens a screen that tells the menus about it
    const auto TellMenus = [&](uint32_t what, uint32_t value) {
        if (const uint32_t part = Call(ctx, base, menu_memory_allocate, 32u); part != 0)
            if (const uint32_t made = Call(ctx, base, menu_event_construct_notice, part, kNone, what, value); made != 0)
                Call(ctx, base, menu_message_post, made);
    };
    const auto CloseSelection = [&] {
        Call(ctx, base, users_storage_has_changed);
        if (const uint32_t screen = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kPregameSelection); screen != 0)
            CallMethod(ctx, base, screen, 192, 0u, 1u);
    };
    uint32_t result = 0;
    // Everything that has come since the last time
    while ((result = Call(ctx, base, __imp__XNotifyGetNext, listener, 0u, whatAt, valueAt)) != 0)
    {
        const uint32_t value = Load32(valueAt);
        switch (Load32(whatAt))
        {
            case kGuideOpens:
                Store8(kMenuMessages + 204, value != 0 ? 1 : 0);
                Call(ctx, base, network_connection_changed, value != 0 ? 0u : 1u);
                break;
            case kSignInChanged: TellMenus(4, value); break;
            case kStorageChanged: CloseSelection(); break;
            case kProfileChanged: TellMenus(5, value); break;
            case kControllersChanged: TellMenus(6, kNone); break;
            case kConnectionChanged:
                switch (value)
                {
                    case kLogonRefused: Call(ctx, base, network_connection_changed, 5u); break;
                    case kLogonDuplicate: Call(ctx, base, player_message_show, kPlayerMessages, alerts::kKickedByDuplicateUser, 0u, 0u, kAllUsers, 0u,
                        1u); break;
                    case kLogonConnected: Call(ctx, base, network_connection_changed, 4u); break;
                    case kLogonDisconnected: Call(ctx, base, network_connection_changed, 6u); break;
                    default: break;
                }
                break;
            case kInviteAccepted:
                // A test version of the game can't accept it, and says so
                if (True(Call(ctx, base, test_version_lacks_matchmaking)) && True(Call(ctx, base, notifications_may_show)))
                {
                    if (const uint32_t part = Call(ctx, base, menu_memory_allocate, 60u); part != 0)
                        if (const uint32_t made = Call(ctx, base, screen_request_construct, part, menu::kAlphaLockedDown, kAllUsers, 4u,
                            menu::kTopMost); made != 0) Call(ctx, base, menu_message_post, made);
                    break;
                }
                // {.., +20 and +28 .., +64 .., +80 it is for a game that others may not see}
                for (uint32_t at = 0; at < 84; at += 4)
                    Store32(invite + at, 0);
                // Who has invited, and to which game? Then go there
                if (Call(ctx, base, XInviteGetAcceptedInfo, value, invite) == 0)
                    Call(ctx, base, lobby_join_game, Load32(invite + 80) == 0 ? 1u : 0u, 2u, invite + 20, invite + 28, invite + 64);
                break;
            case kContentInstalled:
                // Something new was loaded from the network: look anew at what each user has stored
                for (uint32_t i = 0; i < 4; ++i)
                {
                    Store8(kUserRecords + i * kUserSize + 4, 1);
                    Store32(kUserRecords + i * kUserSize, i);
                }
                CloseSelection();
                break;
            case kVoiceChatChanged: Store8(kVoices + 952, value != 0 ? 1 : 0); break;
            case kGuideButtonPressed: Call(ctx, base, console_action_handle); break;
            case kGuideOther: Call(ctx, base, console_gamercard_changed); break;
            default: break;
        }
    }
    return result;
})

// Writes a length of time as a text, such as "2:05". Leaves out days, hours and minutes at the front when they are 0.
//   In:  r3 time: seconds
//        r4 style: with what to begin: 0 days, 1 hours, 2 minutes, 3 seconds
//        r6 out: where to put the text (1024 letters)
//   Out: r3 = 1, or 0 when the text for it is missing
// (name unconfirmed)
H3_REPLACE_INT(82484760, time_print, {
    enum Style : uint32_t { kDays = 0, kHours = 1, kMinutes = 2, kSeconds = 3 };
    const int32_t time = int32_t(ctx.r3.u32);
    const uint32_t out = ctx.r6.u32, seconds = uint32_t(time % 60), minutes = uint32_t(time / 60 % 60);
    const uint32_t hours = uint32_t(time / 3600 % 24), days = uint32_t(time / 3600 / 24);
    uint32_t style = ctx.r4.u32;
    // Begin with the first one that isn't 0
    if (style == kDays && days == 0)
        style = kHours;
    if (style == kHours && hours == 0)
        style = kMinutes;
    if (style == kMinutes && minutes == 0)
        style = kSeconds;
    if (style > kSeconds)
        return 0;
    GuestFrame frame(ctx, base, 2112);
    // How a time is written depends on the language, so the pattern comes from a file
    const uint32_t format = frame.Address(0);
    Store16(format, 0);
    const uint32_t shared = Call(ctx, base, user_interface_shared_globals_get), texts = shared != 0 ? Load32(shared + 28) : kNone;
    // Four patterns follow each other in that file: with days, with hours, with minutes, only seconds
    if (texts == kNone || !True(Call(ctx, base, text_list_read, texts, names::kDateFormatDaysHoursMinutesSeconds + style, format)))
        return 0;
    switch (style)
    {
        case kDays: Call(ctx, base, wide_text_print_1024, out, format, days, hours, minutes, seconds); break;
        case kHours: Call(ctx, base, wide_text_print_1024, out, format, hours, minutes, seconds); break;
        case kMinutes: Call(ctx, base, wide_text_print_1024, out, format, minutes, seconds); break;
        default: Call(ctx, base, wide_text_print_1024, out, format, seconds); break;
    }
    return 1;
})

// Gives the text that tells who can join the group of players: "full", "offline", "open to friends"...
//   In:  r3 menu: the menu that has the texts
//        r4 out: where to put the text
//        r5 size: how many letters fit
//   Out: r3 = 1 when there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(82484A18, lobby_get_privacy_text, {
    enum Name : uint32_t { kClosed = menu::kPrivacyClosed, kInviteOnly = menu::kPrivacyInviteOnly, kOpenToFriends = menu::kPrivacyOpenToFriends,
        kOpenToPublic = menu::kPrivacyOpenToPublic,
                kFull = menu::kPrivacyFull, kOffline = menu::kPrivacyOffline,
                           kSystemLink = menu::kPrivacySystemLink };
    constexpr uint32_t kMostLetters = 1024;
    const uint32_t menu = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32;
    if (!True(Call(ctx, base, session_is_active)))
        return 0;
    GuestFrame frame(ctx, base, 2096);
    const uint32_t text = frame.Address(0);
    Store16(text, 0);
    uint32_t name = kClosed;
    const int32_t most = int32_t(Call(ctx, base, session_get_player_limit));
    // The first of these that is true counts
    if (int32_t(Call(ctx, base, session_get_player_count)) >= most)
        name = kFull;
    else if (Call(ctx, base, network_session_get_class) == 1)
        name = kSystemLink;
    else if (Call(ctx, base, network_session_get_class) == 0)
        name = kOffline;
    else if (!True(Call(ctx, base, session_is_closed)))
        // Nothing special: it is what the leader has chosen
        switch (Call(ctx, base, lobby_get_privacy))
        {
            case 0: name = kOpenToPublic; break;
            case 1: name = kOpenToFriends; break;
            case 2: name = kInviteOnly; break;
            default: break;
        }
    // The menu's file knows the text to this name
    if (!True(CallMethod(ctx, base, menu, 124, name, text)))
        return 0;
    Call(ctx, base, ustrncpy, out, text, size > kMostLetters ? kMostLetters : size);
    return 1;
})

// Lets a screen show another one of its groups of parts, or another one of its lists of data. The old one fades out, the new one comes in.
//   In:  r3 screen: {.., +224 the group that is shown, +228 the list, +232 and +236 the ones before, +240 and +244 their numbers, .., +340
//          groups, .., +352 lists}
//        r4 kind: 0 a group, 1 a list
//        r5 name: its name
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82485758, screen_change_shown_part, {
    enum Animation : uint32_t { kComeIn = 14, kGoOut = 15 };
    const uint32_t screen = ctx.r3.u32, kind = ctx.r4.u32, name = ctx.r5.u32;
    // Look for the name
    int32_t found = -1;
    if (kind == 0)
    {
        const uint32_t groups = Load32(screen + 344);
        for (int32_t i = 0; found == -1 && i < int32_t(Load32(screen + 340)); ++i)
            if (Load32(groups + uint32_t(i) * 108 + 20) == name)
                found = i;
    }
    else if (kind == 1)
    {
        const uint32_t lists = Load32(screen + 356);
        for (int32_t i = 0; found == -1 && i < int32_t(Load32(screen + 352)); ++i)
            if (const uint32_t tag = Load32(lists + uint32_t(i) * 16 + 12); tag != kNone && Load32(TagOf(tag) + 4) == name)
                found = i;
    }
    const uint32_t shownAt = screen + (kind + 56) * 4, beforeAt = screen + (kind + 58) * 4, numberAt = screen + (kind + 60) * 4;
    // There is none, or it is shown already
    if (found == -1 || uint32_t(found) == Load32(numberAt))
        return screen;
    // Only one can fade out at a time: the one before has to go at once
    Call(ctx, base, menu_screen_remove_part, screen, Load32(beforeAt));
    const uint32_t old = Load32(shownAt);
    Store32(shownAt, 0);
    Store32(beforeAt, old);
    if (old != 0)
        Call(ctx, base, widget_start_animation, old, uint32_t(kGoOut), kNone, 1u);
    const uint32_t made = Call(ctx, base, screen_make_part, screen, screen + 268, kind, uint32_t(found));
    Store32(shownAt, made);
    if (made != 0)
    {
        Store32(numberAt, uint32_t(found));
        CallMethod(ctx, base, made, 12);
        Call(ctx, base, widget_start_animation, Load32(shownAt), uint32_t(kComeIn), kNone, 1u);
    }
    Store32(numberAt, uint32_t(found));
    return made;
})

// Gives a screen's lists of groups and data.
//   In:  r3 the screen
//   Out: r3 = their address
// (name unconfirmed)
H3_REPLACE_INT(824859B0, screen_get_definition, { return ctx.r3.u32 + 268; })

// Finishes loading a screen: lets it make its parts and begin its animations, if that is still to do, and tells its sources of data.
//   In:  r3 screen: {functions, .., +248 (byte) isn't finished, .., +404 its sources of data, .., +532 how many}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82485EE8, screen_finish_loading, {
    constexpr uint32_t kAppear = 7;
    const uint32_t screen = ctx.r3.u32;
    uint32_t result = screen;
    // This is done only once
    if (Load8(screen + 248) != 0)
    {
        Store8(screen + 248, 0);
        // Four functions of the screen, in this order. They make its parts and fill them
        for (const uint32_t function : { 16u, 136u, 8u, 12u })
            CallMethod(ctx, base, screen, function);
        result = Call(ctx, base, widget_start_animation, screen, kAppear, kNone, 1u);
    }
    for (int32_t i = 0; i < int32_t(Load32(screen + 532)); ++i)
        result = CallMethod(ctx, base, Load32(screen + 404 + uint32_t(i) * 4), 12);
    return result;
})

// Updates a screen, and closes it when the player to whom it belongs isn't there any more.
//   In:  r3 the screen
//        r4 time: the time of the menus
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82485FB0, screen_update_and_check_user, {
    constexpr uint32_t kProfileSize = 2512;
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, widget_update_inside, screen, time);
    const uint32_t user = Call(ctx, base, widget_get_controller, screen);
    // It belongs to nobody, or to all of them
    if (user == kNone || user == kAllUsers)
        return user;
    if (const uint32_t isPresent = Call(ctx, base, user_is_present, kConsoleUsers + user * kProfileSize); True(isPresent))
        return isPresent;
    // The user is gone: close the screen
    return CallMethod(ctx, base, screen, 192, 0u, 1u);
})

// Gives something to a part of a menu that has a certain name, if there is one.
//   In:  r3 the menu; r4 the part's name; r5 what to give it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824869E8, widget_give_to_child, {
    const uint32_t menu = ctx.r3.u32, name = ctx.r4.u32, given = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t part = Call(ctx, base, widget_find_child, menu, widgets::kText, name);
    return part != 0 ? CallMethod(ctx, base, part, 144, menu, given) : 0;
})

// Looks up one of the numbers that a screen's data has under the name "constants".
//   In:  r3 screen: {.., +404 its sources of data, .., +532 how many}
//        r4 wanted: the number's name
//   Out: r3 = the number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82486CA0, screen_get_constant, {
    constexpr uint32_t kFirst = 24, kNext = 28, kGetNumber = 44, kGetName = 52;  // a name; functions of a source of data
    const uint32_t screen = ctx.r3.u32, wanted = ctx.r4.u32;
    // Which source of data has them?
    uint32_t source = 0;
    for (int32_t i = 0; i < int32_t(Load32(screen + 532)); ++i)
        if (const uint32_t each = Load32(screen + 404 + uint32_t(i) * 4); Load32(each + 4) == menu::kConstants)
        {
            source = each;
            break;
        }
    if (source == 0)
        return kNone;
    GuestFrame frame(ctx, base, 48);
    const uint32_t nameAt = frame.Address(0), numberAt = frame.Address(4);
    // Each line there has a name and a value
    for (uint32_t line = CallMethod(ctx, base, source, kFirst); line != kNone; line = CallMethod(ctx, base, source, kNext, line))
    {
        Store32(nameAt, kNone);
        if (!True(CallMethod(ctx, base, source, kGetName, line, names::kName, nameAt)) || Load32(nameAt) != wanted)
            continue;
        Store32(numberAt, kNone);
        if (True(CallMethod(ctx, base, source, kGetNumber, line, names::kValue, numberAt)))
            return Load32(numberAt);
    }
    return kNone;
})
