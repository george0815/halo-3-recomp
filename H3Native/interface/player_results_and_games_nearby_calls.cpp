// More functions for the page with a player's results, and those for the page with the games that others nearby have open.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/list_columns.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(82198168, usnzappendf);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(823A0E00, network_get_local_address);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(823B23C8, session_remove_player);
H3_GAME_FUNCTION(823C05A8, network_player_is_muted_in_guide);
H3_GAME_FUNCTION(82402B40, nearby_game_get_by_index);
H3_GAME_FUNCTION(8246B3B8, found_game_can_be_joined);
H3_GAME_FUNCTION(8246B578, found_game_has_user);
H3_GAME_FUNCTION(8246B698, lobby_host_may_change);
H3_GAME_FUNCTION(8246B830, lobby_find_player_who_stays);
H3_GAME_FUNCTION(8246C010, lobby_player_is_here);
H3_GAME_FUNCTION(8246C2F8, session_has_player);
H3_GAME_FUNCTION(8246DB58, lobby_find_player);
H3_GAME_FUNCTION(82479260, version_is_known);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82483FA8, rank_get_text);
H3_GAME_FUNCTION(82484068, rank_get_grade_text);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(824A0B18, server_squads_get_next);
H3_GAME_FUNCTION(824A0BA0, server_squad_get_description);
H3_GAME_FUNCTION(824A16E8, data_list_get_shown_count);
H3_GAME_FUNCTION(824CCAD8, player_action_list_new);
H3_GAME_FUNCTION(824CCB70, player_action_list_set_player);
H3_GAME_FUNCTION(824CE990, player_results_page_show_player);
H3_GAME_FUNCTION(824CF410, player_results_page_show_medal);
H3_GAME_FUNCTION(824CFF28, player_has_actions);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258F740, game_wcsnicmp);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::menu_lists::AddColumns;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
}

// Gives how many games there are in the list of the games nearby (and the same for other lists with their number at that place).
//   In:  r3 list: the list {.., +372 how many}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824D0ED0, record_get_372_d0ed0, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 372);
})

// Keeps the page with a player up to date: which lines can be used, and what the help texts say.
//   In:  r3 page: the page {.., +64 its name, .., +216 the lit part, +220 (byte) 1 = the light is on the page itself, .., +6792 who looks
//        (8 bytes), +6800 at whom (8 bytes), +6808 the player's numbers, .., +7080 (byte) 1 = they are there}
//        r4 time: to r10: only handed on
//   Out: r3 = whether the page stays
// (name unconfirmed)
H3_REPLACE_INT(824CE4B8, player_results_page_update, {
    constexpr uint32_t kMute = 284, kUnmute = 285;  // names of lines
    const uint32_t page = ctx.r3.u32, time = ctx.r4.u32;
    const uint32_t self = page + 6792, other = page + 6800, numbers = page + 6808, areNumbersThere = page + 7080;
    GuestFrame frame(ctx, base, 352);
    const uint32_t account = frame.Address(0), lineNameAt = frame.Address(0), session = frame.Address(16);
    const auto FindPart = [&](uint32_t kind, uint32_t name) { return Call(ctx, base, widget_find_child, page, kind, name); };
    const auto SwitchText = [&](uint32_t name, uint32_t isOn) {
        if (const uint32_t text = FindPart(widgets::kText, name); text != 0)
            Call(ctx, base, widget_set_visible, text, isOn);
    };
    const auto Close = [&] { CallMethod(ctx, base, page, 192, 0u, 1u); };

    const uint32_t controller = Call(ctx, base, widget_get_first_controller, page);
    const uint32_t selfPlayer = Call(ctx, base, lobby_find_player, self), otherPlayer = Call(ctx, base, lobby_find_player, other);
    // Can one go on to the next player? Yes, if the page below has a list of players, or this one a list of medals of the last match
    const auto PageBelow = [&] { return Call(ctx, base, widget_find_own_screen, page); };
    const auto Players = [&] { return Call(ctx, base, widget_find_child, PageBelow(), widgets::kList, menu::kRoster); };
    const bool hasPlayers = PageBelow() != 0 && Players() != 0 && Call(ctx, base, list_widget_get_data, Players()) != 0;
    const bool canGoToNext = hasPlayers || (FindPart(widgets::kList, menu::kMedalsList) != 0 && Call(ctx, base, match_statistics_get) != 0);
    // Was the other player made silent in the console's own menu? The game can't change that
    const bool isMutedInGuide = selfPlayer != kNone && otherPlayer != kNone
        && True(Call(ctx, base, network_player_is_muted_in_guide, selfPlayer, otherPlayer));
    // The list with what one can do with this player
    const uint32_t actionList = FindPart(widgets::kList, menu::kPlayerSelect);
    const uint32_t actions = actionList != 0 ? Call(ctx, base, list_widget_get_data, actionList) : 0;

    // If somebody else uses this controller now, the page goes away; and also if nothing is known about the player
    Call(ctx, base, controller_get_account_number, kConsoleUsers + controller * 2512, account);
    if (CompareBytes(account, self, 8) != 0)
        Close();
    if (Load8(areNumbersThere) == 0)
        Close();
    // Nothing can be done with this player: light the medals instead
    if (Load32(page + 64) == menu::kCarnageReportPlayerDetails && Load8(areNumbersThere) != 0
        && !True(Call(ctx, base, player_has_actions, Call(ctx, base, widget_get_first_controller, page), self, other, numbers)))
    {
        uint32_t litList = 0;
        if (Load8(page + 220) == 0)
            if (const uint32_t litPart = Load32(page + 216); litPart != 0 && Load32(litPart + 8) == widgets::kLine)
                litList = Call(ctx, base, widget_find_own_list, litPart);
        if (const uint32_t medals = FindPart(widgets::kList, menu::kMedalsList); medals != 0 && litList != medals)
        {
            Call(ctx, base, list_go_to_data_line, page, medals, 0u, 0u, 0u);
            Call(ctx, base, player_results_page_show_medal, page, 0u);
        }
    }
    Call(ctx, base, player_results_page_show_player, page);
    // The time until the next match is seen only while it runs {5 the time after a match, .., +80 (byte) it runs}
    uint32_t isTimeRunning = 0;
    if (True(Call(ctx, base, life_cycle_is_matchmaking)))
    {
        Call(ctx, base, session_describe_state, session);
        Call(ctx, base, memory_copy, kSearchDescription, session, 248u);
        if (Load32(session) == 5)
            isTimeRunning = Load8(session + 80);
    }
    SwitchText(menu::kTimerNextMatch, isTimeRunning);
    SwitchText(menu::kNextPlayer, canGoToNext ? 1 : 0);
    // Then the lines "mute" and "unmute" can be seen, but don't do anything
    if (actionList != 0 && actions != 0)
        for (uint32_t line = Call(ctx, base, widget_find_child_by_type, actionList, widgets::kLine); line != 0;
             line = Call(ctx, base, widget_get_next_line, line, 1u))
        {
            Store32(lineNameAt, kNone);
            const uint32_t number = CallMethod(ctx, base, line, 20);
            if (!True(CallMethod(ctx, base, actions, 52, number, names::kName, lineNameAt)))
                continue;
            if (const uint32_t name = Load32(lineNameAt); name == kMute || name == kUnmute)
                Call(ctx, base, widget_set_alternative_look, line, isMutedInGuide ? 1u : 0u);
        }
    // The rest is done as for each page
    return Call(ctx, base, screen_update_and_check_user, page, time);
})

