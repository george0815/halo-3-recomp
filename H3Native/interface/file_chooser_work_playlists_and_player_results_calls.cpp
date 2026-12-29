// Functions for menus: what the window for choosing files does, the texts about a list of games, and the page with a player's results
// after a match.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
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

H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(82093358, level_of_eight_to_five);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821BEC80, language_get_short_name);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7E70, stored_file_delete_begin);
H3_GAME_FUNCTION(821E7F08, stored_file_rename_begin);
H3_GAME_FUNCTION(821E9240, stored_kind_get_group);
H3_GAME_FUNCTION(821E99A0, stored_head_make_short);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(8239E008, user_show_page_about_player);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823B21E0, session_give_lead_to_player);
H3_GAME_FUNCTION(823C0408, network_player_set_mute);
H3_GAME_FUNCTION(823C05A8, network_player_is_muted_in_guide);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(82411088, player_card_fill);
H3_GAME_FUNCTION(8246B830, lobby_find_player_who_stays);
H3_GAME_FUNCTION(8246BC58, lobby_find_player_of_user);
H3_GAME_FUNCTION(8246C010, lobby_player_is_here);
H3_GAME_FUNCTION(8246C2F8, session_has_player);
H3_GAME_FUNCTION(8246C928, squad_player_get);
H3_GAME_FUNCTION(8246DB58, lobby_find_player);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82486A48, screen_set_text_of_part);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82492460, picture_widget_load_from_memory);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(82498EF0, service_record_open);
H3_GAME_FUNCTION(82499030, pause_menu_open_files_of_player);
H3_GAME_FUNCTION(824C9008, chooser_move_part);
H3_GAME_FUNCTION(824CAAE8, chooser_say_problem);
H3_GAME_FUNCTION(824CCB70, player_action_list_set_player);
H3_GAME_FUNCTION(824CD368, medal_list_make);
H3_GAME_FUNCTION(824CDD28, player_results_page_fill);
H3_GAME_FUNCTION(824CF410, player_results_page_show_medal);
H3_GAME_FUNCTION(824CFEB0, player_results_page_open_record);
H3_GAME_FUNCTION(824CFF28, player_has_actions);
H3_GAME_FUNCTION(824CFF88, results_find_player);
H3_GAME_FUNCTION(824E2788, menu_list_count);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E31E0, list_widget_get_bounds);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(8259FFA0, XShowPlayerReviewUI);
H3_GAME_FUNCTION(8259FFC8, XShowFriendRequestUI);

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kFileRequestFunctions = 0x82044674;  // the functions of the request for a file
    constexpr uint32_t kGameListPicture = 0x820452D8;  // how the path of the picture of a list of games is written
    constexpr uint32_t kScreenFunctions = 0x8204E940;  // the functions of the simplest screen
    constexpr uint32_t kNameFormat = 0x820512F4;  // how a name is written behind a word
    constexpr uint32_t kCopyWork = 0x82229270;  // the function that copies a file
    constexpr uint32_t kCompareMedals = 0x824CD300;  // the function that compares two medals
    constexpr uint32_t kCopyFile = 0x827E8929;  // the file that is copied
    constexpr uint32_t kCopyName = 0x827E8A39;  // its new name
    constexpr uint32_t kCopyHead = 0x827E8B50;  // its head

    // The window for choosing a thing: the maps, rules and films of a user. It works on a file in the background, and shows a window of its own if
    // that takes long
    enum Chooser : uint32_t
    {
        kDeleteWork = 6808, kChangeWork = 6812, kCopyWorkNumber = 6816, kCopiedGroup = 6820,  // the numbers of the work; which group of files
        kWorkIsDone = 6824, kWorkWasGood = 6828, kWorkMark = 6832,                            // written by the work; the last one isn't understood
        kWaitsSince = 6844, kIsSeenSince = 6848,                                              // the time when it began, and when its window came
        kWaitTitle = 6852, kWaitText = 6856,                                                  // the texts of that window
    };
    // The page with a player's results
    enum PlayerPage : uint32_t
    {
        kOwnAccount = 6792, kAccount = 6800, kPlayer = 6808,  // who looks, and whom they look at (8 bytes each); what is known about the player
        kPlayerBytes = 272, kOnlineAccount = 6872, kIsPlayerKnown = 7080,
    };
    // Functions of the parts of a page, of its lists, and of the data in the lists
    constexpr uint32_t kIsLit = 60, kIsClosing = 188, kClose = 192, kGetChosenLine = 20;
    enum DataFunction : uint32_t { kCountLines = 20, kFirstLine = 24, kNextLine = 28, kLineBefore = 32, kGetNumber = 44, kGetName = 52,
        kGetThing = 68, kGetAccount = 112, kGetPlayer = 116 };
    constexpr uint32_t kUserSize = 2512, kStoredFilesSize = 672;
    constexpr uint32_t kPlayersOfMatch = 16, kPlayerInResults = 304, kFirstInResults = 1072, kCounts = 6000, kCountBytes = 1048;

    // Where a user's stored files are. (The game goes from the user's record back to the number of the user)
    uint32_t StoredFilesOf(uint32_t user) { return kStoredFiles + Divide(user * kUserSize, kUserSize) * kStoredFilesSize; }

    // The thing in the lit line of the window's list: a map, rules, a film, .., or 0
    uint32_t LitThing(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSubitem);
        const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
        if (data == 0)
            return 0;
        const uint32_t functions = Load32(data), line = Call(ctx, base, menu_list_get_data_line, list);
        return CallIndirect(ctx, base, Load32(functions + kGetThing), data, line);
    }

    // Before work on a file: nothing is known about how it went. The work runs in another thread, so the marks are changed in one step each
    void ForgetResult(uint8_t* base, uint32_t screen)
    {
        for (const uint32_t mark : {kWorkIsDone, kWorkWasGood, kWorkMark})
        {
            Barrier();
            Exchange(base, screen + mark, 0u);
        }
    }

    // From now on the player waits. What the window for that says
    void BeginToWait(uint32_t screen, uint32_t title, uint32_t text)
    {
        if (Load32(screen + kWaitsSince) == 0)
        {
            const uint32_t now = Load32(kMenuTime);
            Barrier();
            Store32(screen + kWaitsSince, now);
        }
        Store32(screen + kWaitTitle, title);
        Store32(screen + kWaitText, text);
    }

    // A request for a file from the internet isn't needed any longer
    void EndRequest(PPCContext& ctx, uint8_t* base, uint32_t request)
    {
        Store32(request, kFileRequestFunctions);
        Call(ctx, base, wanted_file_end, request);
    }

    // The end of a page. options: bit 0 = give its memory back
    uint32_t DeletePage(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t options)
    {
        Store32(screen, kScreenFunctions);
        Call(ctx, base, menu_delete_parts, screen);
        if ((options & 1) != 0)
            Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, screen);
        return screen;
    }

    // Writes a number as text, for the page. room: 512 bytes for it
    uint32_t GiveNumber(PPCContext& ctx, uint8_t* base, uint32_t textAt, uint32_t capacity, uint32_t number, uint32_t room)
    {
        Store16(room, 0);
        Call(ctx, base, wide_text_print_256, room, kNumberFormat, number);
        Call(ctx, base, ustrncpy, textAt, room, std::min(capacity, 256u));
        return 1;
    }

    // How many players use the chosen list of games. counted: {which list (2 bytes), .., +8 how many}. 0 if that is about another list
    uint32_t PopulationOf(PPCContext& ctx, uint8_t* base, uint32_t counted)
    {
        const uint32_t list = Load16(counted);
        if (list == 0xFFFF || list != uint16_t(Call(ctx, base, session_get_game_list_number)))
            return 0;
        const uint32_t count = Load32(counted + 8);
        return int32_t(count) >= 0 ? count : 0;
    }

    // The statistics of the last match if they can be shown, or 0
    uint32_t LastResults()
    {
        return Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 && Load8(kStatisticsAreValid) != 0 ? kMatchStatistics : 0;
    }

    // One of the counts about the page's player in the last match. All counts are kept doubled: the lowest bit says that one was changed
    uint32_t CountOfPlayer(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t at)
    {
        const uint32_t results = LastResults();
        if (results == 0)
            return 0;
        const uint32_t player = Call(ctx, base, results_find_player, results, screen + kAccount);
        return int16_t(player) != -1 ? Load16(results + kCounts + Signed16(player) * kCountBytes + at) >> 1 : 0;
    }

    // Is it the same player? An account has 8 bytes
    bool IsSameAccount(uint32_t one, uint32_t other) { return Load64(one) == Load64(other); }

    // Shows another player on the page. player: what is known about them, 272 bytes
    void ShowPlayer(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t account, uint32_t player)
    {
        CopyBytes(screen + kAccount, account, 8);
        Call(ctx, base, memory_copy, screen + kPlayer, player, kPlayerBytes);
        if (const uint32_t actions = FindList(screen, menu::kPlayerSelect); actions != 0)
            Call(ctx, base, player_action_list_set_player, actions, screen + kAccount, player);
        if (const uint32_t medals = FindList(screen, menu::kMedalsList); medals != 0)
            Call(ctx, base, medal_list_make, medals, h3::native::Whole{Load64(screen + kAccount)});
        Call(ctx, base, player_results_page_fill, screen);
    }

    // Goes from the page's player to the one before or behind them in the list on the page below, if there is another one.
    // room: 304 bytes, {4 bytes for a number, .., +8 the account now, +16 an account, .., +32 what is known about a player}
    void GoToOtherPlayer(PPCContext& ctx, uint8_t* base, uint32_t screen, bool isForward, uint32_t room)
    {
        const uint32_t numberAt = room, now = room + 8, accountAt = room + 16, playerAt = room + 32;
        const uint32_t page = Call(ctx, base, widget_find_own_screen, screen);
        if (page == 0)
            return;
        // Nobody yet
        Call(ctx, base, memory_fill, playerAt, 0u, 200u);
        Call(ctx, base, memory_fill, playerAt + 200, 0u, 72u);
        Store32(playerAt + 236, kNone);
        Store32(playerAt + 232, kNone);
        // The page has one of these lists, depending on what it is
        const uint32_t roster = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kRoster);
        const uint32_t scoreboard = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kScoreboard);
        const uint32_t playerList = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kPlayerList);
        Store64(now, Load64(screen + kAccount));
        const uint32_t step = isForward ? kNextLine : kLineBefore;
        if (roster != 0)
        {
            // The lobby: its list knows the accounts. First find the line of the page's player
            const uint32_t data = Call(ctx, base, list_widget_get_data, roster);
            uint32_t line = CallMethod(ctx, base, data, kFirstLine);
            while (line != kNone && !(True(CallMethod(ctx, base, data, kGetAccount, line, accountAt)) && IsSameAccount(accountAt, now)))
                line = CallMethod(ctx, base, data, kNextLine, line);
            if (line == kNone)
                return;
            // Then the next line with a player
            do
                line = CallMethod(ctx, base, data, step, line);
            while (line != kNone
                && !(True(CallMethod(ctx, base, data, kGetAccount, line, accountAt)) && True(CallMethod(ctx, base, data, kGetPlayer, line,
                    playerAt))));
            if (line == kNone || IsSameAccount(accountAt, now))
                return;
            ShowPlayer(ctx, base, screen, accountAt, playerAt);
            Call(ctx, base, list_go_to_data_line, page, roster, line, 1u, 1u);
        }
        else if (scoreboard != 0)
        {
            // A match that is running: the list knows the players' numbers. A player {.., +8 the account, .., +80 what is known about them, ..}
            const uint32_t data = Call(ctx, base, list_widget_get_data, scoreboard);
            const auto PlayerOf = [&](uint32_t line) {
                const bool isPlayer = True(CallMethod(ctx, base, data, kGetNumber, line, menu::kPlayerIndex, numberAt));
                return isPlayer && Load32(numberAt) != kNone ? TlsElement(ctx, kPlayers, Load32(numberAt), 880) : 0;
            };
            // The same two steps
            uint32_t line = CallMethod(ctx, base, data, kFirstLine), player = 0;
            for (; line != kNone; line = CallMethod(ctx, base, data, kNextLine, line))
            {
                Store32(numberAt, kNone);
                if (player = PlayerOf(line); player != 0 && IsSameAccount(player + 8, now))
                    break;
            }
            if (line == kNone)
                return;
            do
                line = CallMethod(ctx, base, data, step, line);
            while (line != kNone && (player = PlayerOf(line)) == 0);
            if (line == kNone || IsSameAccount(player + 8, now))
                return;
            ShowPlayer(ctx, base, screen, player + 8, player + 80);
            Call(ctx, base, list_go_to_data_line, page, scoreboard, line, 1u, 1u);
        }
        else if (playerList != 0)
        {
            // After a match: look into its results. A player there {(byte) took part, .., +2 the account, .., +16 what is known about them, ..}
            const uint32_t results = Call(ctx, base, match_statistics_get);
            if (results == 0)
                return;
            const int32_t direction = isForward ? 1 : -1;
            int32_t number = int16_t(Call(ctx, base, results_find_player, results, now));
            for (uint32_t i = 0; i < kPlayersOfMatch; ++i)
            {
                // Behind the last one comes the first one
                number = int16_t(number + direction);
                number = number < 0 ? kPlayersOfMatch - 1 : number >= int32_t(kPlayersOfMatch) ? 0 : number;
                const uint32_t player = results + kFirstInResults + uint32_t(number) * kPlayerInResults;
                if (Load8(player) == 0)
                    continue;
                if (IsSameAccount(player + 2, now))
                    return;
                ShowPlayer(ctx, base, screen, player + 2, player + 16);
                Call(ctx, base, list_go_to_data_line, page, playerList, uint32_t(number), 1u, 1u);
                return;
            }
        }
    }
}

