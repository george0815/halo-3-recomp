// Menus and the network: which page of the menus gets a controller's buttons, who is in the session, the step that the online parts take in every
// tick, messages from other consoles, and files that come from the network. Then the C library's sorting.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208B370, controller_get_output_user);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(8208F1C0, network_socket_receive);
H3_GAME_FUNCTION(8208F578, loading_picture_update);
H3_GAME_FUNCTION(8208F698, network_settings_update);
H3_GAME_FUNCTION(8208FFC0, network_settings_get);
H3_GAME_FUNCTION(82090140, content_find_state);
H3_GAME_FUNCTION(82090238, network_file_get_sum);
H3_GAME_FUNCTION(820903A8, network_quality_measure_update);  // sound_update_game_state
H3_GAME_FUNCTION(820905F8, session_tracker_update);
H3_GAME_FUNCTION(82090738, online_cache_expire_entries);
H3_GAME_FUNCTION(82090828, network_sessions_update);
H3_GAME_FUNCTION(820913E0, remote_join_update);
H3_GAME_FUNCTION(82092B10, network_files_update);
H3_GAME_FUNCTION(82093650, life_cycle_update);
H3_GAME_FUNCTION(820941F0, network_speed_measure);
H3_GAME_FUNCTION(82094470, session_answer_update);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(82094AC8, signed_in_players_update);
H3_GAME_FUNCTION(820951B0, voices_update);
H3_GAME_FUNCTION(820959C8, waiting_requests_start);
H3_GAME_FUNCTION(82095C10, online_settings_step);
H3_GAME_FUNCTION(82095F68, network_service_update);
H3_GAME_FUNCTION(82095FC8, friend_choice_take);
H3_GAME_FUNCTION(82096160, game_details_request_update);
H3_GAME_FUNCTION(82096468, service_record_request_update);
H3_GAME_FUNCTION(82096988, online_service_update);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(823B3608, session_get_membership);
H3_GAME_FUNCTION(823B71F8, online_file_update);
H3_GAME_FUNCTION(823C5A68, network_saves_check_players);
H3_GAME_FUNCTION(823C5B30, user_files_note_signed_in);
H3_GAME_FUNCTION(823C5C58, session_check_shared_version);
H3_GAME_FUNCTION(823C6208, network_saves_update);
H3_GAME_FUNCTION(823C6338, players_send_highest_skill);
H3_GAME_FUNCTION(823C6D68, jobs_mark_finished);
H3_GAME_FUNCTION(823D3428, user_file_request_update);
H3_GAME_FUNCTION(823DD1C0, address_is_set);
H3_GAME_FUNCTION(823EE498, link_take_packet);
H3_GAME_FUNCTION(823EE5D8, link_unpack_packet);
H3_GAME_FUNCTION(823FEB68, system_session_update);
H3_GAME_FUNCTION(82401108, online_map_list_step);
H3_GAME_FUNCTION(824012C0, console_files_update);
H3_GAME_FUNCTION(82401828, user_files_update);
H3_GAME_FUNCTION(824024A0, network_session_report_players);
H3_GAME_FUNCTION(824026A8, player_files_send_changed);
H3_GAME_FUNCTION(82403448, online_files_update);
H3_GAME_FUNCTION(82404948, file_store_update);
H3_GAME_FUNCTION(82405AA8, presence_update);
H3_GAME_FUNCTION(82407EF0, statistics_history_get);
H3_GAME_FUNCTION(824825A8, menu_screen_get_behind);
H3_GAME_FUNCTION(82489AF0, widget_takes_controller);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(825932B0, invalid_parameter);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    // Gives an address from the list of functions that belongs to one of the game's C++ objects: its first word is where the list is
    uint32_t Method(uint32_t object, uint32_t offset) { return Load32(Load32(object) + offset); }

    // The pages of the menus that are open, for each of the players: {.., +4 the pages, 10 for each player, .., +208 how many each one has}
    constexpr uint32_t kPagesPerPlayer = 10;
    uint32_t PageAt(uint32_t pages, uint32_t player, uint32_t which) { return pages + 8 + (player * kPagesPerPlayer + which) * 4; }
    uint32_t PageCount(uint32_t pages, uint32_t player) { return Load32(pages + 208 + player * 4); }

    // The list of files on the network {.., +4 where the rows are {how many, rows of 100 bytes {name, +80 a sum over the content}}, +12 for each row
    // when it was asked for, .., then 32 files that were asked for before, 108 bytes each {state, +4 name, +84 the sum, .., +104 good until}}
    enum : uint32_t { kIsMissing = 0, kIsListed = 1, kWasAskedFor = 2 };  // what is known about a name; names unconfirmed
    constexpr uint32_t kNameSize = 80, kSumSize = 20, kRowSize = 100;

    // Looks for a name in the rows. Gives which row it is, or -1
    int32_t FindRow(PPCContext& ctx, uint8_t* base, uint32_t files, uint32_t name)
    {
        if (Load32(files + 4) == 0)
            return -1;
        for (int32_t i = 0; i < int32_t(Load32(Load32(files + 4))); ++i)
            if (Call(ctx, base, game_strncmp, name, Load32(files + 4) + 4 + uint32_t(i) * kRowSize, kNameSize) == 0)
                return i;
        return -1;
    }
}