// Gives the page with a player the colors of the players on it: the one it is about, and the two rivals.
//   In:  r3 widget: the page {.., +6808 the player's numbers, .., +6841 the color, .., +7080 the numbers are there, .., +7088 whom the player has
//        killed most, .., +7096 by whom the player was killed most}
//        r4 only handed on
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CEB40, player_results_page_color, {
    const uint32_t widget = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t refreshed = Call(ctx, base, widget_refresh_inside, widget, second);
    // Nothing is known about the player
    if (Load8(widget + 7080) == 0)
        return refreshed;
    const uint32_t results = Call(ctx, base, match_statistics_get);
    // The player it is about: the picture behind, and the texts
    uint32_t leftover = results;
    const auto Color = [&](uint32_t kind, uint32_t name) {
        const uint32_t color = Signed8(Load8(widget + 6841)), part = Call(ctx, base, widget_find_child, widget, kind, name);
        leftover = Call(ctx, base, widget_color_apply, part, color, 0u);
    };
    Color(widgets::kPicture, menu::kBaseColor);
    Color(widgets::kText, names::kName);
    Color(widgets::kText, menu::kServiceTag);
    Color(widgets::kText, menu::kPlayerRank);
    Color(widgets::kText, menu::kPlayerGrade);
    // The rivals are known only right after a match
    if (results == 0)
        return leftover;
    const uint32_t victimPicture = Call(ctx, base, widget_find_child, widget, widgets::kPicture, menu::kKilledImage);
    const uint32_t killerPicture = Call(ctx, base, widget_find_child, widget, widgets::kPicture, menu::kKilledByImage);
    const uint32_t victimSign = Call(ctx, base, widget_find_child, widget, widgets::kPicture, menu::kKilledEmblem);
    const uint32_t killerSign = Call(ctx, base, widget_find_child, widget, widgets::kPicture, menu::kKilledByEmblem);
    leftover = killerSign;
    // 304 bytes for each player {.., +49 (byte) the color, .., +216 the name}, which begin at +1072 in the results
    const auto ColorRival = [&](uint32_t picture, uint32_t sign, uint32_t player) {
        if (picture == 0 || player == kNone)
            return;
        const uint32_t colorAt = results + 1072 + player * 304 + 49;
        leftover = Call(ctx, base, widget_color_apply, picture, Signed8(Load8(colorAt)), 0u);
        if (sign != 0)
            leftover = Call(ctx, base, widget_color_apply, sign, Signed8(Load8(colorAt)), 0u);
    };
    // The one whom the player has killed most, and the one by whom the player was killed most
    ColorRival(victimPicture, victimSign, Load32(widget + 7088));
    ColorRival(killerPicture, killerSign, Load32(widget + 7096));
    return leftover;
})