// Places the list of things in the window for choosing beside the lit line of the list of categories: the lit line should be at its middle.
// The part below the list moves with it.
//   In:  r3 screen: the window
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824C8E60, chooser_place_inner_list, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t categoryList = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kCategory);
    const uint32_t thingList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSubitem);
    const uint32_t listPart = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kSubitem);
    const uint32_t partBelow = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kSubitemEdit);
    if (categoryList == 0 || thingList == 0 || listPart == 0 || partBelow == 0)
        return partBelow;
    const uint32_t places = Call(ctx, base, menu_list_count, thingList, 1u), shown = Call(ctx, base, menu_list_count, thingList, 0u);
    // The place of the lit category {.., +296 its line, .., +304 the first line that is seen}, half the list higher, but not above or below the
    // window
    const int32_t half = int32_t(shown - 1) / 2;
    const int32_t wanted = int32_t(0u - half - Load32(categoryList + 304) + Load32(categoryList + 296));
    const int32_t lowest = int32_t(places - shown);
    const uint32_t top = uint32_t(std::max(wanted, 0) > lowest ? lowest : std::max(wanted, 0));
    // How high a line is: the list's rectangle {left, right, top, bottom} divided by its lines
    const uint32_t bounds = frame.Address(0);
    Call(ctx, base, list_widget_get_bounds, thingList, bounds);
    const double upper = Real(bounds + 8), lower = Real(bounds + 12);
    Store64(bounds, uint64_t(int64_t(int32_t(places))));
    Store32(bounds, ToWhole(Single(Single(lower - upper) / ToReal(places))));
    const uint32_t lineHeight = Load32(bounds);
    // Move both parts down. (The original keeps the distances on the stack)
    const auto MoveDown = [&](uint32_t part, uint32_t lines) {
        Store64(bounds, uint64_t(int64_t(int32_t(lines * lineHeight))));
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = ToReal(lines * lineHeight);
        return Call(ctx, base, chooser_move_part, screen, part);
    };
    MoveDown(listPart, top);
    return MoveDown(partBelow, top + shown);
})

