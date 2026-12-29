// The campaign's lobby from step to step, what the names in the messages of a multiplayer game stand for ("#cause_player"), and the table that
// makes the picture as bright as the player likes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_menus.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(821AB128, usprintf_s);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(82206E50, player_get_score_for_limit);
H3_GAME_FUNCTION(82206F90, team_get_points);
H3_GAME_FUNCTION(82207148, game_engine_get_points_to_win);
H3_GAME_FUNCTION(82207780, teams_find_leader);
H3_GAME_FUNCTION(822077F0, players_find_leader);
H3_GAME_FUNCTION(82208668, game_engine_get_round_index);
H3_GAME_FUNCTION(8224F120, text_compare_with_length);
H3_GAME_FUNCTION(8224FB40, player_copy_name);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(8229AA38, engine_get_result_text);
H3_GAME_FUNCTION(8229AAB0, engine_get_general_text);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246C2F8, session_has_player);
H3_GAME_FUNCTION(8246C5E0, lobby_get_player_entry);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246D740, lobby_get_difficulty);
H3_GAME_FUNCTION(8247BA48, user_find_signed_in);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(824A2C08, lobby_keep_kind_settings);
H3_GAME_FUNCTION(824C53B8, lobby_resume_stored_game);
H3_GAME_FUNCTION(824F0F90, lobby_screen_update);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::cseries::atomics::Barrier;
    using h3::native::cseries::atomics::Exchange;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
}

// One step of the campaign's lobby: shows the difficulty, and goes on with a stored game when a player is alone. While the list of that player's
// files is still being read, a window asks them to wait.
//   In:  r3 screen: the page {.., +200 its number, .., +6800 how many players there were, or -1, +6804 the accounts of the 16 players, 8 bytes each,
//        +6932 whose stored game shall go on, or -1, +6936 since when the window is there, 0 = there is none}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C4D48, campaign_lobby_update, {
    constexpr uint32_t kPlayersKnown = 6800, kAccounts = 6804, kUserToResume = 6932, kWaitsSince = 6936;
    constexpr uint32_t kMostPlayers = 16, kAccountSize = 8, kUsers = 4;
    constexpr uint32_t kGathers = 2, kCampaign = 0;     // a state of the session; a kind of lobby
    constexpr uint32_t kFilesSize = 672, kIsRead = 2;   // the stored files of a user {.., +664 bits}
    constexpr uint32_t kIsClosing = 188, kClose = 192;  // functions of a window
    constexpr uint32_t kLeastTime = 3000;               // the window stays that long, in milliseconds: so it can be read
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t accounts = frame.Address(0);
    uint32_t newUser = kNone;
    Call(ctx, base, lobby_screen_update);
    if (True(Call(ctx, base, session_is_active)) && Call(ctx, base, session_get_menu_state) == kGathers)
    {
        if (const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kDifficultyImage); picture != 0)
            Store32(picture + 204, Call(ctx, base, lobby_get_difficulty));
        // Who is there?
        const uint32_t players = Call(ctx, base, session_get_player_count);
        SetToZero(accounts, kMostPlayers * kAccountSize);
        for (uint32_t i = 0; i < kMostPlayers; ++i)
            if (True(Call(ctx, base, session_has_player, i)))
                CopyBytes(accounts + i * kAccountSize, Call(ctx, base, lobby_get_player_entry, i), kAccountSize);
        // Somebody else is alone here now: the settings are theirs, and so is the stored game
        if (Load32(screen + kPlayersKnown) != kNone && players == 1
            && CompareBytes(accounts, screen + kAccounts, kMostPlayers * kAccountSize) != 0)
        {
            Call(ctx, base, lobby_keep_kind_settings, kLobbyChoices, kCampaign);
            newUser = Call(ctx, base, user_find_signed_in);
        }
        Store32(screen + kPlayersKnown, players);
        Call(ctx, base, memory_copy, screen + kAccounts, accounts, kMostPlayers * kAccountSize);
    }

    const bool isWaiting = Load32(screen + kWaitsSince) != 0;
    if (newUser < kUsers)
        Store32(screen + kUserToResume, newUser);
    const uint32_t user = Load32(screen + kUserToResume);
    bool mustWait = false;
    if (user < kUsers)
        if (const uint32_t files = kStoredFiles + user * kFilesSize; True(Call(ctx, base, allocation_is_live, files)))
        {
            mustWait = (Load32(files + 664) & kIsRead) == 0;
            if (!mustWait)
            {
                Call(ctx, base, lobby_resume_stored_game, screen, user);
                Store32(screen + kUserToResume, kNone);
            }
        }

    if (mustWait && !isWaiting)
    {
        // Open the window that asks them to wait
        const uint32_t forUser = Load32(screen + kUserToResume);
        const uint32_t request = Call(ctx, base, menu_memory_allocate, 72u);
        if (request != 0)
        {
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            const uint32_t message = Call(ctx, base, wait_window_request_construct, request, forUser, window,
                menu::kPregameSelectionEnumerationInProgressTitle, menu::kPregameSelectionEnumerationInProgressMessage);
            if (message != 0)
            {
                Store32(message + 48, Load32(screen + 200));
                Call(ctx, base, menu_message_post, message);
                const uint32_t now = Load32(kMenuTime);
                Barrier();
                Store32(screen + kWaitsSince, now);
            }
        }
        Barrier();
        Exchange(base, kResumingUser, kNone);
    }
    else if (!mustWait && isWaiting)
    {
        // It isn't needed any more
        const uint32_t window = Call(ctx, base, widget_find_child, screen, widgets::kScreen, menu::kInProgress);
        if (window == 0 || True(CallMethod(ctx, base, window, kIsClosing)))
            return ctx.r3.u32;
        const uint32_t now = Load32(kMenuTime);
        Barrier();
        if (now - Load32(screen + kWaitsSince) < kLeastTime)
            return ctx.r3.u32;
        CallMethod(ctx, base, window, kClose, 0u, 1u);
        Store32(screen + kWaitsSince, 0);
    }
    return ctx.r3.u32;
})