// Shows one of the medals: goes to it in the list, and shows its picture, name and description.
//   In:  r3 screen: the page
//        r4 medal: which line, or -1 = none
//   Out: r3 = 1 if it goes to one
// (name unconfirmed)
H3_REPLACE_INT(824CF410, player_results_page_show_medal, {
    const uint32_t screen = ctx.r3.u32, medal = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t medalList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kMedalsList);
    uint32_t isWanted = 0;
    if (medalList != 0)
    {
        // The three parts that say more about the lit medal
        const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, names::kMedalImage);
        const uint32_t nameText = Call(ctx, base, widget_find_child, screen, widgets::kText, names::kMedalName);
        const uint32_t descriptionText = Call(ctx, base, widget_find_child, screen, widgets::kText, names::kMedalDescription);
        uint32_t isShown = 0;
        // Only with a medal; otherwise they are hidden
        if (int16_t(medal) != -1)
        {
            Call(ctx, base, list_go_to_data_line, screen, medalList, Signed16(medal), 0u, 0u);
            isShown = 1;
            isWanted = 1;
        }
        // They are seen only while a medal is lit
        if (picture != 0)
            Call(ctx, base, widget_set_visible, picture, isShown);
        if (nameText != 0)
            Call(ctx, base, widget_set_visible, nameText, isShown);
        if (descriptionText != 0)
            Call(ctx, base, widget_set_visible, descriptionText, isShown);
    }
    return isWanted;
})

// The answer to the question whether to remove the player from the lobby.
//   In:  r3 screen: the page {.., +6800 the player}
//        r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824CFCA0, player_results_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t question = Load32(answer + 28);
    const bool isYes = Load32(answer + 24) == 0;
    // A file can only be saved on a memory unit or a hard disk that somebody is signed in for
    if (question == questions::kNeedToSelectStorageDeviceToSave)
    {
        if (isYes)
            Call(ctx, base, user_begin_sign_in_check, Load32(answer + 16));
        return 1;
    }
    if (question != questions::kConfirmBootFromSquad || !isYes)
        return 0;
    // Only the one who leads the lobby can do it, and not to a player of the same console. The player may also have left while the question was open
    if (True(Call(ctx, base, network_session_is_host)))
    {
        const uint32_t player = Call(ctx, base, lobby_find_player_who_stays, screen + 6800);
        if (player != kNone && !True(Call(ctx, base, lobby_player_is_here, player)))
        {
            // Everything is asked once more right before the player is removed, because much can have changed meanwhile
            const bool isRemoved = True(Call(ctx, base, lobby_host_may_change)) && True(Call(ctx, base, session_has_player, player))
                && !True(Call(ctx, base, lobby_player_is_here, player)) && True(Call(ctx, base, session_remove_player, player));
            if (!isRemoved)
                Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
        }
    }
    CallMethod(ctx, base, screen, 192, 0u, 1u);
    return 1;
})

// Tells whether there is anything to do with a player.
//   In:  r3 controller: the user
//        r4 self: who looks, 8 bytes
//        r5 other: at whom, 8 bytes
//        r6 numbers: the player's numbers
//   Out: r3 = 1 if there is
// (name unconfirmed)
H3_REPLACE_INT(824CFF28, player_has_actions, {
    const uint32_t controller = ctx.r3.u32, self = ctx.r4.u32, other = ctx.r5.u32, numbers = ctx.r6.u32;
    GuestFrame frame(ctx, base, 640);
    // Make the same list that the page would show, only to count its lines
    Call(ctx, base, player_action_list_new, frame.Address(0), controller, self);
    Store32(frame.Address(4), kNone);
    Call(ctx, base, player_action_list_set_player, frame.Address(0), other, numbers);
    const uint32_t shownCount = Call(ctx, base, data_list_get_shown_count, frame.Address(0));
    if (int32_t(shownCount) > 0)
        return 1;
    return 0;
})