// Begins to copy the chosen thing to the user's own files, in the background.
//   In:  r3 screen: the window: {.., +6816 the work, +6820 which group of files, +6824 1 = finished, +6828 1 = it worked, .., +6844 since when it
//        waits, .., +6852 title and +6856 text of the window for waiting}
//        r4 user: for whom
//        r5 the thing
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824C91C0, chooser_begin_copy, {
    const uint32_t screen = ctx.r3.u32, user = ctx.r4.u32, thing = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1504);
    const uint32_t details = frame.Address(0), shortHead = frame.Address(288), file = frame.Address(544), path = frame.Address(816),
        head = frame.Address(1072);
    Store32(screen + kCopiedGroup, kNone);
    if (!True(CallMethod(ctx, base, thing, 8, path, 256u)))
        return Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
    // The file, and what stands at its beginning (its head) in the short form
    Call(ctx, base, file_reference_make, file, path, 0u);
    CallMethod(ctx, base, thing, 24, head);
    Call(ctx, base, stored_head_make_short, shortHead, head);
    // What the work needs: {0, for whom, the file, its new name, its head, -1, 0, where to write whether it worked, ..}. The file and the head
    // are copied to a place that stays, because the work goes on when this function has long ended
    Call(ctx, base, memory_fill, details, 0u, 288u);
    Store32(details + 4, user);
    Store32(details, 0);
    Store32(details + 8, kCopyFile);
    Call(ctx, base, memory_copy, kCopyFile, file, 264u);
    Store32(details + 12, kCopyName);
    Store32(details + 16, kCopyHead);
    Call(ctx, base, memory_copy, kCopyHead, shortHead, 248u);
    Store32(details + 20, kNone);
    Store32(details + 24, 0);
    Store32(details + 28, screen + kWorkWasGood);
    const uint32_t work = Call(ctx, base, file_work_add, 5u, details, 8u, kCopyWork, screen + kWorkIsDone, 1u);
    Store32(screen + kCopyWorkNumber, work);
    if (work == kNone)
        return Call(ctx, base, chooser_say_problem, screen);
    // The player waits. The head tells (at +184) what kind of file it is
    const uint32_t group = Call(ctx, base, stored_kind_get_group, Load32(shortHead + 184));
    Store32(screen + kCopiedGroup, group);
    switch (group)
    {
    case 0: BeginToWait(screen, menu::kFilmSaveProgressTitle, menu::kFilmSaveProgressMessage); break;
    case 2: BeginToWait(screen, menu::kMapVariantSaveProgressTitle, menu::kMapVariantSaveProgressMessage); break;
    default: BeginToWait(screen, menu::kGameVariantSaveProgressTitle, menu::kGameVariantSaveProgressMessage); break;
    }
    return group;
})