// Finds out what a name in a message of a multiplayer game stands for, for example "#cause_player", and writes that instead.
//   In:  r3 reader: the player who reads it, or -1
//        r4 the name, wide letters without a 0 at the end
//        r5 length: how many letters it has
//        r6 values: what has happened {the kind of event, +4 which one, .., +16 the player who did it, +20 their team, +24 the player to whom it was
//        done, +28 their team}, or 0
//        r7 out: gets the text
//        r8 room: how many letters fit
//   Out: r3 = how many letters it has written, 0 if the name stands for nothing now
// (name unconfirmed)
H3_REPLACE_INT(8224F198, message_write_value_of_name, {
    // The names, as they stand in the program (wide letters)
    constexpr uint32_t kCausePlayer = 0x82040218, kEffectPlayer = 0x82040234, kCauseTeam = 0x82040254, kEffectTeam = 0x8204026C;
    constexpr uint32_t kWinningTeam = 0x82040288, kWinningPlayer = 0x820402A4, kCurrentRound = 0x820402C4, kTotalRounds = 0x820402E4;
    constexpr uint32_t kCauseTeamScore = 0x82040300, kOpponentScore = 0x82040324;  // "#cause_team_opponent_score"
    constexpr uint32_t kLocalPlayerScore = 0x8204035C, kLocalTeamScore = 0x82040384, kScoreToWin = 0x820403A8;
    constexpr uint32_t kSpawnTime = 0x820403C4, kLivesRemaining = 0x820403E8, kSwitchSideTime = 0x82040418;
    constexpr uint32_t kAsText = 0x8203E030, kAsNumber = 0x82000C80;  // "%s" and "%d"
    constexpr uint32_t kMultiplayer = 2, kTeams = 8, kPlayerSize = 880;
    constexpr uint32_t kWriteOwnName = 284;  // a function of the kind of game
    const uint32_t reader = ctx.r3.u32, name = ctx.r4.u32, length = ctx.r5.u32, values = ctx.r6.u32, out = ctx.r7.u32;
    const int32_t room = int32_t(ctx.r8.u32);
    GuestFrame frame(ctx, base, 6800);
    const auto Is = [&](uint32_t text) { return Call(ctx, base, text_compare_with_length, text, name, length) == 0; };
    // Each value is written on the stack first, at a place of its own; an empty text to begin with
    const auto Begin = [&](uint32_t place) {
        const uint32_t text = frame.Address(place);
        Store16(text, 0);
        return text;
    };
    // Copies at most as many letters as fit, and the 0 behind them. Out: how many
    const auto CopyText = [&](uint32_t from, uint32_t letters) {
        const int32_t count = room > int32_t(letters) ? int32_t(letters) : room;
        for (int32_t i = 0; i <= count; ++i)
        {
            const uint32_t letter = Load16(from + uint32_t(i) * 2);
            Store16(out + uint32_t(i) * 2, letter);
            if (letter == 0)
                break;
        }
        return uint32_t(count);
    };
    const auto Finish = [&](uint32_t text) { return CopyText(text, Call(ctx, base, ustrlen, text)); };
    // Writes a text or a number with printf, which says how many letters it was, or less than 0 if it didn't fit
    const auto Print = [&](uint32_t format, uint32_t value) {
        const int32_t written = int32_t(Call(ctx, base, usprintf_s, out, uint32_t(room), format, value));
        return uint32_t(written < 0 ? room : written);
    };
    const auto Player = [&] { return Load32(TlsSlot(ctx, kPlayers) + 68) + (reader & 0xFFFF) * kPlayerSize; };
    // Two events belong to a team even if it isn't known which
    const auto MayHaveNoTeam = [&] { return Load32(values) == 0 && (Load32(values + 4) == 46 || Load32(values + 4) == 24); };

    // Who did it, and to whom it was done: a player or a whole team
    if (Is(kCausePlayer) && values != 0 && Load32(values + 16) != kNone)
    {
        const uint32_t text = Begin(2624);
        Call(ctx, base, player_copy_name, Load32(values + 16), text);
        return Finish(text);
    }
    if (Is(kEffectPlayer) && values != 0 && Load32(values + 24) != kNone)
    {
        const uint32_t text = Begin(1088);
        Call(ctx, base, player_copy_name, Load32(values + 24), text);
        return Finish(text);
    }
    if (Is(kCauseTeam) && values != 0)
    {
        if (!MayHaveNoTeam() && Load32(values + 20) == kNone)
            return 0;
        const uint32_t text = Begin(2112);
        Call(ctx, base, engine_get_general_text, Load32(values + 20), text);
        return Finish(text);
    }
    if (Is(kEffectTeam) && values != 0)
    {
        if (!MayHaveNoTeam() && Load32(values + 28) == kNone)
            return 0;
        const uint32_t text = Begin(576);
        Call(ctx, base, engine_get_general_text, Load32(values + 28), text);
        return Finish(text);
    }
    // Who leads now
    if (Is(kWinningTeam))
    {
        const uint32_t text = Begin(1600), leader = Call(ctx, base, teams_find_leader);
        Call(ctx, base, engine_get_general_text, leader == kTeams ? 0 : leader, text);
        return Finish(text);
    }
    if (Is(kWinningPlayer))
    {
        const uint32_t text = Begin(64), leader = Call(ctx, base, players_find_leader);
        Call(ctx, base, player_copy_name, leader, text);
        return Finish(text);
    }
    // The rounds begin with 0 for the game, and with 1 for players
    if (Is(kCurrentRound))
    {
        const uint32_t text = Begin(3136), round = Call(ctx, base, game_engine_get_round_index);
        Call(ctx, base, wide_text_print_256, text, kAsNumber, round + 1);
        return Print(kAsText, text);
    }
    if (Is(kTotalRounds))
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        if (Load32(game + 16) != kMultiplayer)
            return 0;
        const uint32_t text = Begin(5696);
        Call(ctx, base, wide_text_print_256, text, kAsNumber, uint32_t(Load8(game + 830)));
        return Print(kAsText, text);
    }
    // The points
    if (Is(kCauseTeamScore) && values != 0 && Load32(values + 20) != kNone)
    {
        const uint32_t text = Begin(4672);
        Call(ctx, base, engine_get_result_text, Call(ctx, base, team_get_points, Load32(values + 20)), text);
        return Print(kAsText, text);
    }
    if (Is(kOpponentScore) && True(Call(ctx, base, engine_has_teams)) && values != 0)
    {
        // The best of all other teams
        const uint32_t text = Begin(3648), bestAt = frame.Address(48), pointsAt = frame.Address(52);
        int32_t best = INT32_MIN;
        Store32(bestAt, uint32_t(best));
        for (uint32_t team = 0; team < kTeams; ++team)
        {
            if (!True(Call(ctx, base, team_is_active, team)) || team == Load32(values + 20))
                continue;
            const int32_t points = int32_t(Call(ctx, base, team_get_points, team));
            Store32(pointsAt, uint32_t(points));
            best = std::max(best, points);
            Store32(bestAt, uint32_t(best));
        }
        Call(ctx, base, engine_get_result_text, uint32_t(best), text);
        return Print(kAsText, text);
    }
    if (Is(kLocalPlayerScore))
    {
        if (reader == kNone)
            return 0;
        const uint32_t text = Begin(4160);
        Call(ctx, base, engine_get_result_text, Call(ctx, base, player_get_score_for_limit, reader), text);
        return Print(kAsText, text);
    }
    if (Is(kLocalTeamScore) && True(Call(ctx, base, engine_has_teams)))
    {
        if (reader == kNone || Load32(Player() + 312) == kNone)
            return 0;
        const uint32_t text = Begin(5184);
        Call(ctx, base, engine_get_result_text, Call(ctx, base, team_get_points, Load32(Player() + 312)), text);
        return Print(kAsText, text);
    }
    if (Is(kScoreToWin))
    {
        const uint32_t text = Begin(6208);
        Call(ctx, base, engine_get_result_text, Call(ctx, base, game_engine_get_points_to_win), text);
        return Print(kAsText, text);
    }
    if (Is(kSpawnTime))
        return reader == kNone ? 0 : Print(kAsNumber, Load32(Player() + 644));
    if (Is(kLivesRemaining))
        return reader == kNone ? 0 : Print(kAsNumber, uint32_t(Short(Player() + 710)));
    if (Is(kSwitchSideTime))
        return Print(kAsNumber, uint32_t(Short(TlsSlot(ctx, tls::kGameEngineGlobals) + 63884)));

    // Each kind of game knows more names. If this isn't one of them, it is no name: it stays as it is
    if (const uint32_t engine = Call(ctx, base, multiplayer_engine_get); engine != 0)
        if (const uint32_t written = CallMethod(ctx, base, engine, kWriteOwnName, reader, name, length, values, out, uint32_t(room)); written != 0)
            return written;
    return CopyText(name, length);
})