// Finds the page of the menus that a controller uses. Two kinds of pages only lie over others: the search goes on below them, as long as they don't
// want the buttons for themselves.
//   In:  r3 which controller
//   Out: r3 = the page, or the last one of those two kinds, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208B288, menu_page_find_for_controller, {
    constexpr uint32_t kOverlay = 65723, kOtherOverlay = 65724;
    GuestFrame frame(ctx, base, 64);
    const uint32_t player = Call(ctx, base, controller_get_output_user, ctx.r3.u32);
    uint32_t found = 0, page = 0;
    atomics::Barrier();
    if (int32_t(PageCount(kMenus, player)) > 0)
    {
        atomics::Barrier();
        page = Load32(PageAt(kMenus, player, PageCount(kMenus, player) - 1));  // the uppermost
    }
    while (page != 0)
    {
        if (const uint32_t kind = Load32(page + 64); kind == kOverlay || kind == kOtherOverlay)
        {
            found = page;
            if (!True(CallIndirect(ctx, base, Method(page, 188), page)))
                return page;
        }
        page = Call(ctx, base, menu_screen_get_behind, kMenus, player, page);  // the next one below
    }
    return found;
})

// Tells who is in the session at which this console takes part.
//   In:  where to put each value, or 0, as for session_get_membership (823B3608):
//        r4 hostAt: which console leads; r6 numberAt: the number of the state; r7 consoleCountAt, r8 whichConsolesAt (one bit each),
//        r9 consolesAt (their records); r10 playerCountAt, on the stack (84) whichPlayersAt, (92) playersAt: the same for the players
//   Out: r3 (bool) there is a session, and the values are there
// (name unconfirmed)
H3_REPLACE_INT(8208B7E8, current_session_get_membership, {
    constexpr uint32_t kIsOpen = 0x679F8;  // its state
    const uint32_t callerStack = ctx.r1.u32, session = Load8(kLifeCycle) != 0 ? Load32(kPartySession) : 0;
    if (Load8(kLifeCycle) == 0 || Load32(session + kIsOpen) == 0)
        return 0;
    const uint32_t hostAt = ctx.r4.u32, numberAt = ctx.r6.u32, consoleCountAt = ctx.r7.u32, whichConsolesAt = ctx.r8.u32,
        consolesAt = ctx.r9.u32, playerCountAt = ctx.r10.u32;
    const uint32_t whichPlayersAt = Load32(callerStack + 84), playersAt = Load32(callerStack + 92);
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(4), playerCountAt);  // the values after the eighth go on the stack
    Store32(frame.Address(20), playersAt);
    Store32(frame.Address(12), whichPlayersAt);
    return Call(ctx, base, session_get_membership, session, 0u, hostAt, 0u, numberAt, consoleCountAt, whichConsolesAt, consolesAt);
})