// Begins to delete the lit file, in the background.
//   In:  r3 screen: the window: {.., +6808 the work, .., +6824 1 = finished, +6828 1 = it worked, .., +6844 since when it waits}
//        r4 user: whose file
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CA3C8, chooser_begin_delete, {
    const uint32_t screen = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 576);
    const uint32_t path = frame.Address(0);
    const uint32_t thing = LitThing(ctx, base, screen);
    // Only what is stored on this console (1) can be deleted
    if (thing == 0 || CallMethod(ctx, base, thing, 4) != 1)
        return ctx.r3.u32;
    if (!True(Call(ctx, base, allocation_is_live, StoredFilesOf(user))))
        return Call(ctx, base, online_ask_to_sign_in, user, Load32(screen + 64), Load32(screen + 200));
    if (!True(CallMethod(ctx, base, thing, 8, path, 256u)))
        return ctx.r3.u32;
    ForgetResult(base, screen);
    // Look for it among the user's files, and delete it. The page looks later whether that is done
    const uint32_t reference = Call(ctx, base, file_reference_make, frame.Address(256), path, 0u);
    if (const uint32_t file = Call(ctx, base, content_catalogue_find_by_path, user * kStoredFilesSize + kStoredFiles, reference); file != kNone)
        Store32(screen + kDeleteWork, Call(ctx, base, stored_file_delete_begin, user, file, screen + kWorkWasGood, screen + kWorkIsDone));
    if (Load32(screen + kDeleteWork) != kNone)
        BeginToWait(screen, menu::kPregameSelectionDeletingTitle, menu::kPregameSelectionDeletingMessage);
    return ctx.r3.u32;
})

// Begins to give the lit file another name or description, in the background.
//   In:  r3 screen: the window: {.., +6812 the work, .., +6824 1 = finished, +6828 1 = it worked, .., +6844 since when it waits}
//        r4 user: whose file
//        r5 name: the new name
//        r6 description: the new description
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CA8D0, chooser_begin_change, {
    const uint32_t screen = ctx.r3.u32, user = ctx.r4.u32, name = ctx.r5.u32, description = ctx.r6.u32;
    GuestFrame frame(ctx, base, 608);
    const uint32_t path = frame.Address(0);
    // One change at a time
    if (Load32(screen + kChangeWork) != kNone)
        return screen;
    if (!True(Call(ctx, base, allocation_is_live, StoredFilesOf(user))))
        return Call(ctx, base, online_ask_to_sign_in, user, Load32(screen + 64), Load32(screen + 200));
    // Only what is stored on this console (1) can be changed
    const uint32_t thing = LitThing(ctx, base, screen);
    if (thing == 0 || CallMethod(ctx, base, thing, 4) != 1 || !True(CallMethod(ctx, base, thing, 8, path, 256u)))
        return ctx.r3.u32;
    ForgetResult(base, screen);
    // Look for it among the user's files, and write the new texts
    const uint32_t reference = Call(ctx, base, file_reference_make, frame.Address(256), path, 0u);
    if (const uint32_t file = Call(ctx, base, content_catalogue_find_by_path, user * kStoredFilesSize + kStoredFiles, reference); file != kNone)
        Store32(screen + kChangeWork, Call(ctx, base, stored_file_rename_begin, user, file, name, description, screen + kWorkWasGood,
            screen + kWorkIsDone));
    // (The original asks for 0 here and not for "none")
    if (Load32(screen + kChangeWork) != 0)
        BeginToWait(screen, menu::kUpdatingMetadataTitle, menu::kUpdatingMetadataMessage);
    return ctx.r3.u32;
})