// Finds a player in the results of a game.
//   In:  r3 results: the results {.., +1072 304 bytes for each player}
//        r4 the player, 8 bytes
//   Out: r3 = the player's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(824CFF88, results_find_player, {
    const uint32_t results = ctx.r3.u32, player = ctx.r4.u32;
    uint32_t playerNow = 0;
    uint32_t index = 0;
    // 304 bytes for each of the 16 places {(byte) 1 = there is a player, .., +2 the player's own number, 8 bytes}
    do
    {
        const uint32_t offset = index * 304;
        const uint32_t entryAt = offset + results;
        if (Load8(entryAt + 1072) != 0)
        {
            const uint32_t difference = CompareBytes(player, entryAt + 1074, 8);
            // It is this one
            if (difference == 0)
                return playerNow;
        }
        const uint32_t nextIndex = index + 1;
        playerNow = Signed16(nextIndex);
        index = Signed16(nextIndex);
    } while (int32_t(playerNow) < 16);
    return kNone;
})

// Writes the player's name.
//   In:  r3 screen: the page {.., +6808 the player's numbers, .., +7080 they are there}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824D0010, player_results_page_fill_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (screen == 0)
        return 0;
    // The numbers count only when they are there
    if (Load8(screen + 7080) == 0)
        return 0;
    Store16(frame.Address(0), 0);
    // The name stands at +200 of the numbers
    Call(ctx, base, wide_string_copy_256, frame.Address(0), screen + 7008);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the player's rank.
//   In:  r3 screen: the page {.., +6808 the player's numbers, .., +7080 they are there}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824D00A0, player_results_page_fill_rank, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    // The numbers count only when they are there {.., +248 the rank, +252 the grade}
    const uint32_t numbers = screen == 0 || Load8(screen + 7080) == 0 ? 0 : screen + 6808;
    Store16(frame.Address(0), 0);
    uint32_t rank = 0;
    uint32_t grade = 0;
    if (numbers != 0)
    {
        rank = Load32(numbers + 248);
        grade = Load32(numbers + 252);
    }
    const uint32_t hasText = Call(ctx, base, rank_get_text, rank, grade, frame.Address(0));
    // At most 1,024 letters
    if (!True(hasText))
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the player's grade in the rank.
//   In:  r3 screen: the page {.., +6808 the player's numbers, .., +7080 they are there}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(824D0138, player_results_page_fill_grade, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    // The numbers count only when they are there {.., +248 the rank, +252 the grade}
    const uint32_t numbers = screen == 0 || Load8(screen + 7080) == 0 ? 0 : screen + 6808;
    Store16(frame.Address(0), 0);
    uint32_t rank = 0;
    uint32_t grade = 0;
    if (numbers != 0)
    {
        rank = Load32(numbers + 248);
        grade = Load32(numbers + 252);
    }
    // The long form of the grade; it may be empty, because the lowest grade of a rank has no text
    const uint32_t hasText = Call(ctx, base, rank_get_grade_text, rank, grade, 0u, 1u, frame.Address(0));
    if (!True(hasText))
        return 0;
    const uint32_t mostLetters = size > 1024 ? 1024 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<xp-value/>": the player's experience.