// Gives something to the uppermost page of a player that is open for it.
//   In:  r3 all pages; r4 what is given on (which controller); r5 which player
//   Out: r3 = the page that took it, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208C9A8, menu_pages_give_controller, {
    const uint32_t pages = ctx.r3.u32, controller = ctx.r4.u32, player = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    atomics::Barrier();
    // From the uppermost page down. A page that is off (+249), or that says itself that it doesn't want buttons, is passed over
    for (int32_t i = int32_t(PageCount(pages, player)) - 1; i >= 0; --i)
    {
        const uint32_t at = PageAt(pages, player, uint32_t(i)), page = Load32(at);
        if (Load8(page + 249) == 0 || True(CallIndirect(ctx, base, Method(page, 188), page)))
            continue;
        return True(Call(ctx, base, widget_takes_controller, Load32(at), controller)) ? Load32(at) : 0;
    }
    return 0;
})

// Part of the C library (qsort): sorts a list with a function that compares two of its elements. Takes the middle one, puts all smaller ones
// before it and all larger ones behind it, and then does the same with both parts. Up to eight elements are sorted by looking for the largest again
// and again.
//   In:  r3 the list; r4 how many elements; r5 the size of each; r6 the address of the function: it gives below 0, 0 or above 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208D430, crt_sort, {
    constexpr uint32_t kFew = 8, kWrongValue = 22;
    const uint32_t list = ctx.r3.u32, count = ctx.r4.u32, size = ctx.r5.u32, compare = ctx.r6.u32;
    GuestFrame frame(ctx, base, 336);
    if ((list == 0 && count != 0) || size == 0 || compare == 0)
    {
        Store32(Call(ctx, base, crt_errno_address), kWrongValue);  // errno
        return Call(ctx, base, invalid_parameter, 0u, 0u, 0u, 0u, 0u);
    }
    if (count < 2)
        return ctx.r3.u32;
    const auto Compare = [&](uint32_t a, uint32_t b) { return int32_t(CallIndirect(ctx, base, compare, a, b)); };
    const auto Swap = [&](uint32_t a, uint32_t b) {
        if (a == b)
            return;
        for (uint32_t i = 0; i < size; ++i)
        {
            const uint32_t kept = Load8(b + i);
            Store8(b + i, Load8(a + i));
            Store8(a + i, kept);
        }
    };

    // Parts that are still to do: where each one begins and ends
    const uint32_t ends = frame.Address(0), begins = frame.Address(128);
    int32_t open = 0;
    const auto Push = [&](uint32_t begin, uint32_t end) {
        Store32(begins + uint32_t(open) * 4, begin);
        Store32(ends + uint32_t(open) * 4, end);
        ++open;
    };
    uint32_t begin = list, end = list + (count - 1) * size;  // of the present part: its first and its last element
    for (;;)
    {
        bool isDone = true;
        const uint32_t length = (end - begin) / size + 1;
        // Few are left: the largest goes to the end, again and again
        if (length <= kFew)
        {
            for (uint32_t last = end; last > begin; last -= size)
            {
                uint32_t largest = begin;
                for (uint32_t i = begin + size; i <= last; i += size)
                    if (Compare(i, largest) > 0)
                        largest = i;
                Swap(largest, last);
            }
        }
        else
        {
            // The first, the middle and the last one are put in order. Then the middle one is a good one to compare with
            uint32_t middle = begin + (length >> 1) * size;
            if (Compare(begin, middle) > 0)
                Swap(begin, middle);
            if (Compare(begin, end) > 0)
                Swap(begin, end);
            if (Compare(middle, end) > 0)
                Swap(middle, end);

            // From both sides: looks for one that is too large and one that is too small, and swaps them
            uint32_t low = begin, high = end;
            for (;;)
            {
                if (middle > low)
                    do
                        low += size;
                    while (low < middle && Compare(low, middle) <= 0);
                if (middle <= low)
                    do
                        low += size;
                    while (low <= end && Compare(low, middle) <= 0);
                do
                    high -= size;
                while (high > middle && Compare(high, middle) > 0);
                if (high < low)
                    break;
                Swap(low, high);
                if (middle == high)
                    middle = low;
            }
            // Those that are the same as the middle one are in the right place already
            high += size;
            if (middle < high)
                do
                    high -= size;
                while (high > middle && Compare(high, middle) == 0);
            if (middle >= high)
                do
                    high -= size;
                while (high > begin && Compare(high, middle) == 0);

            // The smaller part comes next, the larger one waits
            if (int32_t(high - begin) >= int32_t(end - low))
            {
                if (begin < high)
                    Push(begin, high);
                if (low < end)
                {
                    begin = low;
                    isDone = false;
                }
            }
            else
            {
                if (low < end)
                    Push(low, end);
                if (begin < high)
                {
                    end = high;
                    isDone = false;
                }
            }
        }
        // One part goes on at once. Otherwise the last one that waits is taken from the pile
        if (!isDone)
            continue;
        if (--open < 0)
            return ctx.r3.u32;
        begin = Load32(begins + uint32_t(open) * 4);
        end = Load32(ends + uint32_t(open) * 4);
    }
})