// Takes the waiting window away, but not before it was seen for three seconds.
//   In:  r3 screen: the window: {.., +6844 since when it waits, +6848 since when the waiting window is there}
//        r4 atOnce: 1 = without waiting for that
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CAB80, chooser_end_waiting, {
    const uint32_t screen = ctx.r3.u32, atOnce = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kShortest = 3000;  // thousandths of a second
    const uint32_t window = Call(ctx, base, widget_find_child, screen, widgets::kScreen, menu::kInProgress);
    Store32(screen + kWaitsSince, 0);
    if (window == 0 || True(CallMethod(ctx, base, window, kIsClosing)))
        return ctx.r3.u32;
    // A window that goes away at once couldn't be read
    if (!True(atOnce) && Load32(screen + kIsSeenSince) != 0)
    {
        const uint32_t now = Load32(kMenuTime);
        Barrier();
        if (now - Load32(screen + kIsSeenSince) < kShortest)
            return ctx.r3.u32;
    }
    Store32(screen + kIsSeenSince, 0);
    return CallMethod(ctx, base, window, kClose, 0u, 1u);
})

// Takes the page for searching matches apart, and gives its memory back if that is wanted.
//   In:  r3 screen: the page
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(824CAD10, search_preference_page_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The two files that the page may have asked for: a text about the lists of games, and a picture
    EndRequest(ctx, base, screen + 110872);
    EndRequest(ctx, base, screen + 6792);
    return DeletePage(ctx, base, screen, options);
})

// Loads the picture of the chosen list of games from the internet and shows it.
//   In:  r3 screen: the page: {.., +6792 the request, .., +8432 how far it is, .., +115044 which list, +115046 1 = shown}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CB200, search_preference_page_show_picture, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 432);
    enum State : uint32_t { kIsLoading = 1, kIsThere = 2, kHasFailed = 3, kIsMissing = 4 };  // of a request
    const uint32_t request = screen + 6792, requestState = screen + 8432, shownList = screen + 115044, isShownAt = screen + 115046;
    const uint32_t size = frame.Address(0), data = frame.Address(4), path = frame.Address(16), gameList = frame.Address(288);
    // Shows or hides the sign for "please wait" or the one for "failed"
    const auto SetSign = [&](uint32_t kind, uint32_t name, uint32_t isVisible) {
        const uint32_t sign = Call(ctx, base, widget_find_child, screen, kind, name);
        return sign != 0 ? Call(ctx, base, widget_set_visible, sign, isVisible) : sign;
    };
    const uint32_t numberAnswer = Call(ctx, base, session_get_game_list_number), number = uint16_t(numberAnswer);
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kStatistics);
    if (picture == 0)
        return 0;
    // Another list of games: forget the old picture
    if (const uint32_t before = Load16(shownList); before != 0xFFFF && before != number)
    {
        Call(ctx, base, wanted_file_end, request);
        Store16(shownList, number);
    }
    if (number == 0xFFFF)
    {
        // No list of games, so no picture
        SetSign(widgets::kGroup, menu::kInProgress, 0u);
        return SetSign(widgets::kPicture, menu::kFailed, 0u);
    }
    // Which file: {the path, 256 letters, .., +260 it may be on this console, +264 for how long, +268}
    Store32(data, 0);
    Store32(size, 0);
    Store8(path, 0);
    Store32(path + 256, 0);
    Store32(path + 260, 0);
    Store32(path + 264, 600);
    Store32(path + 268, 0);
    // In some lists the picture shows the player's skill: that number is a part of its name then
    uint32_t skill = 0;
    if (const uint32_t player = Call(ctx, base, lobby_find_player_of_user, Call(ctx, base, widget_get_first_controller, screen)); player != kNone)
        if (True(Call(ctx, base, session_find_game_list, numberAnswer, gameList)) && Load8(gameList + 82) != 0)
            if (const uint32_t record = Call(ctx, base, squad_player_get, player); record != 0 && Load8(record + 256) != 0)
                skill = Load32(record + 264);
    // The path also has the number of the list and the language
    const uint32_t listNow = uint16_t(Call(ctx, base, session_get_game_list_number));
    Call(ctx, base, storage_format_path, path);
    if (Load32(kConsoleLanguage) == kNone)
        Store32(kConsoleLanguage, Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage)));
    const uint32_t language = Call(ctx, base, language_get_short_name, Load32(kConsoleLanguage), 0u);
    Call(ctx, base, text_print_more_256, path, kGameListPicture, listNow, language, skill);
    Store32(path + 260, 2);
    Store32(path + 268, 1);
    Call(ctx, base, wanted_file_set, request, path);
    // Has it come? Then unpack it, but only once
    const bool isThere = Call(ctx, base, wanted_file_get_state, request, data, size) == kIsThere && Load32(data) != 0 && int32_t(Load32(size)) > 0;
    if (!isThere)
        Store8(isShownAt, 0);
    else if (Load8(isShownAt) == 0)
    {
        Store8(isShownAt, 1);
        Call(ctx, base, picture_widget_load_from_memory, picture, 1u, Load32(data), Load32(size), 0u);
        Call(ctx, base, widget_start_animation, picture, 30u, kNone, 1u);
    }
    // The sign for waiting while it is loaded, or unpacked (+300 of the picture: that work)
    const bool isWaiting = Call(ctx, base, level_of_eight_to_five, Load32(requestState)) == kIsLoading || Load32(picture + 300) != kNone;
    SetSign(widgets::kGroup, menu::kInProgress, isWaiting);
    const uint32_t state = Call(ctx, base, level_of_eight_to_five, Load32(requestState));
    return SetSign(widgets::kPicture, menu::kFailed, state == kHasFailed || state == kIsMissing);
})