// Makes the table that the graphics chip uses for the colors on the screen: for each of 256 steps of red, green and blue how bright it is really
// shown.
//   In:  r3 settings: {which curve: 0 a power, 1 four lines, 2 like a small number, +4 the power for the first one, +8 a factor, +12 what the player
//        has chosen, 0 to 4, +16 the brightest color (red, green, blue), +28 the darkest one}
//        r4 table: gets the table: 256 numbers of 2 bytes for red, then for green, then for blue
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82468988, screen_make_brightness_table, {
    constexpr uint32_t kCurves[] = { 0x824687D8, 0x82468830, 0x82468908 };  // functions
    constexpr uint32_t kMoreForChoice = 0x828C4860, kPowerForChoice = 0x8273056C, kMostWhole = 0x82000A80;  // the last: 65535
    constexpr uint32_t kSteps = 256, kColors = 3;
    const uint32_t settings = ctx.r3.u32, table = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t choice = uint32_t(std::clamp(int32_t(Load32(settings + 12)), 0, 4));
    const uint32_t which = Load32(settings), curve = which < 3 ? kCurves[which] : 0;
    Store32(settings + 12, choice);
    const double zero = Real(kZero), one = Real(kOne), mostWhole = Real(kMostWhole), more = Real(kMoreForChoice + choice * 4);
    const double power = Single(one / Single(Real(kPowerForChoice + choice * 4) * Real(settings + 8)));
    // Between which two values each color lies. The user's choice makes the darkest one brighter
    double darkest[kColors];
    double range[kColors];
    for (uint32_t i = 0; i < kColors; ++i)
    {
        darkest[i] = Single(Real(settings + 28 + i * 4) + more);
        range[i] = Single(Real(settings + 16 + i * 4) - darkest[i]);
    }
    for (uint32_t step = 0; step < kSteps; ++step)
    {
        // The curve of this kind of screen says how bright this step is, 0 to 1
        ctx.f1.f64 = Real(settings + 4);
        CallIndirect(ctx, base, curve, step, kSteps - 1);
        const double bright = ctx.f1.f64;
        double color[kColors];
        for (uint32_t i = 0; i < kColors; ++i)
        {
            // Put it between the two values of the color, and bend it by the user's choice
            const double value = Single(Single(bright * range[i]) + darkest[i]);
            ctx.f1.f64 = value > zero ? (value < one ? value : one) : zero;
            ctx.f2.f64 = power;
            Call(ctx, base, game_pow);
            color[i] = Single(ctx.f1.f64);
        }
        for (uint32_t i = 0; i < kColors; ++i)
        {
            // The chip wants whole numbers of 16 bits: first all of red, then green, then blue
            const int32_t whole = int32_t(ppc::Fctiwz(Single(color[i] * mostWhole)));
            Store32(frame.Address(i * 4), uint32_t(whole));
            Store16(table + (i * kSteps + step) * 2, uint32_t(std::clamp(whole, 0, 0xFFFF)));
        }
    }
    return ctx.r3.u32;
})