// Takes all messages that have come from other consoles since the last tick, and gives each one on.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208F070, network_messages_receive, {
    constexpr uint32_t kChannels = 16, kChannelCount = 2, kMostBytes = 4096;
    GuestFrame frame(ctx, base, 6336);
    const uint32_t sender = frame.Address(16), message = frame.Address(48), content = frame.Address(2144);
    const uint32_t network = Load32(kNetworkLinks);
    for (;;)
    {
        // One message from the first channel that has one
        int32_t length = 0;
        uint32_t channel = 0;
        for (; channel < kChannelCount; ++channel)
        {
            const uint32_t socket = Load32(network + kChannels + channel * 4);
            if (socket == 0)
                continue;
            length = int16_t(Call(ctx, base, network_socket_receive, socket, content, kMostBytes, sender));
            if (length > 0 && True(Call(ctx, base, address_is_set, sender)))
                break;
        }
        // Nothing more has come
        if (channel == kChannelCount)
            return ctx.r3.u32;
        // {from which channel, +4 (bool) .., +8 the sender, 20 bytes, .., +1568 ..}
        Store32(message, channel);
        Store8(message + 4, 0);
        for (uint32_t i = 0; i < 24; i += 4)
            Store32(message + 8 + i, 0);
        Store32(message + 1568, 0);
        Copy(message + 8, sender, 20);
        if (True(Call(ctx, base, link_unpack_packet, network, uint32_t(length), content, message)))
            Call(ctx, base, link_take_packet, network, message);
    }
})