//   In:  r3 screen: the page {.., +6808 the player's numbers, .., +7080 they are there}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D01D8, player_results_page_fill_experience, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // The numbers count only when they are there.
    const uint32_t numbers = screen != 0 && Load8(screen + 7080) != 0 ? screen + 6808 : 0;
    const int32_t found = numbers != 0 ? int32_t(Load32(numbers + 244)) : 0;
    const uint32_t number = uint32_t(std::max(found, 0));
    // (Without numbers it is 0)
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, number);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<skill-value/>": the player's skill in the playlist.
//   In:  r3 screen: the page {.., +6808 the player's numbers, .., +7080 they are there}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D0278, player_results_page_fill_skill, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // The numbers count only when they are there.
    const uint32_t numbers = screen != 0 && Load8(screen + 7080) != 0 ? screen + 6808 : 0;
    const uint32_t number = numbers != 0 ? Load32(numbers + 124) : 0;
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, number);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<ranked-value/>": how many ranked matches the player has played.
//   In:  r3 screen: the page {.., +6808 the player's numbers, .., +7080 they are there}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D0310, player_results_page_fill_ranked, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // The numbers count only when they are there.
    const uint32_t numbers = screen != 0 && Load8(screen + 7080) != 0 ? screen + 6808 : 0;
    const uint32_t number = numbers != 0 && Load8(numbers + 128) != 0 ? Load32(numbers + 136) : 0;
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, number);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<social-value/>": how many social matches the player has played.
//   In:  r3 screen: the page {.., +6808 the player's numbers, .., +7080 they are there}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D03B0, player_results_page_fill_social, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // The numbers count only when they are there.
    const uint32_t numbers = screen != 0 && Load8(screen + 7080) != 0 ? screen + 6808 : 0;
    const uint32_t number = numbers != 0 && Load8(numbers + 128) != 0 ? Load32(numbers + 148) : 0;
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, number);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the text "<custom-value/>": how many matches with own rules the player has played.
//   In:  r3 screen: the page {.., +6808 the player's numbers, .., +7080 they are there}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D0450, player_results_page_fill_custom, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // The numbers count only when they are there.
    const uint32_t numbers = screen != 0 && Load8(screen + 7080) != 0 ? screen + 6808 : 0;
    const uint32_t number = numbers != 0 && Load8(numbers + 128) != 0 ? Load32(numbers + 156) : 0;
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, number);
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the name of the one whom the player has killed most.
//   In:  r3 screen: the page {.., +7088 who that is}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D0B90, player_results_page_fill_most_killed_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // The statistics of the last match can only be read when they are complete
    const uint32_t isThere = Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0 ? 0u : 1u;
    const uint32_t results = True(isThere) && Load8(kStatisticsAreValid) != 0 ? kMatchStatistics : 0;
    Store16(frame.Address(0), 0);
    if (results != 0)
    {
        const uint32_t victim = Load32(screen + 7088);
        // 304 bytes for each of the 16 players; the name stands at +1288 of the first one
        if (int32_t(victim) >= 0 && int32_t(victim) < 16)
            Call(ctx, base, wide_string_copy_256, frame.Address(0), victim * 304 + results + 1288);
    }
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes how often the player has killed that one.
//   In:  r3 screen: the page {.., +7092 how often}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D0C68, player_results_page_fill_most_killed_count, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // (The same number twice: the original leaves the second one where the text doesn't use it)
    const uint32_t signedCount = SignedShort(screen + 7092);
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, signedCount);
    // At most 256 letters
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes the name of the one by whom the player was killed most.
//   In:  r3 screen: the page {.., +7096 who that is}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D0CE0, player_results_page_fill_most_killed_by_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // The statistics of the last match can only be read when they are complete
    const uint32_t isThere = Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0 ? 0u : 1u;
    const uint32_t results = True(isThere) && Load8(kStatisticsAreValid) != 0 ? kMatchStatistics : 0;
    Store16(frame.Address(0), 0);
    if (results != 0)
    {
        const uint32_t killer = Load32(screen + 7096);
        // 304 bytes for each of the 16 players; the name stands at +1288 of the first one
        if (int32_t(killer) >= 0 && int32_t(killer) < 16)
            Call(ctx, base, wide_string_copy_256, frame.Address(0), killer * 304 + results + 1288);
    }
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Writes how often that one has killed the player.
//   In:  r3 screen: the page {.., +7100 how often}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D0DB8, player_results_page_fill_most_killed_by_count, {
    constexpr uint32_t kCountFormat = 0x82054908;
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // (The same number twice: the original leaves the second one where the text doesn't use it)
    const uint32_t signedCount = SignedShort(screen + 7100);
    Store16(frame.Address(0), 0);
    Call(ctx, base, usnzappendf, frame.Address(0), kCountFormat, signedCount);
    // At most 256 letters
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(0), mostLetters);
    return 1;
})

// Tells which columns the list of the open games nearby has: fourteen of them.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D0ED8, nearby_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    // First the numbers: open places and players, each for all and only for friends, players and places in all, how good the connection is, and
    // whether one can join
    AddColumns(columns, countAt, {menu::kOpenPublicSlotCount, menu::kOpenPrivateSlotCount, menu::kCurrentPublicPlayerCount,
        menu::kCurrentPrivatePlayerCount, menu::kCurrentPlayerCount, menu::kMaximumPlayerCount, menu::kConnectivityRating, names::kEnabled});
    // And the texts: what is played, who leads it, the kind of match, the map, the players, who may join
    AddColumns(columns, countAt, {menu::kGameMode, names::kName, menu::kGame, names::kMap, menu::kPlayers, menu::kPrivacy});
    return menu::kConnectivityRating;  // a leftover
})

namespace
{
    // Which one comes first in a list that has the larger numbers at the top? -1 the first, 1 the second, 0 they are the same
    uint32_t LargerFirst(uint32_t first, uint32_t second)
    {
        return int32_t(first) > int32_t(second) ? kNone : int32_t(first) < int32_t(second) ? 1 : 0;
    }

    // What all ways of sorting the games nearby have in common: those of the same version as this one come first, and only then their numbers count
    //   first, second: the places with the numbers of the two games. compare: compares the descriptions of the two
    template <typename Compare> uint32_t CompareGamesNearby(PPCContext& ctx, uint8_t* base, uint32_t first, uint32_t second, Compare compare)
    {
        if (first == 0 || second == 0 || first == second)
            return 0;
        const uint32_t game1 = Call(ctx, base, server_squad_get_description, Load32(first)),
                       game2 = Call(ctx, base, server_squad_get_description, Load32(second));
        // Can this version of the game play with it {.., +4 what kind of version, +8 the version, +12 the oldest one that fits}?
        const auto Fits = [&](uint32_t game) {
            return game != 0 && True(Call(ctx, base, version_is_known, Load32(game + 4), Load32(game + 8), Load32(game + 12)));
        };
        const bool firstFits = Fits(game1), secondFits = Fits(game2);
        if (firstFits != secondFits)
            return firstFits ? kNone : 1;
        return game1 != 0 && game2 != 0 ? compare(game1, game2) : 0;
    }

}