// Writes how many players use the chosen list of games just now.
//   In:  r3 screen: the page: {.., +115032 which list, .., +115040 how many}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824CB6D8, search_preference_page_fill_hopper_population, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    return GiveNumber(ctx, base, textAt, capacity, PopulationOf(ctx, base, screen + 115032), frame.Address(0));
})

// Takes the page for choosing a list of games apart, and gives its memory back if that is wanted.
//   In:  r3 screen: the page
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(824CB920, after_match_page_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    EndRequest(ctx, base, screen + 6792);
    return DeletePage(ctx, base, screen, options);
})

// Writes how many players use the chosen list of games just now.
//   In:  r3 screen: the page: {.., +11204 which list, .., +11212 how many}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824CC770, after_match_page_fill_hopper_population, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    return GiveNumber(ctx, base, textAt, capacity, PopulationOf(ctx, base, screen + 11204), frame.Address(0));
})

// Compares two kinds of medals to sort them: the one that was won more often comes first; with the same count, the one with the smaller number.
//   In:  r3 first: {number, count}, 2 bytes each
//        r4 second: the other
//   Out: r3 = 1 if the first belongs behind the second
// (name unconfirmed)
H3_REPLACE_INT(824CD300, medal_counts_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    Store32(home + 20, first);
    Store32(home + 28, second);
    const auto Number = [](uint32_t medal) { return int16_t(medal >> 16); };
    const auto Count = [](uint32_t medal) { return int16_t(medal); };
    return Count(first) != Count(second) ? Count(first) < Count(second) : Number(first) > Number(second);
})

// Makes the list of a player's medals: how often each of the 58 kinds was won, the most frequent first.
//   In:  r3 the list: {.., +268 the kinds: {number, count}, .., +500 how many}
//        r4 account: the player's account, 8 bytes in one register
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CD368, medal_list_make, {
    constexpr uint32_t kKinds = 58, kLines = 268, kLineCount = 500, kMedals = 102;  // two places in the list, and one in a player's counts
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint32_t list = ctx.r3.u32;
    const uint64_t account = ctx.r4.u64;
    GuestFrame frame(ctx, base, 32);
    Store64(home + 24, account);
    const uint32_t results = LastResults();
    Store16(list + kLineCount, 0);
    if (results == 0)
        return list;
    const uint32_t player = Call(ctx, base, results_find_player, results, home + 24);
    if (int16_t(player) == -1)
        return player;
    // The counts are doubled (see CountOfPlayer)
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        Store16(list + kLines + kind * 4, kind);
        Store16(list + kLines + kind * 4 + 2, Load16(results + kCounts + Signed16(player) * kCountBytes + kMedals + kind * 2) >> 1);
    }
    // The kinds that were never won stand at the end then, and don't belong to the list
    const uint32_t sorted = Call(ctx, base, sort_values, list + kLines, kKinds, kCompareMedals, 0u);
    for (uint32_t line = 0; line < kKinds && Short(list + kLines + line * 4 + 2) > 0; ++line)
        Store16(list + kLineCount, Load16(list + kLineCount) + 1);
    return sorted;
})