// One step of everything that has to do with the network: the quality of the connection, sessions, files, friends, saved games, and so on. For all of
// them it is the same time: the clock stands still meanwhile.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208F2B8, network_services_update, {
    constexpr uint32_t kConsoleSize = 1592, kConsoleCount = 8;
    constexpr uint32_t kNewsSize = 0x2284, kNewsTime = 0x830E9FC8;
    constexpr uint32_t kAskedAt = 0x8296DF4C, kHasAsked = 0x8296DF50, kHalfSecond = 500;
    enum : uint32_t { kSearchBegins = 1, kSearchIsOver = 2, kSearchIsUseless = 3 };
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, loading_picture_update);
    // Without a network there is nothing to do
    if (Load8(kNetworkIsReady) == 0)
        return ctx.r3.u32;
    // Hold the clock
    Store8(kNetworkIsRead, 1);
    Store8(kClockIsHeld, 1);
    Store32(kHeldTime, Call(ctx, base, system_milliseconds));
    // The network of this console, and the sessions
    Call(ctx, base, network_settings_update);
    Call(ctx, base, network_quality_measure_update);
    Call(ctx, base, session_tracker_update);
    Call(ctx, base, online_cache_expire_entries);
    Call(ctx, base, online_files_update);
    Call(ctx, base, network_sessions_update);
    Call(ctx, base, remote_join_update);
    // What only goes on while there is a session of the game: its files and the steps from the lobby into a match and back
    if (Load8(kLifeCycle) != 0)
    {
        Call(ctx, base, network_files_update);
        Call(ctx, base, life_cycle_update, kLifeCycleState);
        if (Load32(0x82948FF0) == 0)
        {
            Call(ctx, base, network_speed_measure, 0x83093274u);
            Call(ctx, base, session_answer_update, 0x830932A0u);
            Call(ctx, base, session_answer_update, 0x83094678u);
        }
    }
    // Files, players and voices
    Call(ctx, base, online_map_list_step);
    Call(ctx, base, console_files_update);
    Call(ctx, base, user_files_update);
    Call(ctx, base, network_session_report_players);
    Call(ctx, base, player_files_send_changed);
    // The profiles of the players who are signed in
    for (uint32_t i = 0; i < kConsoleCount; ++i)
        if ((Load32(kSystemSessionFlags + i * kConsoleSize) & 1) != 0)
            Call(ctx, base, system_session_update, i);
    Call(ctx, base, signed_in_players_update);
    Call(ctx, base, voices_update);
    Call(ctx, base, network_saves_check_players);
    Call(ctx, base, user_files_note_signed_in);
    Call(ctx, base, session_check_shared_version);
    Call(ctx, base, network_saves_update);
    Call(ctx, base, jobs_mark_finished);
    Call(ctx, base, players_send_highest_skill);

    // A search that has begun makes no sense in a session of kind 0 or 5, and in one of kind 4 it is asked how it went
    if (Load32(kHistoryState) == kSearchBegins)
    {
        const uint32_t kind = Load16(Load32(kStatisticsRequest) + 6);
        if (kind == 0 || kind == 5)
            Store32(kHistoryState, kSearchIsUseless);
        else if (kind == 4)
            Store32(kHistoryState, True(Call(ctx, base, statistics_history_get, kHistoryValues)) ? kSearchIsOver : kSearchIsUseless);
    }
    // Requests to the online service: settings, friends, details about other players and their games
    Call(ctx, base, waiting_requests_start);
    if (Call(ctx, base, network_settings_get) != 0)
        Call(ctx, base, online_settings_step, ctx.r3.u32);
    Call(ctx, base, file_store_update, kWebCache);
    Call(ctx, base, network_service_update);
    Call(ctx, base, friend_choice_take);
    Call(ctx, base, game_details_request_update);
    Call(ctx, base, service_record_request_update);
    Call(ctx, base, presence_update, 0x830C8AD0u);
    Call(ctx, base, online_file_update, kFileTransfers);

    // Forgets news that are too old
    const uint32_t newsTime = Load32(kNewsTime), now = Now(ctx, base);
    if (int32_t(now - newsTime) > int32_t(Load32(kNetworkSettings)))
        Call(ctx, base, memory_fill, kDownloadSums, 0u, kNewsSize);
    Call(ctx, base, user_file_request_update, 0x827AC928u);
    Call(ctx, base, online_service_update, kServerConnections);
    // While a match's file is being worked on, a look at it every half second is enough
    if (Load8(kMatchFileState) != 0)
    {
        if (Call(ctx, base, system_milliseconds) > Load32(kAskedAt) + kHalfSecond)
            Store32(kAskedAt, Call(ctx, base, system_milliseconds));
        Store32(kHasAsked, 1);
    }
    else if (Load32(kHasAsked) != 0)
        Store32(kHasAsked, 0);
    // The clock goes on
    Store8(kClockIsHeld, 0);
    const uint32_t milliseconds = Call(ctx, base, system_milliseconds);
    Store32(kHeldTime, milliseconds);
    Store8(kNetworkIsRead, 0);
    return milliseconds;
})