// Compares two open games nearby, for sorting them by the name of the one who leads them, and for the same name by what goes on there. Those of the
// same version as this one come first.
//   In:  r3 first: the place with the one's number
//        r4 second: the place with the other's number
//   Out: r3 = -1 if the first one comes first, 1 if the second one does, 0 if both are the same
// (name unconfirmed)
H3_REPLACE_INT(824D1068, nearby_compare_by_name, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    return CompareGamesNearby(ctx, base, first, second, [&](uint32_t game1, uint32_t game2) {
        // +36 is the name, of which the first 32 letters count, large and small ones alike. +174 is what goes on there
        const uint32_t nameOrder = Call(ctx, base, game_wcsnicmp, game1 + 36, game2 + 36, 32u);
        return nameOrder != 0 ? nameOrder : LargerFirst(SignedShort(game1 + 174), SignedShort(game2 + 174));
    });
})

// Compares two open games nearby, for sorting them by what goes on there (a campaign, a match, a film), then by the kind of match. Those of the same
// version as this one come first.
//   In:  r3 first: the place with the one's number
//        r4 second: the place with the other's number
//   Out: r3 = -1 if the first one comes first, 1 if the second one does, 0 if both are the same
// (name unconfirmed)
H3_REPLACE_INT(824D11B0, nearby_compare_by_activity, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return CompareGamesNearby(ctx, base, first, second, [](uint32_t game1, uint32_t game2) {
        // +174 is what goes on there, +196 the kind of match (1 capture the flag, 2 slayer, ..)
        const uint32_t order = LargerFirst(SignedShort(game1 + 174), SignedShort(game2 + 174));
        return order != 0 ? order : LargerFirst(Load32(game1 + 196), Load32(game2 + 196));
    });
})

// Compares two open games nearby, for sorting them by the kind of match, then by the level. Those of the same version as this one come first.
//   In:  r3 first: the place with the one's number
//        r4 second: the place with the other's number
//   Out: r3 = -1 if the first one comes first, 1 if the second one does, 0 if both are the same
// (name unconfirmed)
H3_REPLACE_INT(824D12E8, nearby_compare_by_kind_of_match, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return CompareGamesNearby(ctx, base, first, second, [](uint32_t game1, uint32_t game2) {
        // +196 is the kind of match (1 capture the flag, 2 slayer, ..), +240 the number of the level
        const uint32_t order = LargerFirst(Load32(game1 + 196), Load32(game2 + 196));
        return order != 0 ? order : LargerFirst(Load32(game1 + 240), Load32(game2 + 240));
    });
})

// Compares two open games nearby, for sorting them by the level, then by the kind of match. Those of the same version as this one come first.
//   In:  r3 first: the place with the one's number
//        r4 second: the place with the other's number
//   Out: r3 = -1 if the first one comes first, 1 if the second one does, 0 if both are the same
// (name unconfirmed)
H3_REPLACE_INT(824D1418, nearby_compare_by_level, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return CompareGamesNearby(ctx, base, first, second, [](uint32_t game1, uint32_t game2) {
        // +240 is the number of the level, +196 the kind of match (1 capture the flag, 2 slayer, ..)
        const uint32_t order = LargerFirst(Load32(game1 + 240), Load32(game2 + 240));
        return order != 0 ? order : LargerFirst(Load32(game1 + 196), Load32(game2 + 196));
    });
})

// Compares two open games nearby, for sorting them by how many players there are. Those of the same version as this one come first.
//   In:  r3 first: the place with the one's number
//        r4 second: the place with the other's number
//   Out: r3 = -1 if the first one comes first, 1 if the second one does, 0 if both are the same
// (name unconfirmed)
H3_REPLACE_INT(824D1548, nearby_compare_by_player_count, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (first == 0 || second == 0 || first == second)
        return 0;
    const uint32_t game1 = Call(ctx, base, server_squad_get_description, Load32(first));
    const uint32_t game2 = Call(ctx, base, server_squad_get_description, Load32(second));
    // Can this version of the game play with it {.., +4 what kind of version, +8 the version, +12 the oldest one that fits, .., +316 (2 bytes) how
    // many
    // players there are}? A game of another version comes after those that fit
    const auto Fits = [&](uint32_t game) {
        return game != 0 && True(Call(ctx, base, version_is_known, Load32(game + 4), Load32(game + 8), Load32(game + 12)));
    };
    const bool firstFits = Fits(game1), secondFits = Fits(game2);
    if (firstFits != secondFits)
        return firstFits ? kNone : 1;
    if (game1 == 0 || game2 == 0)
        return 0;
    // Otherwise the one with more players comes first
    const int32_t players1 = Short(game1 + 316), players2 = Short(game2 + 316);
    return players1 > players2 ? kNone : players1 < players2 ? 1 : 0;
})