// Shows who the player is whose results are seen: the rank, the service tag, and how far they have played the campaign.
//   In:  r3 screen: the page: {.., +6808 the player: {.., +36 (byte) 1 = looks like an Elite, .., +54 the service tag, .., +83 (byte) the campaign,
//        .., +248 rank, +252 grade, ..}, +7080 1 = known}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CE990, player_results_page_show_player, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 3120);
    constexpr uint32_t kElite = 1, kRanks = 14, kGrades = 4;
    const uint32_t line = frame.Address(0), tag = frame.Address(512), title = frame.Address(1024), player = screen + kPlayer;
    if (Load8(screen + kIsPlayerKnown) == 0)
        return screen;
    const uint32_t difficultyPicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, names::kDifficulty);
    if (const uint32_t rankPicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kExperience); rankPicture != 0)
    {
        const uint32_t rank = Load32(player + 248), grade = Load32(player + 252);
        Store32(rankPicture + 204, rank < kRanks && grade < kGrades ? Load32(kRankTable + (rank * kGrades + grade) * 4) : kNone);
    }
    // The tag stands behind a word, which depends on how the player looks
    // (without a word the tag isn't written)
    const uint32_t look = Load8(player + 36);
    Store16(title, 0);
    const uint32_t shared = Call(ctx, base, user_interface_shared_globals_get);
    const uint32_t texts = shared != 0 ? Load32(shared + 28) : kNone;
    if (texts != kNone && True(Call(ctx, base, text_list_read, texts, look == kElite ? names::kDervish : names::kMasterchief, title)))
    {
        Store16(tag, 0);
        Store16(line, 0);
        Call(ctx, base, wide_string_copy_256, tag, player + 54);
        Call(ctx, base, wide_text_print_256, line, kNameFormat, title, tag);
        Call(ctx, base, screen_set_text_of_part, screen, menu::kServiceTag, line);
    }
    // The campaign: 0 to 3 done, with this difficulty; 5 to 8 begun; everything else not played
    const int32_t campaign = int8_t(Load8(player + 83));
    if (difficultyPicture != 0)
        Store32(difficultyPicture + 204, uint32_t(campaign));
    const uint32_t campaignText = campaign >= 0 && campaign <= 3 ? menu::kCampaignCompletionComplete
        : campaign >= 5 && campaign <= 8             ? menu::kCampaignCompletionPartial
                                                     : menu::kCampaignCompletionNone;
    return Call(ctx, base, widget_give_to_child, screen, menu::kCampaignCompletion, campaignText);
})

// Does what the chosen line says about a player: show their page of the console or their record, make them silent, throw them out, make them the
// leader, or ask them to be a friend.
//   In:  r3 screen: the page: {.., +6792 the account of who looks, +6800 the player's account, +6808 the player, .., +7080 1 = known}
//        r4 the event: {.., +16 the user}
//        r5 listName: the name of the list
//        r6 listPart: the list
//        r7 data: its data
//   Out: r3 = 1 if it was one of its lines
// (name unconfirmed)
H3_REPLACE_INT(824CED48, player_results_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    enum Action : uint32_t { kMute = 284, kUnmute = 285, kBootFromSquad = 286, kAbdicateLeadership = 444 };  // the game's own names
    const uint32_t ownAccount = screen + kOwnAccount, account = screen + kAccount, actionAt = frame.Address(0);
    const uint32_t self = Call(ctx, base, lobby_find_player, ownAccount), other = Call(ctx, base, lobby_find_player, account);
    const bool isMutedInGuide = self != kNone && other != kNone && True(Call(ctx, base, network_player_is_muted_in_guide, self, other));
    if (listName != menu::kPlayerSelect)
        return 0;
    const uint32_t listFunctions = Load32(listPart), dataFunctions = Load32(data), getLine = Load32(listFunctions + kGetChosenLine);
    Store32(actionAt, kNone);
    const uint32_t line = CallIndirect(ctx, base, getLine, listPart, other);
    if (!True(CallIndirect(ctx, base, Load32(dataFunctions + kGetName), data, line, names::kName, actionAt)))
        return 0;
    // Makes the player silent, or not any longer
    const auto SetMute = [&](uint32_t isMuted) {
        if (isMutedInGuide)
        {
            // The console's own menu decides; the game can only say so
            const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kGuidePlayerMutedInGuide, 0u, 0u, user, 0u, 1u);
            return;
        }
        CallMethod(ctx, base, screen, kClose, 0u, 1u);
        const uint32_t selfNow = Call(ctx, base, lobby_find_player, ownAccount), otherNow = Call(ctx, base, lobby_find_player, account);
        if (selfNow != kNone && otherNow != kNone)
            Call(ctx, base, network_player_set_mute, selfNow, otherNow, isMuted);
    };
    // The number that the console's own pages want, or 0
    const auto OnlineAccount = [&] { return Load8(screen + kIsPlayerKnown) != 0 ? Load64(screen + kOnlineAccount) : 0; };
    const auto IsOnline = [&](uint32_t user) { return True(Call(ctx, base, local_user_is_online, user * kUserSize + kConsoleUsers)); };
    const uint32_t action = Load32(actionAt), user = Load32(event + menu_events::kController);
    switch (action)
    {
    case kMute: SetMute(1u); return 1;
    case kUnmute: SetMute(0u); return 1;
    case kBootFromSquad: AskQuestion(ctx, base, screen, user, questions::kConfirmBootFromSquad, true); return 1;
    case kAbdicateLeadership:
        CallMethod(ctx, base, screen, kClose, 0u, 1u);
        // Only the leader can give the lead to another console
        if (True(Call(ctx, base, network_session_is_host)))
            if (const uint32_t newLeader = Call(ctx, base, lobby_find_player_who_stays, account); newLeader != kNone
                && !True(Call(ctx, base, lobby_player_is_here, newLeader)))
                if (True(Call(ctx, base, network_session_is_host)) && True(Call(ctx, base, session_has_player, newLeader))
                    && !True(Call(ctx, base, lobby_player_is_here, newLeader)))
                    Call(ctx, base, session_give_lead_to_player, newLeader);
        return 1;
    case menu::kGamercard:
        if (const uint64_t online = OnlineAccount(); online != 0)
            Call(ctx, base, user_show_page_about_player, user, h3::native::Whole{online});
        return 1;
    case menu::kServiceRecord: Call(ctx, base, player_results_page_open_record, screen, user, 1u); return 1;
    case menu::kAddFriend:
        if (const uint64_t online = OnlineAccount(); online != 0 && IsOnline(user))
            Call(ctx, base, XShowFriendRequestUI, user, h3::native::Whole{online});
        return 1;
    default: break;
    }
    // The original compares only in this way here: behind kAddFriend comes the line for a complaint, before it the files that the player shares
    if (int32_t(action) > int32_t(menu::kAddFriend))
    {
        if (const uint64_t online = OnlineAccount(); online != 0 && IsOnline(user))
            Call(ctx, base, XShowPlayerReviewUI, user, h3::native::Whole{online});
    }
    else
        Call(ctx, base, player_results_page_open_record, screen, user, int32_t(action) < int32_t(menu::kGamercard) ? 1u : 0u);
    return 1;
})