// Does a wanted file have to be loaded again? Yes if the network has another version of it now.
//   In:  r3 the job (see wanted_file_step, 8208F7E8) {.., +264 where from: 1 or 2, .., +276 (bool) already read, +277 the sum over its content, ..,
//        +1640 state: 5 done, 7 not there}; r4 the file's name
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(8208FE00, wanted_file_is_old, {
    constexpr uint32_t kFrom = 264, kIsRead = 276, kSum = 277, kState = 1640;
    constexpr uint32_t kDone = 5, kNotThere = 7, kFiveMinutes = 300000;
    const uint32_t job = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t sum = frame.Address(0), nameCopy = frame.Address(32);
    const uint32_t files = Call(ctx, base, network_settings_get);
    if (files == 0 || Load8(job + kIsRead) != 0 || Load32(job + kFrom) == 0)
        return 0;
    const uint32_t known = Call(ctx, base, content_find_state, files, name), state = Load32(job + kState);
    if (known == kIsMissing)
    {
        // It isn't on the network any more
        const uint32_t from = Load32(job + kFrom);
        return (from == 1 && state == kDone) || (from == 2 && (state == kDone || state == kNotThere)) ? 1 : 0;
    }
    if (known != kIsListed || state != kDone)
        return 0;

    // Not more often than every five minutes
    const uint32_t now = Call(ctx, base, system_milliseconds);
    uint32_t askedAt = 0;
    if (Load32(files + 4) != 0)
    {
        Call(ctx, base, csstrncpy, nameCopy, name, kNameSize);
        Store8(nameCopy + kNameSize - 1, 0);
        if (const int32_t row = FindRow(ctx, base, files, nameCopy); row >= 0)
            askedAt = Load32(files + 12 + uint32_t(row) * 4);
    }
    if (int32_t(now) <= int32_t(askedAt + kFiveMinutes))
        return 0;
    // Enough time has gone by: is the sum over the network's file still the one of the copy here?
    if (!True(Call(ctx, base, network_file_get_sum, files, name, sum)))
        return 1;
    for (uint32_t i = 0; i < kSumSize; ++i)
        if (Load8(sum + i) != Load8(job + kSum + i))
            return 1;
    return 0;
})

// Looks up the sum over the content of a file on the network, which tells if a copy of it is still the right one.
//   In:  r3 the list of files; r4 the file's name; r5 where to put the sum, 20 bytes
//   Out: r3 (bool) it is known
// (name unconfirmed)
H3_REPLACE_INT(82090238, network_file_get_sum, {
    constexpr uint32_t kAskedFor = 0x434C, kAskedForSize = 108, kAskedForCount = 32;
    const uint32_t files = ctx.r3.u32, name = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t nameCopy = frame.Address(0);
    // A name has 80 letters at most, with a 0 at the end
    Call(ctx, base, csstrncpy, nameCopy, name, kNameSize);
    Store8(nameCopy + kNameSize - 1, 0);
    const int32_t now = int32_t(Call(ctx, base, system_milliseconds));
    const uint32_t known = Call(ctx, base, content_find_state, files, name);
    // It is in the list of all files: the sum stands behind the name
    if (known == kIsListed)
    {
        const int32_t row = FindRow(ctx, base, files, nameCopy);
        if (row < 0)
            return 0;
        Call(ctx, base, memory_copy, out, Load32(files + 4) + 4 + uint32_t(row) * kRowSize + kNameSize, kSumSize);
        return 1;
    }
    if (known != kWasAskedFor)
        return 0;
    // Or it was asked for on its own not long ago. An answer has a state (2 or 3: usable) and a time until which it is good
    for (uint32_t i = 0; i < kAskedForCount; ++i)
    {
        const uint32_t file = files + kAskedFor + i * kAskedForSize, state = Load32(file);
        if ((state != 2 && state != 3) || now > int32_t(Load32(file + 104)))
            continue;
        if (Call(ctx, base, game_strncmp, nameCopy, file + 4, kNameSize) != 0)
            continue;
        Call(ctx, base, memory_copy, out, file + 4 + kNameSize, kSumSize);
        return 1;
    }
    return 0;
})

// Finds the session for the part of the menus in which the player is.
//   In:  r3 where to put its address
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(820952D8, menu_session_find, {
    const uint32_t out = ctx.r3.u32, mode = Load8(kLifeCycle) != 0 ? Load32(kLifeCycleState) : 0;
    GuestFrame frame(ctx, base, 16);
    if ((mode >= 1 && mode <= 4) || (mode >= 7 && mode <= 13))
        return Call(ctx, base, party_session_find, out);
    if (mode >= 14 && mode <= 17)
        return Call(ctx, base, network_game_get_session, out);
    return 0;
})