// Fills the list with the games that others nearby have open, up to 25, and sorts it. Those of this console, and those that can't be
// shown, are left out.
//   In:  r3 list: the list {.., +268 the games' numbers, 25 at most, .., +368 how to sort: 1 by what goes on there, 2 by the kind of match, 3 by
//        the level, 4 and 5 by the number of players, all others by name, +372 how many}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824D1670, nearby_list_fill, {
    const uint32_t list = ctx.r3.u32;
    // The addresses of the functions above, one for each way to sort
    constexpr uint32_t kCompareByName = 0x824D1068, kCompareByActivity = 0x824D11B0, kCompareByKindOfMatch = 0x824D12E8;
    constexpr uint32_t kCompareByLevel = 0x824D1418, kCompareByPlayers = 0x824D1548;
    constexpr uint32_t kMostGames = 25;
    GuestFrame frame(ctx, base, 96);
    Store32(list + 372, 0);
    // The first game that there is, if the search for games nearby is running at all
    uint32_t number = kNone, left = list;
    if (Load8(kNearbyIsReady) != 0)
    {
        const uint32_t knownGames = Load32(kNearbyCount);
        for (uint32_t i = 0; int32_t(i) < int32_t(knownGames) && number == kNone; ++i)
        {
            left = Call(ctx, base, nearby_game_get_by_index, i);
            if (left != 0)
                number = i;
        }
    }
    // Take over one game after the other
    for (; number != kNone; left = number = Call(ctx, base, server_squads_get_next, number))
    {
        if (Load32(list + 372) >= kMostGames || Load8(kNearbyIsReady) == 0 || Call(ctx, base, nearby_game_get_by_index, number) == 0)
            continue;
        const uint32_t description = Call(ctx, base, server_squad_get_description, number), game = Call(ctx, base, nearby_game_get_by_index, number);
        // Is it this console's own? (+110 is the address of the console that leads it)
        const bool hasAddress = True(Call(ctx, base, network_get_local_address, frame.Address(0)));
        const uint32_t leader = Call(ctx, base, server_squad_get_description, number);
        const bool isOurOwn = hasAddress && leader != 0 && True(Call(ctx, base, network_addresses_are_same_console, leader + 110, frame.Address(0)));
        // A game that a user of this console is in already is left out, too
        bool hasOwnUser = false;
        if (description != 0)
        {
            Call(ctx, base, found_game_can_be_joined, description);
            hasOwnUser = True(Call(ctx, base, found_game_has_user, description));
        }
        // +8 (byte): its console has answered
        if (game == 0 || Load8(game + 8) == 0 || isOurOwn || hasOwnUser)
            continue;
        Store32(list + 268 + Load32(list + 372) * 4, number);
        Store32(list + 372, Load32(list + 372) + 1);
    }
    const uint32_t count = Load32(list + 372);
    if (int32_t(count) <= 0)
        return left;
    // Put them in the order that the user has chosen
    uint32_t compare = kCompareByName;
    switch (Load32(list + 368))
    {
    case 1:
        compare = kCompareByActivity;
        break;
    case 2:
        compare = kCompareByKindOfMatch;
        break;
    case 3:
        compare = kCompareByLevel;
        break;
    case 4:
    case 5:
        compare = kCompareByPlayers;
        break;
    }
    return Call(ctx, base, crt_sort, list + 268, count, 4u, compare);
})

// Gives the number of an open game.
//   In:  r3 list: the list {.., +268 the games' numbers, .., +372 how many}
//        r4 line: which line
//        r5 to: where to put it
//        r6 size: how many bytes fit; it must be 4
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D1900, nearby_list_get_data, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, to = ctx.r5.u32, size = ctx.r6.u32;
    // Only for a line that exists, and only with the right size
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 372)) || size != 4)
        return 0;
    // The numbers begin with the word 67 (at +268). They are copied byte by byte, because the place may have any address
    const uint32_t wordOfNumber = line + 67;
    const uint32_t offset = wordOfNumber << 2;
    const uint32_t numberPlace = offset + list;
    Store8(to, Load8(numberPlace));
    Store8(to + 1, Load8(numberPlace + 1));
    Store8(to + 2, Load8(numberPlace + 2));
    Store8(to + 3, Load8(numberPlace + 3));
    return 1;
})