// Handles a button on the page with a player's results: moves between the medals and the list of what one can do, or on to another player.
//   In:  r3 screen: the page: {.., +6792 the account of who looks, +6800 the player's account, +6808 the player, .., +7080 1 = known}
//        r4 the event: {.., +16 the user, .., +24 what, +28 which button}
//   Out: r3 = 1 if it was handled
// (name unconfirmed)
H3_REPLACE_INT(824CF4F8, player_results_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    constexpr uint32_t kColumns = 3;  // of the medals
    const uint32_t input = Load32(event + menu_events::kInput);
    uint32_t isHandled = 0;
    switch (input)
    {
    case menu_events::kLeft:
    {
        // From the medals to the list of actions
        const uint32_t actions = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kPlayerSelect);
        if (actions == 0 || True(CallMethod(ctx, base, actions, kIsLit)))
            break;
        bool mustStay = false;
        // Only from the first column (+296: the lit medal). From the others it goes one medal to the left, which the list does itself
        const uint32_t medals = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kMedalsList);
        if (medals != 0 && True(CallMethod(ctx, base, medals, kIsLit)))
            if (const uint32_t data = Call(ctx, base, list_widget_get_data, medals); data != 0
                && int32_t(CallMethod(ctx, base, data, kCountLines)) > 0)
                mustStay = int32_t(Load32(medals + 296)) % int32_t(kColumns) != 0;
        // And only if there is something to do
        if (Load8(screen + kIsPlayerKnown) != 0
            && !True(Call(ctx, base, player_has_actions, Load32(event + menu_events::kController), screen + kOwnAccount, screen + kAccount,
                screen + kPlayer)))
            mustStay = true;
        if (mustStay)
            break;
        Call(ctx, base, list_go_to_data_line, screen, actions, 0u, 0u, 0u);
        if (True(CallMethod(ctx, base, actions, kIsLit)))
        {
            Call(ctx, base, player_results_page_show_medal, screen, kNone);
            isHandled = 1;
        }
        break;
    }
    case menu_events::kRight:
    {
        // To the medals, if the player has won any
        const uint32_t medals = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kMedalsList);
        if (medals != 0 && Call(ctx, base, menu_list_count, medals, 0u) != 0 && !True(CallMethod(ctx, base, medals, kIsLit)))
            isHandled = Call(ctx, base, player_results_page_show_medal, screen, 0u);
        break;
    }
    case menu_events::kButtonPressed:
        // The bumpers: another player. (The left one goes on, the right one goes back)
        if (const uint32_t button = Load32(event + menu_events::kButton); button == menu_events::kLeftBumper || button == menu_events::kRightBumper)
            GoToOtherPlayer(ctx, base, screen, button == menu_events::kLeftBumper, frame.Address(0));
        break;
    default: break;
    }
    return True(isHandled) ? isHandled : Call(ctx, base, screen_press_button, screen, event);
})

// Opens the page with the record of the player, or with the shared files.
//   In:  r3 screen: the page: {.., +6800 the player's account, +6808 the player, .., +6872 another number of the account, .., +7080 1 =
//          known}
//        r4 user: who wants to see it
//        r5 isRecord: 1 = the record, 0 = the shared files
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CFEB0, player_results_page_open_record, {
    const uint32_t screen = ctx.r3.u32, user = ctx.r4.u32, isRecord = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    if (Load8(screen + kIsPlayerKnown) == 0)
        return screen;
    const uint32_t onlineAccount = frame.Address(0), card = frame.Address(16);
    Store64(onlineAccount, Load64(screen + kOnlineAccount));
    // What the next page writes at its top: name, tag, emblem and rank
    Call(ctx, base, player_card_fill, card, screen + kPlayer);
    // The same facts go to one of two pages: the record, or the files that the player shares
    if (True(isRecord))
        return Call(ctx, base, service_record_open, user, screen + kAccount, onlineAccount, card);
    return Call(ctx, base, pause_menu_open_files_of_player, user, screen + kAccount, onlineAccount, card, kNone);
})

// Writes the text "<kills/>": how many enemies the player has killed in the last match.
//   In:  r3 screen: the page: {.., +6800 the player's account}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D04F0, player_results_page_fill_kills, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    return GiveNumber(ctx, base, textAt, capacity, CountOfPlayer(ctx, base, screen, 16), frame.Address(0));
})

// Writes the text "<deaths/>": how often the player has died in the last match.
//   In:  r3 screen: the page: {.., +6800 the player's account}
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824D05C8, player_results_page_fill_deaths, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 560);
    return GiveNumber(ctx, base, textAt, capacity, CountOfPlayer(ctx, base, screen, 20), frame.Address(0));
})