// Tells which players may hear or see something that is only for the group of one player: everybody, or only those who came with that player.
//   In:  r3 which player
//   Out: r3 = one bit for each player, 16 at most
// (name unconfirmed)
H3_REPLACE_INT(82095390, player_get_group, {
    constexpr uint32_t kPlayers = 0x82809F28, kPlayerSize = 36, kPlayerCount = 16;  // {which member of the session, .., +16 bits: 1 takes part}
    constexpr uint32_t kMemberSize = 280;
    enum : uint32_t { kEverybody = 1, kSameGroup = 2 };
    const uint32_t player = ctx.r3.u32, isKnown = Load8(kVoicesAreReady);
    GuestFrame frame(ctx, base, 32);
    const auto TakesPart = [&](uint32_t which) { return isKnown != 0 && (Load8(kPlayers + which * kPlayerSize + 16) & 1) != 0; };
    if (!TakesPart(player))
        return 0;

    // The session, and in it the list of its members
    const uint32_t sessionAt = frame.Address(0);
    Store32(sessionAt, 0);
    uint32_t isThere = 0;
    if (const uint32_t which = Load32(kVoiceSessionKind); which == 1)
        isThere = Call(ctx, base, party_session_find, sessionAt);
    else if (which == 2)
        isThere = Call(ctx, base, network_game_get_session, sessionAt);
    if (!True(isThere))
        return 0;
    const uint32_t session = Load32(sessionAt), kind = Load32(session + 20);
    const uint32_t members = Load32(session + 0x679F8) != 0 && Load32(session + 40) != kNone ? session + 32 : 0;

    // Everybody who takes part, or only those with the same group (64 bits in the entry of a member) as the player
    uint32_t group = 0;
    if (kind == kEverybody)
    {
        for (uint32_t i = 0; i < kPlayerCount; ++i)
            if (TakesPart(i))
                group |= 1u << i;
    }
    else if (kind == kSameGroup)
    {
        const auto MemberOf = [&](uint32_t which) { return TakesPart(which) ? Load32(kPlayers + which * kPlayerSize) : kNone; };
        // Is this place in the session taken? One bit for each, from +36 on
        const auto IsMember = [&](uint32_t member) {
            return (Load32(members + (uint32_t(int32_t(member) >> 5) + 9) * 4) >> (member & 31) & 1) != 0;
        };
        const auto GroupOf = [&](uint32_t member) { return Load64(members + (member + 1) * kMemberSize); };
        const uint32_t own = MemberOf(player);
        if (!IsMember(own))
            return 0;
        for (uint32_t i = 0; i < kPlayerCount; ++i)
            if (TakesPart(i) && IsMember(MemberOf(i)) && GroupOf(own) == GroupOf(MemberOf(i)))
                group |= 1u << i;
    }
    return group;
})

// Is this a game with teams, or a lobby in which such a game was chosen?
//   In:  nothing
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(820957F0, game_or_lobby_has_teams, {
    constexpr uint32_t kInLobby = 2;
    GuestFrame frame(ctx, base, 16);
    if (True(Call(ctx, base, engine_has_teams)))
        return 1;
    // No game runs. Perhaps a kind of game has been chosen in a lobby already
    if (EngineOfMatch(ctx) == 0)
        return 0;
    const uint32_t game = TlsSlot(ctx, kGame) + 16;
    if (Load32(game) != kInLobby)
        return 0;
    // Two of the numbers stand for games with teams (what each number means isn't known)
    const uint32_t chosen = Load32(game + 552);
    return chosen == 7 || chosen == 10 ? 1 : 0;
})

// Copies all about a file that is wanted from the network, except its first word.
//   In:  r3 to; r4 from: see wanted_file_step (8208F7E8)
//   Out: r3 = to
// (name unconfirmed)
H3_REPLACE_INT(820958C8, wanted_file_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto CopyBytes = [&](uint32_t offset, uint32_t size) { Call(ctx, base, memory_copy, to + offset, from + offset, size); };
    // Text and numbers in the same pieces as in the original: names, the sum over the content, where from, where to
    CopyBytes(4, 272);
    Store8(to + 276, Load8(from + 276));
    CopyBytes(277, kSumSize);
    CopyBytes(300, 312);
    Store8(to + 612, Load8(from + 612));
    CopyBytes(613, 1024);
    Copy(to + 1640, from + 1640, 40);
    // The last 128 bytes one by one
    for (uint32_t i = 1680; i < 1808; ++i)
        Store8(to + i, Load8(from + i));
    return to;
})