// Looks up a number of an open game: how many players, how many fit, whether one can join.
//   In:  r3 list: the list {.., +268 the games' numbers, .., +372 how many}
//        r4 line: which line
//        r5 column: which column: the open and the taken places (each for friends and for all), the players, the places in all, the connection
//        (always 0), whether one can join
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D1960, nearby_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 372)))
        return 0;
    // The description of the game in this line.
    const uint32_t game = Call(ctx, base, server_squad_get_description, Load32(((line + 67) << 2) + list));
    // Which column? The original looks for its name like in an ordered list. A game that is gone gives 0
    if (int32_t(column) > int32_t(menu::kCurrentPrivatePlayerCount))
    {
        if (column == menu::kCurrentPlayerCount)
        {
            const uint32_t players = game != 0 ? SignedShort(game + 316) : 0;
            Store32(numberAt, players);
            return 1;
        }
        if (column == menu::kMaximumPlayerCount)
        {
            // (The free places only: +162 for all and +164 for friends)
            const uint32_t placesInAll = game != 0 ? SignedShort(game + 164) + SignedShort(game + 162) : 0;
            Store32(numberAt, placesInAll);
            return 1;
        }
        // How good the connection is isn't known here
        if (column == menu::kConnectivityRating)
        {
            Store32(numberAt, 0);
            return 1;
        }
    }
    else
    {
        if (column == menu::kCurrentPrivatePlayerCount)
        {
            const uint32_t privatePlayers = game != 0 ? SignedShort(game + 168) : 0;
            Store32(numberAt, privatePlayers);
            return 1;
        }
        if (int32_t(column) > int32_t(menu::kOpenPrivateSlotCount))
        {
            if (column == menu::kCurrentPublicPlayerCount)
            {
                const uint32_t publicPlayers = game != 0 ? SignedShort(game + 166) : 0;
                Store32(numberAt, publicPlayers);
                return 1;
            }
        }
        else
        {
            if (column == menu::kOpenPrivateSlotCount)
            {
                const uint32_t openPrivate = game != 0 ? SignedShort(game + 164) : 0;
                Store32(numberAt, openPrivate);
                return 1;
            }
            if (column == names::kEnabled)
            {
                // Can it be joined with this version?
                uint32_t canJoin = 0;
                if (game != 0)
                {
                    // Only a game of the same version can be joined {.., +4 what kind of version, +8 the version, +12 the oldest one that fits}
                    const uint32_t isKnown = Call(ctx, base, version_is_known, Load32(game + 4), Load32(game + 8), Load32(game + 12));
                    canJoin = uint32_t(uint8_t(isKnown));
                }
                Store32(numberAt, canJoin);
                return 1;
            }
            if (column == menu::kOpenPublicSlotCount)
            {
                const uint32_t openPublic = game != 0 ? SignedShort(game + 162) : 0;
                Store32(numberAt, openPublic);
                return 1;
            }
        }
    }
    return 0;
})

// Gives the name of the text that says what is played in an open game.
//   In:  r3 list: the list {.., +268 the games' numbers, .., +372 how many}
//        r4 line: which line
//        r5 column: which column; only "game-mode"
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824D1AD0, nearby_list_get_kind_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 372)))
        return 0;
    const uint32_t game = Call(ctx, base, server_squad_get_description, Load32(((line + 67) << 2) + list));
    if (column != menu::kGameMode || game == 0)
        return 0;
    // 249 is "unknown"
    Store32(nameAt, 249);
    const uint32_t lobbyKind = SignedShort(game + 170);
    // The kind of its lobby
    if (lobbyKind <= 4)
    {
        if (lobbyKind == 0)
        {
            Store32(nameAt, menu::kCampaign);
            return 1;
        }
        // One text for each kind.
        if (lobbyKind != 1)
        {
            if (lobbyKind != 2)
            {
                if (lobbyKind == 3)
                {
                    Store32(nameAt, menu::kMapeditor);
                    return 1;
                }
                Store32(nameAt, menu::kTheater);
                return 1;
            }
            if (Load32(game + 232) != kNone)
            {
                Store32(nameAt, menu::kCampaign);
                return 1;
            }
            const uint32_t map = Load32(game + 196);
            if (int32_t(map) >= 1 && int32_t(map) <= 10)
                Store32(nameAt, menu::kCustomGame);
            return 1;
        }
    }
    else
    {
        // What it plays just now
        const uint32_t gameKind = SignedShort(game + 174);
        if (gameKind == 1)
        {
            if (Load32(game + 232) != kNone)
            {
                Store32(nameAt, menu::kCampaign);
                return 1;
            }
            const uint32_t map2 = Load32(game + 196);
            if (int32_t(map2) >= 1 && int32_t(map2) <= 10)
                Store32(nameAt, menu::kCustomGame);
            return 1;
        }
        // One text for each kind.
        if (gameKind != 2)
        {
            if (gameKind != 3)
            {
                Store32(nameAt, 0);
                return 1;
            }
            Store32(nameAt, menu::kFilm);
            return 1;
        }
    }
    Store32(nameAt, menu::kMatchmaking);
    return 1;
})
