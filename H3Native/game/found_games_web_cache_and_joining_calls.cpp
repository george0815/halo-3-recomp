// Functions for games over the network: the list of games that others offer, files from the web and the place on the disk where they are
// kept, statistics for the online service, and who may join.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A3490, server_connection_mark_used);
H3_GAME_FUNCTION(823A3530, server_connection_end);
H3_GAME_FUNCTION(823A72D0, network_get_nat_type);
H3_GAME_FUNCTION(823A9298, text_print_16);
H3_GAME_FUNCTION(823B6E28, network_memory_free);
H3_GAME_FUNCTION(823C3070, wanted_file_construct);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C41F8, http_post_stream_construct);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CF860, session_admit_group);
H3_GAME_FUNCTION(823CFC80, network_session_has_waiting_peer);
H3_GAME_FUNCTION(823DD1C0, address_is_set);
H3_GAME_FUNCTION(823E5520, matchmaking_describe_match_while_gathering);
H3_GAME_FUNCTION(823E6408, matchmaking_describe_match_while_choosing);
H3_GAME_FUNCTION(823ED080, shared_join_data_ask);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(823FE5B8, system_session_exists);
H3_GAME_FUNCTION(82400B18, user_file_pair_construct);
H3_GAME_FUNCTION(82403068, found_games_construct);
H3_GAME_FUNCTION(82403278, found_games_dispose);
H3_GAME_FUNCTION(824032D8, found_games_get_state);
H3_GAME_FUNCTION(82403518, found_games_stop_queries);
H3_GAME_FUNCTION(824036F0, found_games_find);
H3_GAME_FUNCTION(82403770, found_games_is_bad);
H3_GAME_FUNCTION(824037F0, found_games_note_bad);
H3_GAME_FUNCTION(824042A0, web_request_free);
H3_GAME_FUNCTION(824052C0, web_cache_stop_entry);
H3_GAME_FUNCTION(824079E8, join_queue_check_all);
H3_GAME_FUNCTION(82407B58, session_send_kept_messages);
H3_GAME_FUNCTION(82408090, statistics_to_write_fill);
H3_GAME_FUNCTION(82408968, http_stream_construct);
H3_GAME_FUNCTION(82408B50, stream_end_current);
H3_GAME_FUNCTION(82408BD8, http_stream_update);
H3_GAME_FUNCTION(824091A8, http_head_read);
H3_GAME_FUNCTION(824231F8, match_rate_for_party);
H3_GAME_FUNCTION(82441F68, socket_close);
H3_GAME_FUNCTION(82441FE8, socket_receive);
H3_GAME_FUNCTION(82442260, socket_connect);
H3_GAME_FUNCTION(82446308, async_request_note_end);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(825A01B8, XUserReadStats);
H3_GAME_FUNCTION(82609B40, XNetQosRelease);
H3_GAME_FUNCTION(826BD9E8, XSessionArbitrationRegister);
H3_GAME_FUNCTION(826BDDD8, XSessionWriteStats);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Places in the game's memory
    constexpr uint32_t kWantedFileFunctions = 0x82044674;  // the functions of a file that is wanted from a server
    constexpr uint32_t kServerPartFunctions = 0x820451B0;
    constexpr uint32_t kStatsQueryFunctions = 0x82047100;  // the functions of a question about statistics
    constexpr uint32_t kStatsWriteFunctions = 0x82047124;  // the functions of the sending of statistics
    constexpr uint32_t kStatsTables = 0x8273A308;  // the service's number for each of our 99 tables of statistics
    constexpr uint32_t kStatsColumns = 0x8273A5B8;  // the service's number for each of our columns
    constexpr uint32_t kMostBadGames = 0x82808A5C;  // a setting, how many games may be remembered as bad
    constexpr uint32_t kMostQueries = 0x82808A70;  // a setting, how many questions may be under way
    constexpr uint32_t kIdleSeconds = 0x82808B7C;  // a setting, after how many seconds without input nobody seems to be there
    constexpr uint32_t kDownloads = 0x8280A3F8;  // the second one
    constexpr uint32_t kWebRequestNext = 0x8280A43C;  // +4 the one that must be finished first
    constexpr uint32_t kWebRequestSize = 0x8280A440;  // +8 how many bytes
    constexpr uint32_t kWebRequestBytes = 0x8280A444;  // +12 where they are
    constexpr uint32_t kHasJoinError = 0x8280A6C0;
    constexpr uint32_t kWaitingVersion = 0x8280A898;  // for which state of the session they were checked
    constexpr uint32_t kUserFilesAreReady = 0x828C446D;
    constexpr uint32_t kStatsAreReady = 0x828C4630;
    constexpr uint32_t kStatsWrites = 0x828C4648;
    constexpr uint32_t kNetworkReport = 0x830BB7E8;  // the sending of a report on how good this console's network is
    constexpr uint32_t kNetworkReportNumbers = 0x830BC278;  // the 192 bytes of figures that it sends
    constexpr uint32_t kGameSearchBegan = 0x830BC368;
    constexpr uint32_t kGameSearchTime = 0x830BF200;  // how many seconds it has run
    constexpr uint32_t kFoundKind = 0x830C8A04;
    constexpr uint32_t kFoundOwner = 0x830C8A0C;
    constexpr uint32_t kFoundBytes = 0x830C8A14;
    constexpr uint32_t kBadRoom = 0x830C8A20;
    constexpr uint32_t kQueriesAtOnce = 0x830C8A2C;
    constexpr uint32_t kGameQueries = 0x830C8A30;  // the questions to other consoles, 16 bytes each
}

// Sets up all that the console wants from the servers of the game's makers: its own file, those of its four users, the list of maps for online
// games, the texts about bans, and the report on its network.
// (name unconfirmed)
H3_REPLACE_INT(824009A0, user_files_construct, {
    constexpr uint32_t kSecondUser = 0x83096A38, kThirdUser = 0x83097A10, kFourthUser = 0x830989E8, kMapListJob = 0x830A2BD4,
        kMapListVersion = 0x830A3260,
        kMapListRoom = 0x830A3264, kMapListSeen = 0x830ABB08, kMapList = 0x830ABB0C, kMapListSize = 0x830ABB10, kConsoleFileJob = 0x830ABB14,
            kConsoleFileRoom = 0x830AC1A4,
        kBanTextsJob = 0x830ACA18, kBanTextsVersion = 0x830AD0A4, kBanTextsRoom = 0x830AD0A8, kBanTextsSeen = 0x830AF94C, kBanTexts = 0x830AF950,
            kBanTextsSize = 0x830AF954, kUserFileJobs = 0x830AF958, kNetworkReportRoom = 0x830BBE78;
    GuestFrame frame(ctx, base, 32);
    // Nothing is known yet about the console and its four users, 4056 bytes for each
    Store8(kUserFiles, 0);
    Store8(kUserFilesUsers, 0);
    Store8(kSecondUser, 0);
    Store8(kThirdUser, 0);
    Store8(kFourthUser, 0);
    // First the jobs that all users share. Each has room of its own for the file, which stands behind it
    Call(ctx, base, wanted_file_construct, kMapListJob, kMapListRoom, 0x88A1u);
    Store32(kMapListJob, kWantedFileFunctions);
    Store32(kMapList, 0);
    Store32(kMapListSize, 0);
    // A list is read again only when its file is another one than the one seen last
    Store32(kMapListSeen, Load32(kMapListVersion));
    Call(ctx, base, wanted_file_construct, kConsoleFileJob, kConsoleFileRoom, 2161u);
    Store32(kConsoleFileJob, kWantedFileFunctions);
    Call(ctx, base, wanted_file_construct, kBanTextsJob, kBanTextsRoom, 0x28A1u);
    Store32(kBanTextsJob, kWantedFileFunctions);
    Store32(kBanTexts, 0);
    Store32(kBanTextsSize, 0);
    Store32(kBanTextsSeen, Load32(kBanTextsVersion));
    // And two files for each of the four users: what the server says about the user, and whom the user has met lately
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, user_file_pair_construct, kUserFileJobs + i * 0x2FA4);
    Call(ctx, base, wanted_file_construct, kNetworkReport, kNetworkReportRoom, 1024u);
    Store32(kNetworkReport, kWantedFileFunctions);
    return kUserFiles;
})

// Makes the objects for the two files that belong to one user.
//   In:  r3 files: where they go
// (name unconfirmed)
H3_REPLACE_INT(82400B18, user_file_pair_construct, {
    const uint32_t files = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, wanted_file_construct, files, files + 1680, 2769u);
    Store32(files, kWantedFileFunctions);
    // The second file, in the same way
    const uint32_t second = files + 4452;
    Call(ctx, base, wanted_file_construct, second, files + 6132, 6049u);
    Store32(files + 12184, Load32(files + 6128));
    Store32(files + 12188, 0);
    Store32(files + 4452, kWantedFileFunctions);
    Store32(files + 12192, 0);
    return files;
})

// Forgets all that is known about the files of the console and its users. This happens when the network is started.
//   In:  nothing
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82400B98, user_files_initialize, {
    constexpr uint32_t kReportNames = 0x830999C0, kCameAt = 0x8309ABC0, kAskedAt = 0x8309ABC4, kMapListRetryKind = 0x830A3254,
        kConsoleFileJob = 0x830ABB14,
        kUserFileJobs = 0x830AF958, kRecentPlayersJobs = 0x830B0ABC, kRecentPlayersVersion = 0x830B1148, kRecentPlayersSeen = 0x830B28F0;
    GuestFrame frame(ctx, base, 32);
    Store8(kUserFiles, 0);
    // No bans, and the console's file has never come
    Store32(kUserFilesRights, 0);
    Store32(kUserFilesRightsMore, 0);
    Store32(kCameAt, 0);
    Store32(kAskedAt, 0);
    // For each of the four users
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        Call(ctx, base, memory_fill, user * 4056 + kUserFilesUsers, 0u, 4056u);
        const uint32_t offset = user * 0x2FA4;
        // End the getting of the user's two files, 12,196 bytes for both jobs together
        Call(ctx, base, wanted_file_end, offset + kUserFileJobs);
        Call(ctx, base, wanted_file_end, offset + kRecentPlayersJobs);
        Store32(kRecentPlayersSeen + offset, Load32(kRecentPlayersVersion + offset));
    }
    // 64 names of 72 bytes
    Call(ctx, base, memory_fill, kReportNames, 0u, 4608u);
    // 2: try again later, too, if there is no such file
    Store32(kMapListRetryKind, 2);
    Call(ctx, base, wanted_file_end, kConsoleFileJob);
    Store8(kUserFilesAreReady, 1);
    return 1;
})

// Tells whether a user isn't really playing: for some time the buttons or the sticks of the controller have stayed the same.
//   In:  r3 user: which of the four
//   Out: r3 = 1 if so; 0 if buttons and sticks have both changed lately, or if nothing is known about the user
// (name unconfirmed)
H3_REPLACE_INT(82400D30, user_is_idle, {
    const uint32_t user = ctx.r3.u32;
    constexpr uint32_t kButtonsSince = 0x830969EC, kSticksSince = 0x83096A2C;
    GuestFrame frame(ctx, base, 48);
    const uint32_t offset = user * 4056;
    if ((Load8(kUserFilesUsers + offset) & 1) == 0)
        return 0;
    // Since when are the sticks, or the buttons, as they are now?
    const auto HasRested = [&](uint32_t sinceAt) {
        const uint32_t since = Load32(sinceAt + offset);
        return int32_t(Now(ctx, base) - since) >= int32_t(Load32(kIdleSeconds) * 1000);
    };
    return HasRested(kSticksSince) || HasRested(kButtonsSince) ? 1 : 0;
})

// If the figures about this console's network have changed since they were sent, notes that they must be sent again.
//   In:  r3 unused: only given back
// (name unconfirmed)
H3_REPLACE_INT(82400F70, console_network_note_changes, {
    const uint32_t unused = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = unused;
    // Bit 16: a report waits already
    if ((uint32_t(Load8(kUserFiles)) & 0x10) != 0)
        return answer;
    const uint32_t settings = Load8(kLifeCycle) != 0 ? Load32(kConnectionWatcher) : 0;
    const uint32_t figures = settings + 0x21D40;
    uint32_t newFigure = figures;
    uint32_t oldFigure = kNetworkReportNumbers;
    uint32_t difference = 0;
    // Compare the 192 bytes with those of the last report
    do
    {
        difference = uint32_t(Load8(oldFigure)) - uint32_t(Load8(newFigure));
        newFigure = newFigure + 1;
        oldFigure = oldFigure + 1;
    } while (difference == 0 && oldFigure != kOnlineCache);
    // Others: give up the report that may still be under way, and begin a new one
    if (difference == 0)
        return answer;
    Call(ctx, base, wanted_file_end, kNetworkReport);
    const uint32_t copied = Call(ctx, base, memory_copy, kNetworkReportNumbers, figures, 192u);
    Store8(kUserFiles, uint32_t(Load8(kUserFiles)) | 16);
    return copied;
})

// Writes down the name and the number of each user who plays, one behind the other.
//   In:  r3 entries: room for four entries of 48 bytes {which user, +8 the account's number (64 bits), +16 the name}
//        r5 countAt: gets how many there are
// (name unconfirmed)
H3_REPLACE_INT(824025A8, users_get_names_and_numbers, {
    const uint32_t entries = ctx.r3.u32, countAt = ctx.r5.u32;
    constexpr uint32_t kUserAccounts = 0x83095A68, kUserNames = 0x83095A70;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, memory_fill, entries, 0u, 192u);
    uint32_t count = 0;
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        const uint32_t offset = user * 4056, entry = entries + count * 48;
        // Bit 0: this user is there
        if ((Load8(kUserFilesUsers + offset) & 1) == 0)
            continue;
        Store32(entry, user);
        // The name, 16 letters with its end
        for (uint32_t i = 0; i < 16; ++i)
        {
            const uint32_t letter = Load16(kUserNames + offset + i * 2);
            Store16(entry + 16 + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(entry + 46, 0);
        Store64(entry + 8, Load64(kUserAccounts + offset));
        ++count;
    }
    Store32(countAt, count);
    return entries;
})

// Tells whether a map is in the list of maps for online games. If it isn't, notes that this console may not play it online.
//   In:  r3 mapPath: the path of the map, 256 letters
//   Out: r3 = 1 if it is in the list, or if there is no list
// (name unconfirmed)
H3_REPLACE_INT(82402888, online_map_list_has, {
    constexpr uint32_t kListHasCome = 0x8309ABC8, kListFailed = 0x8309ABC9, kMapCount = 0x8309ABD0, kMapPaths = 0x8309ABD4;
    const uint32_t mapPath = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = 1;
    // Has the list come from the server? Without one every map is allowed
    if (Load8(kListHasCome) != 0 && Load8(kListFailed) == 0)
    {
        const uint32_t mapCount = Load32(kMapCount);
        answer = 0;
        if (int32_t(mapCount) > 0)
        {
            // 256 letters for each path
            for (uint32_t map = 0; int32_t(map) < int32_t(mapCount); ++map)
            {
                const uint32_t difference = CompareBytes(kMapPaths + map * 256, mapPath, 256);
                if (difference == 0)
                {
                    answer = 1;
                    break;
                }
            }
        }
        // Not in the list: bit 0 of the bans for all users, and tell the others about it
        if (!True(answer))
        {
            Store32(kUserFilesRights, Load32(kUserFilesRights) | 1);
            for (uint32_t user = 0; user != kNone; user = NextUser(user))
                Call(ctx, base, user_send_looks, user);
        }
    }
    return answer;
})

// Gives a game of the list of games nearby, if it is in use.
//   In:  r3 index: which place in the list
//   Out: r3 = the entry, or 0
H3_REPLACE_INT(82402B40, nearby_game_get_by_index, {
    const uint32_t index = ctx.r3.u32;
    if (int32_t(index) < 0)
        return 0;
    if (int32_t(index) >= int32_t(Load32(kNearbyCount)))
        return 0;
    const uint32_t servers = Load32(kNearbyGames);
    // 5120 bytes for each game: the first byte is 1 if it is in use; one with something at +58 isn't shown (what that is isn't
    // known)
    const uint32_t offset = index * 5120;
    const uint32_t entry = offset + servers;
    if (uint32_t(Load8(entry)) == 0 || Load16(entry + 58) != 0)
        return 0;
    return entry;
})

// Ends the search for games nearby or at the online service, notes how long it has run, and gives back the memory for the list.
//   In:  r3 first: only given back
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82402D88, game_search_dispose, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t where = Load32(kNearbyWhere);
    uint32_t leftover = 0;
    if (where >= 1)
    {
        leftover = first;
        // The online service
        if (where == 1)
        {
            const uint32_t beganAt = Load32(kGameSearchBegan);
            // What time is it? (The game can hold its clock)
            const uint32_t now = Now(ctx, base);
            const uint32_t flags = Load8(kOnlineSearch);
            const uint32_t milliseconds = now - beganAt;
            Store32(kGameSearchTime, uint32_t(int32_t(milliseconds) / 1000));
            if ((flags & 4) != 0)
                Store8(kOnlineSearch, flags & 0xFB);
            const uint32_t disposed = Call(ctx, base, found_games_dispose);
            Store8(kOnlineSearch, uint32_t(Load8(kOnlineSearch)) & ~1u);
            Store8(kOnlineSearchRuns, 0);
            leftover = disposed;
        }
    }
    else
    {
        // 0: a search in the local network only has to be switched off
        if (Load8(kLocalSearchRuns) != 0)
            Store8(kLocalSearchRuns, 0);
        leftover = first;
    }
    const uint32_t servers = Load32(kNearbyGames);
    // The list of servers
    if (servers == 0)
        return leftover;
    const uint32_t store = Load32(kNearbyMemory);
    const uint32_t freed = CallMethod(ctx, base, store, 4, servers);
    Store32(kNearbyGames, 0);
    Store32(kNearbyCount, 0);
    return freed;
})

// Notes that the game with a certain number can't be joined, and why, so that it isn't tried again.
//   In:  r3 gameNumber: the number, 8 bytes
//        r4 reason: why
//   Out: r3 = 1 if it is in the list
// (name unconfirmed)
H3_REPLACE_INT(82402F68, found_games_mark_bad, {
    const uint32_t gameNumber = ctx.r3.u32, reason = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t index = Call(ctx, base, found_games_find, kFoundGames, gameNumber);
    if (index == kNone)
        return 0;
    Call(ctx, base, found_games_note_bad, kFoundGames, index * 5224 + Load32(kFoundGameEntries), reason);
    return 1;
})

// Notes for the game with a certain number what is waited for before it can be joined.
//   In:  r3 gameNumber: the number, 8 bytes
//        r4 reason: what is waited for
//   Out: r3 = 1 if it is in the list
// (name unconfirmed)
H3_REPLACE_INT(82402FD8, found_games_note_wait, {
    const uint32_t gameNumber = ctx.r3.u32, reason = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t index = Call(ctx, base, found_games_find, kFoundGames, gameNumber);
    if (index == kNone)
        return 0;
    // Bit 8 of the game: something must happen first (+84 what)
    const uint32_t list = Load32(kFoundGameEntries);
    const uint32_t offset = index * 5224;
    const uint32_t game = offset + list;
    const uint32_t flags = Load8(game);
    // Only the first reason counts
    if ((flags & 8) != 0)
        return 1;
    Store32(game + 84, reason);
    Store8(game, flags | 8);
    Store8(kFoundGameBits, uint32_t(Load8(kFoundGameBits)) | 2);
    return 1;
})

// Empties the list of the games that others offer. There are no games, no questions under way and no memory.
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82403068, found_games_construct, {
    // No memory and no questions under way; the places for games are empty (none = -1), and so is the list of the bad ones
    Store32(kFoundGames, 0);
    Store32(kFoundGameCount, 0);
    Store32(kFoundBytes, 0);
    Store32(kFoundGameEntries, 0);
    Store32(kBadGameCount, 0);
    Store32(kBadRoom, 0);
    Store32(kBadGameRoom, 0);
    Store32(kBadGameNumbers, 0);
    // The questions to other consoles: none is under way. Each is {its number, the number of the connection, and two more words}
    Store32(kQueriesAtOnce, 0);
    for (uint32_t query = 0; query < 10; ++query)
    {
        const uint32_t queryAt = kGameQueries + query * 16;
        Store32(queryAt, kNone);
        Store32(queryAt + 4, kNone);
        Store32(queryAt + 8, 0);
        Store32(queryAt + 12, 0);
    }
    Store8(kFoundGameBits, 0);
    return 1;
})

// Takes memory for the list of up to 100 games, and for the numbers of the bad ones.
//   In:  r6 owner: for whom the list is
//   Out: r3 = 1 if there was enough memory
// (name unconfirmed)
H3_REPLACE_INT(82403198, found_games_initialize, {
    const uint32_t owner = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(kFoundGames, 1);
    Store32(kFoundOwner, owner);
    Store32(kFoundKind, 2);
    // How many questions to other consoles may be under way at once: a setting, but at least 2 and at most 10
    const uint32_t wanted = Load32(kMostQueries);
    uint32_t queries = 0;
    if (int32_t(wanted) <= 2)
    {
        queries = 2;
    }
    else if (int32_t(wanted) < 10)
        queries = wanted;
    else
        queries = 10;
    Store32(kQueriesAtOnce, queries);
    const uint32_t store = Load32(kNetworkHeap);
    // 522,400 bytes: 100 games of 5224 bytes each
    Store32(kFoundBytes, 0x7F8A0);
    const uint32_t games = Call(ctx, base, heap_get_or_make_room, store, 0x7F8A0u);
    // And 8 bytes, the number of the game, for each one that is remembered as bad
    const uint32_t mostBad = Load32(kMostBadGames);
    Store32(kFoundGameEntries, games);
    const uint32_t storeToo = Load32(kNetworkHeap);
    const uint32_t bytes = mostBad << 3;
    Store32(kBadGameRoom, bytes);
    Store32(kBadRoom, mostBad);
    const uint32_t badGames = Call(ctx, base, heap_get_or_make_room, storeToo, bytes);
    Store32(kBadGameNumbers, badGames);
    // Not enough memory: give back everything
    if (Load32(kFoundGameEntries) == 0 || badGames == 0)
    {
        Call(ctx, base, found_games_dispose);
        return 0;
    }
    Store8(kFoundGameBits, uint32_t(Load8(kFoundGameBits)) | 1);
    return 1;
})

// Stops all questions to other consoles, and gives back the memory of the list of games.
//   In:  nothing
// (name unconfirmed)
H3_REPLACE_INT(82403278, found_games_dispose, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Load32(kFoundGameEntries);
    if (list != 0)
        Call(ctx, base, network_memory_free, list);
    const uint32_t badList = Load32(kBadGameNumbers);
    if (badList != 0)
        Call(ctx, base, network_memory_free, badList);
    // Then nothing is under way any more, and the list is as good as new
    Call(ctx, base, found_games_stop_queries);
    return Call(ctx, base, found_games_construct);
})

// Tells what is known about one of the games: nothing yet, asked, answered, waiting, or bad.
//   In:  r4 index: which game
//        r5 state: filled in here: +0 the state (1 to 5), +4 why it is bad, +8 what is waited for
// (name unconfirmed)
H3_REPLACE_INT(824032D8, found_games_get_state, {
    const uint32_t index = ctx.r4.u32, state = ctx.r5.u32;
    const uint32_t list = Load32(kFoundGameEntries);
    const uint32_t offset = index * 5224;
    const uint32_t game = offset + list;
    const uint32_t flags = Load8(game);
    Store32(state, 0);
    Store32(state + 4, 0);
    Store32(state + 8, 0);
    // Bad
    if ((flags & 4) != 0)
    {
        Store32(state + 4, Load32(game + 88));
        Store32(state, 5);
        return ctx.r3.u32;
    }
    // Something must happen first
    if ((flags & 8) != 0)
    {
        Store32(state + 8, Load32(game + 84));
        Store32(state, 4);
        return ctx.r3.u32;
    }
    // No answer yet to the first question
    if (Load8(game + 92) == 0)
    {
        Store32(state, 1);
        return ctx.r3.u32;
    }
    Store32(state, (uint32_t(Load8(game + 93)) != 0 ? 1u : 0u) + 2);
    return ctx.r3.u32;
})

// Copies the description of a game that has answered: the name of its owner, how it is found, and what is played.
//   In:  r4 index: which game
//        r5 description: 5180 bytes, filled in here {the owner's name, +16 how it is found, 60 bytes, +76 8 numbers about the connection, +112
//        what is played, 5064 bytes, +5176 its points}
//   Out: r3 = 1 if it has answered both questions
// (name unconfirmed)
H3_REPLACE_INT(82403378, found_games_get_description, {
    const uint32_t index = ctx.r4.u32, description = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, found_games_get_state, kFoundGames, index, frame.Address(0));
    // State 3: both answers are there
    if (Load32(frame.Address(0)) != 3)
        return 0;
    const uint32_t list = Load32(kFoundGameEntries);
    const uint32_t offset = index * 5224;
    const uint32_t game = offset + list;
    // The owner's name, up to 15 letters
    Call(ctx, base, csstrncpy, description, game + 1, 16u);
    Store8(description + 15, 0);
    Call(ctx, base, memory_copy, description + 16, game + 24, 60u);
    Copy(description + 76, game + 108, 32);
    Call(ctx, base, memory_copy, description + 112, game + 144, 5064u);
    Store32(description + 5176, Load32(game + 5216));
    return 1;
})

// Stops all questions to other consoles that are under way, and empties the list of games.
// (name unconfirmed)
H3_REPLACE_INT(82403518, found_games_stop_queries, {
    GuestFrame frame(ctx, base, 64);
    // 10 places {+0 the number of the question, +4, +8 and +12}. Each question has a number in a table that all share
    for (uint32_t i = 0; i < 10; ++i)
    {
        const uint32_t query = kGameQueries + i * 16, handle = Load32(query), queries = Load32(kMeasurements);
        if (handle != kNone)
        {
            if (Load8(kMeasuringIsReady) != 0 && int32_t(uint32_t(uint16_t(handle))) < int32_t(Load32(queries + 56)))
            {
                const uint32_t entrySize = Load32(queries + 36);
                const uint32_t entries = Load32(queries + 68);
                const uint32_t offset = entrySize * uint32_t(uint16_t(handle));
                const uint32_t entry = offset + entries;
                const uint32_t stamp = SignedShort(entry);
                // Is it still the same one? Then tell the console's network to stop
                if (stamp != 0 && stamp == uint32_t(int32_t(handle) >> 16))
                {
                    // If the network has let go of it, the place in the table is free again
                    const uint32_t failure = Call(ctx, base, XNetQosRelease, Load32(entry + 8));
                    if (failure == 0)
                        Store32(entry + 8, 0);
                    Call(ctx, base, datum_delete, Load32(kMeasurements), handle);
                }
            }
            // Whatever became of it: this place asks nobody any more
            Store32(query + 8, 0);
            Store32(query + 12, 0);
            Store32(query, kNone);
            Store32(query + 4, kNone);
        }
    }
    // An empty list
    const uint32_t bytes = Load32(kFoundBytes);
    const uint32_t list = Load32(kFoundGameEntries);
    Store32(kFoundGameCount, 0);
    Call(ctx, base, memory_fill, list, 0u, bytes);
    return list;
})

// Adds a game to the list, if there is still room. One that is remembered as bad is marked at once.
//   In:  r4 owner: the name of its owner
//        r5 address: how it is found, 60 bytes; it begins with its number
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(82403600, found_games_add, {
    const uint32_t owner = ctx.r4.u32, address = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t count = Load32(kFoundGameCount);
    // Room for 100 games
    if (int32_t(count) >= 100)
        return 0;
    const uint32_t list = Load32(kFoundGameEntries);
    const uint32_t offset = count * 5224;
    const uint32_t game = offset + list;
    // Begin with everything 0
    Call(ctx, base, memory_fill, game, 0u, 5224u);
    Call(ctx, base, csstrncpy, game + 1, owner, 16u);
    Store8(game + 16, 0);
    Call(ctx, base, memory_copy, game + 24, address, 60u);
    Store32(game + 20, Load32(kFoundGameCount));
    Store32(game + 96, kNone);
    Store32(game + 100, kNone);
    const uint32_t isBad = Call(ctx, base, found_games_is_bad, kFoundGames, address);
    // It couldn't be joined before
    if (True(isBad))
    {
        const uint32_t flags = Load8(game);
        Store8(game, flags | 4);
        if (((flags | 4) & 4) != 0)
            Store32(game + 88, 9);
        Store8(game, ((flags | 4) & 0xFE) | 1);
        Store32(kFoundGameCount, Load32(kFoundGameCount) + 1);
        return 0;
    }
    const uint32_t flags2 = Load8(game);
    Store8(game, flags2 & 0xFB);
    if ((flags2 & 0) != 0)
        Store32(game + 88, 9);
    Store8(game, (flags2 & 0xFA) | 1);
    Store32(kFoundGameCount, Load32(kFoundGameCount) + 1);
    return 0;
})

// Finds the game with a certain number in the list.
//   In:  r4 gameNumber: the number, 8 bytes
//   Out: r3 = which one, or -1
// (name unconfirmed)
H3_REPLACE_INT(824036F0, found_games_find, {
    const uint32_t gameNumber = ctx.r4.u32;
    const uint32_t count = Load32(kFoundGameCount);
    if (int32_t(count) <= 0)
        return kNone;
    // 5224 bytes for each game; +24 is its number
    uint32_t idAt = Load32(kFoundGameEntries) + 24;
    // Compare the numbers of all games
    for (uint32_t index = 0; int32_t(index) < int32_t(count); ++index)
    {
        const uint32_t difference = CompareBytes(idAt, gameNumber, 8);
        if (difference == 0)
            return index;
        idAt = idAt + 5224;
    }
    return kNone;
})

// Tells whether a game is remembered as bad.
//   In:  r4 gameNumber: the number, 8 bytes
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(82403770, found_games_is_bad, {
    const uint32_t gameNumber = ctx.r4.u32;
    const uint32_t count = Load32(kBadGameCount);
    // Up to as many as the settings allow, 8 bytes for each
    if (int32_t(count) <= 0)
        return 0;
    uint32_t badNumber = Load32(kBadGameNumbers);
    // Compare it with all numbers that are remembered
    for (uint32_t index = 0; int32_t(index) < int32_t(count); ++index)
    {
        const uint32_t difference = CompareBytes(badNumber, gameNumber, 8);
        if (difference == 0)
            return 1;
        badNumber = badNumber + 8;
    }
    return 0;
})

// Marks a game as bad, and remembers its number for later searches.
//   In:  r3 firstGiven: only handed on or given back
//        r4 game: the game in the list
//        r5 reason: why
// (name unconfirmed)
H3_REPLACE_INT(824037F0, found_games_note_bad, {
    const uint32_t firstGiven = ctx.r3.u32, game = ctx.r4.u32, reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if ((uint32_t(Load8(game)) & 4) != 0)
        return firstGiven;
    const uint32_t gameNumber = game + 24;
    const uint32_t isKnown = Call(ctx, base, found_games_is_bad, kFoundGames, gameNumber);
    if (!True(isKnown))
    {
        const uint32_t count = Load32(kBadGameCount);
        // Only while there is room
        if (int32_t(count) < int32_t(Load32(kBadRoom)))
        {
            // Copy eight bytes
            CopyBytes((count << 3) + Load32(kBadGameNumbers), gameNumber, 8);
            Store32(kBadGameCount, Load32(kBadGameCount) + 1);
        }
    }
    const uint32_t flags = Load8(game);
    Store32(game + 88, reason);
    Store8(game, flags | 4);
    Store8(kFoundGameBits, uint32_t(Load8(kFoundGameBits)) | 2);
    return isKnown;
})

// Chooses the games that are asked next. Each game is asked two things: first how good the connection to it is, then what is played there.
//   In:  r4 stage: 0 or 1: which question
//        r5 chosenGames: the numbers of the games, filled in here
//        r7 countAt: where the number of games goes
// (name unconfirmed)
H3_REPLACE_INT(824038A0, found_games_choose_next_queries, {
    const uint32_t stage = ctx.r4.u32, chosenGames = ctx.r5.u32, countAt = ctx.r7.u32;
    // 64 at once for the first question, as many as the settings say for the second one
    const uint32_t most = stage == 0 ? 64u : stage == 1 ? Load32(kSearchMostAsked) : 0u;
    const uint32_t count = Load32(kFoundGameCount), games = Load32(kFoundGameEntries);
    uint32_t found = 0;
    // Look at each game {+0 bits, .., +92 and +93 (bytes) which question has been answered, +96 the question that is under way}
    for (uint32_t position = 0; int32_t(position) < int32_t(count); ++position)
    {
        const uint32_t game = games + position * 5224, flags = Load8(game);
        // Not one that is being asked just now, nor a bad or waiting one
        if (Load32(game + 96) != kNone || (flags & 4) != 0 || (flags & 8) != 0)
            continue;
        if (int32_t(found) >= int32_t(most) || found >= 64)
            break;
        bool isWanted = Load8(game + stage + 92) == 0;
        // The second question only for those that have answered the first. With bit 2 it is asked again
        if (stage == 1)
            isWanted = (isWanted || (flags & 2) != 0) && Load8(game + 92) != 0;
        if (isWanted)
        {
            Store32(chosenGames + found * 4, position);
            ++found;
        }
    }
    Store32(countAt, found);
    return count;
})

// Says which of two games comes first in the list: first the ones that have an answer, then the ones with more points.
//   In:  r3 one: the first game (+5212 has an answer, +5216 its points)
//        r4 other: the second one
//   Out: r3 = -1 if the first one is better, 1 if the other one, 0 if they are equal
// (name unconfirmed)
H3_REPLACE_INT(824040F0, found_games_compare, {
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32;
    const uint32_t hasAnswer = Load8(one + 5212);
    // Neither or only the other one has an answer
    if (hasAnswer == 0)
    {
        if (Load8(other + 5212) == 0)
            return 0;
        if (Load8(other + 5212) != 0)
            return 1;
        const uint32_t points = Load32(one + 5216);
        const uint32_t otherPoints = Load32(other + 5216);
        if (points == otherPoints)
            return 0;
        if (int32_t(points) > int32_t(otherPoints))
            return kNone;
        // Only the other one has an answer
        return 1;
    }
    if (Load8(other + 5212) == 0)
        return kNone;
    // Both have one
    const uint32_t points = Load32(one + 5216);
    const uint32_t otherPoints = Load32(other + 5216);
    if (points == otherPoints)
        return 0;
    if (int32_t(points) > int32_t(otherPoints))
        return kNone;
    return 1;
})

// Ends a piece of work with a web server and frees its place. If another piece was waiting for it, that one is ended, too.
//   In:  r3 index: which place
//        r4 reason: how it ended
// (name unconfirmed)
H3_REPLACE_INT(824042A0, web_request_free, {
    const uint32_t index = ctx.r3.u32, reason = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // 20 bytes for each place {the request, +4 which one comes after it, +8 how large, +12 where the bytes are}
    const uint32_t offset = index * 20, request = Load32(kWebRequests + offset);
    if (request == 0)
        return 0;
    uint32_t result = Call(ctx, base, async_request_note_end, request, reason);
    // Kind 4 is done in several steps, and +32 says which one comes next. This was the last one
    const uint32_t requestNow = Load32(kWebRequests + offset);
    if (Load16(requestNow + 8) == 4 && Load32(requestNow + 32) == kNone)
    {
        // (The original would end the next step here, too, but there is never one)
        result = kNone;
        // Its place is free now
        if (Load32(requestNow + 36) != 0)
        {
            Store32(requestNow + 36, 0);
            Store32(requestNow + 40, 0);
        }
    }
    Store32(kWebRequests + offset, 0);
    Store32(kWebRequestSize + offset, 0);
    Store32(kWebRequestBytes + offset, 0);
    Store32(kWebRequestNext + offset, kNone);
    // Take it out of both rows of what waits, and move the ones behind it up
    for (const uint32_t row : {kWebWaiting, kDownloads})
    {
        for (uint32_t position = 0; position < 16; ++position)
        {
            const uint32_t entry = row + position * 4;
            if (Load32(entry) == index)
                Store32(entry, kNone);
            if (position > 0 && Load32(entry - 4) == kNone)
            {
                const uint32_t moved = Load32(entry);
                Store32(entry, kNone);
                Store32(entry - 4, moved);
            }
        }
    }
    return result;
})

// Empties the lists of requests to web servers.
// (name unconfirmed)
H3_REPLACE_INT(824043A8, web_requests_reset, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, kWebWaiting, kNone, 128u);
    // 32 places for requests {the request, +4 which one comes after it, +8 how large, +12 where the bytes are}
    for (uint32_t i = 0; i < 32; ++i)
    {
        const uint32_t entry = kWebRequests + i * 20;
        Store32(entry, 0);
        Store32(entry + 4, kNone);
        Store32(entry + 8, 0);
        Store32(entry + 12, 0);
    }
    return kWebWaiting;
})

// Puts a request with something to send into the list, if there is a free place.
//   In:  r3 request: the request (+8 its kind)
//        r4 bytes: what is sent
//        r5 size: how many bytes
//   Out: r3 = which place it has, or -1
// (name unconfirmed)
H3_REPLACE_INT(82404410, web_request_add_upload, {
    const uint32_t request = ctx.r3.u32, bytes = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // A free place for it: 0 is free. There are 32
    uint32_t slot = 0;
    while (slot < 32 && Load32(kWebRequests + slot * 20) != 0)
        ++slot;
    // And a free place in the row of what waits: here -1 is free. There are 16
    uint32_t position = 0;
    while (position < 16 && Load32(kWebWaiting + position * 4) != kNone)
        ++position;
    // What kind of thing is sent? Two kinds begin with a checksum of their contents
    const uint32_t kind = SignedShort(request + 8);
    if (kind == 1 || kind == 2)
    {
        Store32(bytes, kNone);
        const uint32_t checksum = Call(ctx, base, crc_checksum_buffer, kNone, bytes, size);
        Store32(bytes, checksum);
    }
    if (slot == 32)
        return kNone;
    if (position == 16)
        return slot;
    // Write it down
    Store32(kWebWaiting + position * 4, slot);
    const uint32_t offset = slot * 20;
    Store32(kWebRequests + offset, request);
    Store32(kWebRequestSize + offset, size);
    Store32(kWebRequestBytes + offset, bytes);
    Store32(kWebRequestNext + offset, kNone);
    return slot;
})

// Puts a request for something from a web server into the list, if there is a free place.
//   In:  r3 the request
//        r4 bytes: where the answer goes
//        r5 size: how much room there is
//   Out: r3 = which place it has, or -1
// (name unconfirmed)
H3_REPLACE_INT(82404538, web_request_add_download, {
    const uint32_t request = ctx.r3.u32, bytes = ctx.r4.u32, size = ctx.r5.u32;
    // A free place for it: 0 is free. There are 32
    uint32_t slot = 0;
    while (slot < 32 && Load32(kWebRequests + slot * 20) != 0)
        ++slot;
    // And a free place in the row of what waits: here -1 is free. There are 16
    uint32_t position = 0;
    while (position < 16 && Load32(kDownloads + position * 4) != kNone)
        ++position;
    if (slot == 32)
        return kNone;
    if (position == 16)
        return slot;
    // Write it down
    Store32(kDownloads + position * 4, slot);
    const uint32_t offset = slot * 20;
    Store32(kWebRequests + offset, request);
    Store32(kWebRequestNext + offset, kNone);
    Store32(kWebRequestSize + offset, size);
    Store32(kWebRequestBytes + offset, bytes);
    return slot;
})

// Somebody doesn't need a file from the web cache any more: ends what is still under way for it.
//   In:  r3 cache: the web cache: files from the web that are kept on the disk
//        r4 file: its number
// (name unconfirmed)
H3_REPLACE_INT(82405030, web_cache_release_file, {
    const uint32_t cache = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 50u);
    // Which of the 128 entries is it?
    if (Load8(cache) != 0)
    {
        for (uint32_t entry = 0; entry < 128; ++entry)
        {
            const uint32_t fileNumber = cache + 16 + entry * 180;
            if (Load32(fileNumber) != file)
                continue;
            Call(ctx, base, web_cache_stop_entry, cache, entry);
            return Call(ctx, base, lock_release, 50u);
        }
    }
    return Call(ctx, base, lock_release, 50u);
})

// Ends what is under way for a file of the web cache, and marks its entry as free.
//   In:  r3 cache: the web cache
//        r4 index: which entry
// (name unconfirmed)
H3_REPLACE_INT(824052C0, web_cache_stop_entry, {
    constexpr uint32_t kNumberIsSet = 0x82084F90;
    const uint32_t cache = ctx.r3.u32, index = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t offset = index * 180;
    const uint32_t entry = offset + cache;
    // Something is under way: wait until it is done
    if (Load32(entry + 20) != kNone)
    {
        const uint32_t waited = Call(ctx, base, wait_until_done, entry + 28, kNumberIsSet, 1u);
        const uint32_t state = Load32(entry + 12);
        Store32(entry + 20, kNone);
        // +12 is the state of the entry: 0 free, 2 the file is there
        Store32(entry + 12, 0);
        if (state != 2)
            return waited;
        Store32(entry + 40, 0);
        return waited;
    }
    Store32(entry + 12, 0);
    return cache;
})

// Reads the list of the files in the web cache from the disk. A damaged list is not used at all.
//   In:  r3 cache: the web cache, 180 bytes for each of 128 files; +12 the state of the entry, +44 what the list says
//   Out: r3 = 1 if the list was good
// (name unconfirmed)
H3_REPLACE_INT(824054E8, web_cache_read_directory, {
    constexpr uint32_t kTextCache1WebcacheDir001 = 0x82046D7C;
    constexpr uint32_t kEntries = 128, kEntryBytes = 180, kIsUsedAt = 12, kDescriptionAt = 44;  // of the web cache
    constexpr uint32_t kDescriptionBytes = 148, kChecksumAt = 104, kChecksumLetters = 40;       // of a file in the list
    const uint32_t cache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t numberAt = frame.Address(0), path = frame.Address(16);
    // Nothing is there yet
    for (uint32_t i = 0; i < kEntries; ++i)
        Store32(cache + i * kEntryBytes + kIsUsedAt, 0);
    // The list is a file of its own
    Store8(path, 0);
    Call(ctx, base, memory_fill, path + 1, 0u, 271u);
    Call(ctx, base, file_reference_make, path, kTextCache1WebcacheDir001, 0u);
    if (!True(Call(ctx, base, file_exists, path)) || !True(Call(ctx, base, file_open, path, 1u, numberAt)))
        return 0;

    const auto Read = [&](uint32_t bytes, uint32_t to) { return True(Call(ctx, base, file_read_bytes, path, bytes, 1u, to)); };
    // The name of a file on the disk is its checksum: 40 letters, only 0 to 9 and a to f, and then the end of the text
    const auto IsChecksum = [](uint32_t letters) {
        bool isGood = Load8(letters + kChecksumLetters) == 0;
        for (uint32_t i = 0; i < kChecksumLetters; ++i)
        {
            const uint32_t letter = Load8(letters + i);
            isGood = isGood && ((letter >= '0' && letter <= '9') || (letter >= 'a' && letter <= 'f'));
        }
        return isGood;
    };
    const auto ReadList = [&] {
        // It must at least have the count in front, four bytes, and the count must fit to the size
        if (!True(Call(ctx, base, file_get_size_by_name, path, numberAt)) || Load32(numberAt) < 4)
            return false;
        const uint32_t size = Load32(numberAt);
        Store32(numberAt, 0);
        if (!Read(4, numberAt))
            return false;
        const uint32_t count = Load32(numberAt);
        if (int32_t(count) > int32_t(kEntries) || count * kDescriptionBytes + 4 > size)
            return false;
        // One description for each file. As soon as one is bad, the whole list isn't used
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        {
            const uint32_t entry = cache + i * kEntryBytes, description = entry + kDescriptionAt;
            Store32(entry + kIsUsedAt, 0);
            if (!Read(kDescriptionBytes, description))
                return false;
            // The two texts must end where their room ends
            Store8(description + 79, 0);
            Store8(description + kChecksumAt + kChecksumLetters, 0);
            if (!IsChecksum(description + kChecksumAt))
                return false;
            Store32(entry + kIsUsedAt, 1);
        }
        return true;
    };
    const bool isGood = ReadList();
    Call(ctx, base, file_close, path);
    return isGood ? 1 : 0;
})

// Deletes all files in the folder of the web cache that its list doesn't know.
//   In:  r3 cache: the web cache
// (name unconfirmed)
H3_REPLACE_INT(824057C8, web_cache_delete_strange_files, {
    const uint32_t cache = ctx.r3.u32;
    constexpr uint32_t kAnyFile = 0x8203BAF8, kFolder = 0x82046D68, kNameOfList = 0x82046DA0;
    constexpr uint32_t kNameLetters = 40, kPlaces = 128, kPlaceBytes = 180;
    GuestFrame frame(ctx, base, 1808);
    // The name of the file, and a copy of it with 40 letters at most
    const uint32_t wholeName = frame.Address(320), name = frame.Address(0), file = frame.Address(48), search = frame.Address(848);
    // A good name has exactly 40 letters, only 0 to 9 and a to f
    const auto IsGoodName = [&] {
        uint32_t length = 0, wholeLength = 0;
        while (length <= kNameLetters && Load8(name + length) != 0)
            ++length;
        while (Load8(wholeName + wholeLength) != 0)
            ++wholeLength;
        bool isGood = Load8(name + kNameLetters) == 0 && length == wholeLength;
        for (uint32_t i = 0; i < kNameLetters; ++i)
        {
            const uint32_t letter = Load8(name + i);
            isGood = isGood && ((letter >= '0' && letter <= '9') || (letter >= 'a' && letter <= 'f'));
        }
        return isGood;
    };
    // The list has 128 places {.., +12 it is in use, .., +148 the name of its file}
    const auto IsInList = [&] {
        for (uint32_t i = 0; i < kPlaces; ++i)
        {
            const uint32_t place = cache + i * kPlaceBytes;
            if (Load32(place + 12) != 0 && Call(ctx, base, game_strncmp, name, place + 148, kNameLetters + 1) == 0)
                return true;
        }
        return false;
    };
    Call(ctx, base, file_reference_make, frame.Address(576), kFolder, 1u);
    Call(ctx, base, file_search_begin, search, 0u, frame.Address(576), kAnyFile);
    while (True(Call(ctx, base, file_search_next, search, file, 0u)))
    {
        Store8(name, 0);
        Call(ctx, base, file_reference_get_path, file, 12u, wholeName);
        Call(ctx, base, csstrncpy, name, wholeName, kNameLetters + 1);
        Store8(name + kNameLetters, 0);
        // The list itself stays, and what is in it
        if (Call(ctx, base, game_strncmp, name, kNameOfList, kNameLetters + 1) != 0 && !(IsGoodName() && IsInList()))
            Call(ctx, base, file_delete, file);
    }
    return Call(ctx, base, file_search_end, search);
})

// Makes the object that sends files to a web server, with up to 32 fields as in a form on a web page.
//   In:  r3 upload: the object
//        r4 owner: to whom it belongs
// (name unconfirmed)
H3_REPLACE_INT(824061F8, upload_construct, {
    constexpr uint32_t kTextTextPlain = 0x8204509C, kTextBlob = 0x820450A8;
    const uint32_t upload = ctx.r3.u32, owner = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(upload, owner);
    Store32(upload + 8, 0);
    // Each field is plain text or a file called "blob"
    for (uint32_t i = 0; i < 32; ++i)
    {
        const uint32_t field = upload + 1627 + i * 1656;
        // No name, no kind and no contents yet
        Store32(field - 1611, 0);
        Store32(field - 1607, 0);
        Store8(field - 1603, 0);
        Store32(field - 1347, 0);
        Store8(field - 1343, 0);
        Store8(field - 1322, 0);
        // The usual name of a file and the usual kind of contents
        Store32(field - 295, 0);
        Call(ctx, base, csstrncpy, field - 291, kTextTextPlain, 32u);
        Store8(field - 260, 0);
        Call(ctx, base, csstrncpy, field - 259, kTextBlob, 260u);
        // Nothing has been sent of it
        Store8(field, 0);
        Store32(field + 1, 0);
        Store32(field + 5, 0);
        Store32(field + 9, 0);
        Store32(field + 13, 0);
        Store32(field + 29, 0);
        Store32(field + 33, 0);
        Store32(field + 37, 0);
    }
    Store32(upload + 53004, kNone);
    // Its connection, and where the answer goes
    Call(ctx, base, http_stream_construct, upload + 0xCF18);
    Store8(upload + 57212, 0);
    Store8(upload + 57468, 0);
    Store32(upload + 59004, 0);
    Store8(upload + 59008, 0);
    Store32(upload + 60032, 0);
    Store32(upload + 57208, kServerPartFunctions);
    Call(ctx, base, http_post_stream_construct, upload + 0xEA84);
    return upload;
})

// Takes the next part of the answer of a web server.
//   In:  r3 upload: the object that sends files
//        r4 buffer: where the bytes go
//        r5 room: how many bytes fit
//        r6 sizeAt: where their number goes
//        r7 isDoneAt: 1 goes there when that was all
//        r8 statusAt: where the server's status goes (200 is good)
//   Out: r3 = 0 if the connection broke
// (name unconfirmed)
H3_REPLACE_INT(82406838, upload_take_answer, {
    const uint32_t upload = ctx.r3.u32, buffer = ctx.r4.u32, room = ctx.r5.u32, sizeAt = ctx.r6.u32, isDoneAt = ctx.r7.u32, statusAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t stateNow = Load32(upload + 57204);
    // While it is open, use a little time for the connections
    if (stateNow == 2 || stateNow == 3 || stateNow == 4)
    {
        // (So that the connection isn't taken for one that nobody uses)
        Call(ctx, base, server_connection_mark_used, kServerConnections, Load32(upload + 53004));
    }
    Store32(sizeAt, 0);
    Store8(isDoneAt, 0);
    if (int32_t(room) <= 0)
        return 1;
    // Goes in: how much room there is. Comes back: how many bytes there were
    Store32(frame.Address(0), room);
    const uint32_t isGood = Call(ctx, base, http_stream_update, upload + 0xCF18, isDoneAt, buffer, frame.Address(0), statusAt);
    if (!True(isGood))
        return 0;
    const uint32_t isDone = Load8(isDoneAt);
    Store32(sizeAt, Load32(frame.Address(0)));
    // That was all: close it
    if (isDone != 0)
    {
        Call(ctx, base, server_connection_end, kServerConnections, Load32(upload + 53004), 1u);
        Store32(upload + 53004, kNone);
    }
    return 1;
})

// This console doesn't want to join another session any more: forgets the error, or tells its own group that nothing is to be joined.
//   In:  r3 firstGiven: only handed on or given back
// (name unconfirmed)
H3_REPLACE_INT(82406D00, remote_join_cancel, {
    const uint32_t firstGiven = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t group = Load8(kLifeCycle) != 0 ? Load32(kPartySession) : 0;
    if (Load32(kHasJoinError) != 0)
    {
        Store32(kJoinError, 0);
        Store32(kHasJoinError, 0);
        return firstGiven;
    }
    const uint32_t state = Load32(group + 424440);
    // The group must be there, and this console must lead it
    if (state < 4 || state >= 10)
        return firstGiven;
    uint32_t isLeader = 0;
    if (Load32(group + 40) != kNone)
        isLeader = ((Load32(group + 44) - Load32(group + 19092)) == 0 ? 1u : 0u);
    if (!True(isLeader))
        return firstGiven;
    // An empty description means: join nothing
    SetToZero(frame.Address(0), 104);
    return Call(ctx, base, shared_join_data_ask, group + 0x65818, frame.Address(0));
})

// Chooses the message to show when joining a game has failed.
//   In:  r3 isAlone: 1 when only this console wanted to join
//        r4 group: the group that wanted to join
//        r5 reason: why it failed
//   Out: r3 = the number of the message
// (name unconfirmed)
H3_REPLACE_INT(82406FC0, join_failure_get_message, {
    const uint32_t isAlone = ctx.r3.u32, group = ctx.r4.u32, reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    if (reason == 0 || reason == 3 || reason == 10 || reason == 14 || reason == 15 || reason == 23)
        return 7;
    if (reason == 1 || reason == 6 || reason == 8 || reason == 11 || reason == 12 || reason == 13 || reason == 16 || reason == 17
        || reason == 19 || reason == 21 || reason == 22 || reason == 27)
        return 2;
    // Most reasons have a message of their own
    if (reason != 2)
    {
        // The others are the numbers of the message in the game's list of texts
        if (reason == 4 || reason == 9 || reason == 24)
            return 3;
        if (reason == 5)
            return 5;
        if (reason == 7)
            return 4;
        if (reason == 18)
            return 6;
        if (reason == 20)
            return 16;
        if (reason == 25)
            return 8;
        if (reason == 26)
            return 9;
        if (reason == 28)
            return 17;
        if (reason == 29)
            return 18;
        // For any other reason: a message that says nothing special
        return 19;
    }
    // Reason 2, no connection: often the own router is to blame (its "NAT type"), or that of somebody in the group
    if (True(isAlone) || group == 0 || Load32(group + 64) == 1)
    {
        const uint32_t natType = Call(ctx, base, network_get_nat_type);
        if (natType == 2)
            return 11;
        if (natType == 3)
            return 12;
        return 10;
    }
    const uint32_t peers = group + 32;
    const uint32_t firstPeer = Call(ctx, base, bit_vector16_first_set, peers);
    // Who in the group has the worst one?
    if (firstPeer == kNone)
        return 13;
    uint32_t worst = 1;
    for (uint32_t peer = firstPeer; peer != kNone; peer = Call(ctx, base, bit_vector16_next_set, peers, peer))
    {
        // 1 is open, 2 is moderate, 3 is strict: the higher, the harder it is to connect
        const uint32_t peerNatType = Load32(peer * 280 + peers + 232);
        if (int32_t(peerNatType) > int32_t(worst))
            worst = peerNatType;
    }
    // Say which kind it is, if it isn't open
    if (worst == 2)
        return 14;
    if (worst == 3)
        return 15;
    return 13;
})

// Lets the next one of the groups that wait to join into the session, if the session is ready for it.
//   In:  nothing
//   Out: r3 = 1 if somebody was let in, or still has to come in
// (name unconfirmed)
H3_REPLACE_INT(824073D8, join_queue_admit_next, {
    // Which session do the waiting ones want to join?
    constexpr uint32_t kParty = 1, kMatchInTheMaking = 3;
    constexpr uint32_t kGroupBytes = 2208, kAddressAt = 24, kPointsAt = 2200;  // of a group that waits
    GuestFrame frame(ctx, base, 80);
    const uint32_t target = Load32(kMessagesAreKept), waitingCount = Load32(kJoinRequestCount);
    const bool isNetworkReady = Load8(kLifeCycle) != 0;
    uint32_t session = 0, watcher = 0;
    if (isNetworkReady)
    {
        session = target == kParty ? Load32(kPartySession) : target == kMatchInTheMaking ? Load32(kThirdSession) : 0;
        watcher = Load32(kConnectionWatcher);
    }
    if (session == 0)
        return 0;
    // The states 4 to 9 of a session: it is there. Only the console that leads it lets others in
    const uint32_t state = Load32(session + 424440);
    const auto IsLedHere = [&] { return state >= 4 && state < 10 && True(Call(ctx, base, session_is_host, session)); };
    if (waitingCount != 0 && !IsLedHere())
    {
        // It has something to tell those who wait
        Call(ctx, base, session_send_kept_messages);
        return 0;
    }
    // In the states 7 to 9 nobody can come in either
    if (!IsLedHere() || state >= 7)
        return 0;

    // One after the other: as long as somebody is still on the way in, the next one waits. And the session must be open for new consoles
    const uint32_t isOneComing = Call(ctx, base, network_session_has_waiting_peer, session);
    const bool isOpen = watcher != 0 && Load32(watcher + 138752) == 0;
    if (True(isOneComing) || !isOpen || waitingCount == 0)
        return isOneComing;
    // The session has changed since they were checked: check them all again
    if (target == kMatchInTheMaking && Load32(session + 64) != Load32(kWaitingVersion))
    {
        Call(ctx, base, join_queue_check_all, session + 32);
        if (Load32(kJoinRequestCount) == 0)
            return isOneComing;
    }

    // The party simply takes the first one, a match the one with the most points
    uint32_t chosen = kJoinRequests;
    if (Load32(kMessagesAreKept) == kMatchInTheMaking)
    {
        chosen = 0;
        int32_t mostPoints = -1;
        const int32_t count = int32_t(Load32(kJoinRequestCount));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t group = kJoinRequests + uint32_t(i) * kGroupBytes;
            const int32_t points = int32_t(Load32(group + kPointsAt));
            if (points <= mostPoints)
                continue;
            chosen = group;
            mostPoints = points;
        }
        if (chosen == 0)
            return isOneComing;
    }
    Call(ctx, base, session_admit_group, session, chosen + kAddressAt, chosen);
    // The last one of the list takes the place that is free now
    Call(ctx, base, memory_copy, chosen, kJoinRequests + (Load32(kJoinRequestCount) - 1) * kGroupBytes, kGroupBytes);
    Store32(kJoinRequestCount, Load32(kJoinRequestCount) - 1);
    return 1;
})

// Checks all groups that wait to join once more, because the session has changed: who doesn't fit any more is sent away, the others get points for
// how well they fit.
//   In:  r3 peers: the consoles of the session {.., +32 how often it has changed}
// (name unconfirmed)
H3_REPLACE_INT(824079E8, join_queue_check_all, {
    const uint32_t peers = ctx.r3.u32;
    constexpr uint32_t kRequestBytes = 2208, kNoMoreRoom = 7;
    GuestFrame frame(ctx, base, 352);
    const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kThirdSession) : 0;
    const uint32_t points = frame.Address(0), news = frame.Address(8), description = frame.Address(32);
    // Which game is it? Two states can tell: 10 gathers the players, 11 chooses the match
    uint32_t hasDescription = 0;
    if (Load8(kLifeCycle) != 0)
    {
        const uint32_t lobbyState = Load32(kLifeCycleState);
        if (lobbyState == 10)
            hasDescription = Call(ctx, base, matchmaking_describe_match_while_gathering, kStateFindAndAssemble, description);
        else if (lobbyState == 11)
            hasDescription = Call(ctx, base, matchmaking_describe_match_while_choosing, kStateAssembleMatch, description);
    }
    // One waiting group after the other {.., +1976 what the group is like, .., +2200 its points}. They begin 2200 bytes before the first points
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kJoinRequestCount));)
    {
        const uint32_t request = kJoinRequestSecondEnd - 2200 + i * kRequestBytes;
        Store32(points, 0);
        // How well does it fit? 0 not at all, 1 without points, 2 with the points that were worked out
        const uint32_t fit = True(hasDescription) ? Call(ctx, base, match_rate_for_party, description, request + 1976, points) : 1;
        if (fit != 0)
        {
            if (fit == 1 || fit == 2)
                Store32(request + 2200, fit == 1 ? kNone : Load32(points));
            ++i;
            continue;
        }
        // It can't come in: tell the group so. The message says who sends it and why
        SetToZero(news, 12);
        Call(ctx, base, system_session_get_id, Load32(session + 426736), news);
        const uint32_t network = Load32(session + 4);
        Store32(news + 8, kNoMoreRoom);
        Call(ctx, base, view_add_message, network, request, 11u, 12u, news);
        // The last one of the list takes its place, so the same place comes again
        Call(ctx, base, memory_copy, request, Load32(kJoinRequestCount) * kRequestBytes + kJoinRequestsEnd, kRequestBytes);
        Store32(kJoinRequestCount, Load32(kJoinRequestCount) - 1);
    }
    // The list is right for the session as it is now
    Store32(kWaitingVersion, Load32(peers + 32));
    return ctx.r3.u32;
})

// Gives the name of this piece of work for the online service: agreeing on who takes part in a ranked game.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82407E60, arbitration_task_get_name, {
    constexpr uint32_t kTextArbitration = 0x82047050;
    return kTextArbitration;
})

// Begins the work "arbitration": all consoles of a ranked game tell the online service who takes part, so that nobody can escape a defeat by
// leaving.
//   In:  r3 task: the task {.., +8 the answer goes here, .., +4104 which session of the system, +4112 the number of the game (64 bits)}
//        r4 overlapped: tells later when it is done
//   Out: r3 = 0 if it began, otherwise the number of the error
H3_REPLACE_INT(82407E70, arbitration_task_begin, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Room for the answer, in bytes
    Store32(frame.Address(0), 4096);
    const uint32_t mayPlayOnline = Call(ctx, base, console_is_online);
    // Only with a user who may play over the internet, and for a session that the service knows
    if (!True(mayPlayOnline))
        return 0x80004005;
    const uint32_t systemSession = Load32(task + 4104);
    const uint32_t session = Call(ctx, base, system_session_exists, systemSession);
    if (True(session))
    {
        // Tells the system
        return Call(ctx, base, XSessionArbitrationRegister, systemSession, 0u, h3::native::Whole{Load64(task + 4112)}, frame.Address(0),
                    task + 8, overlapped);
    }
    // The system's number for "it failed"
    return 0x80004005;
})

// Gives the name of this piece of work for the online service: asking for statistics.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82407FD8, stats_query_task_get_name, {
    constexpr uint32_t kTextStatsQuery = 0x820470B4;
    return kTextStatsQuery;
})

// Begins the work "stats-query": asks the online service for the statistics of some players.
//   In:  r3 task: the task (+8 the answer, +1036 the players, +1072 the tables)
//        r4 overlapped: tells later when it is done
//   Out: r3 = 0 if it began, otherwise the number of the error
H3_REPLACE_INT(82407FE8, stats_query_task_begin, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    return Call(ctx, base, XUserReadStats, 0u, Load32(task + 1036), task + 1040, Load32(task + 1072), task + 1076, task + 1032, task + 8,
        overlapped);
})

// Gives the name of this piece of work for the online service: sending statistics.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82408010, stats_write_task_get_name, {
    constexpr uint32_t kTextStatsWrite = 0x820470C0;
    return kTextStatsWrite;
})

// Begins the work "stats-write": sends the results of a player to the online service.
//   In:  r3 task: the task {.., +8 which session of the system, +16 the number of the player's account (64 bits), +24 how many tables, .., +3136
//        the tables}
//        r4 overlapped: tells later when it is done
//   Out: r3 = 0 if it began, otherwise the number of the error
H3_REPLACE_INT(82408020, stats_write_task_begin, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t mayPlayOnline = Call(ctx, base, console_is_online);
    // Only with a user who may play over the internet, and for a session that the service knows
    if (!True(mayPlayOnline))
        return 0x80004005;
    const uint32_t systemSession = Load32(task + 8);
    const uint32_t session = Call(ctx, base, system_session_exists, systemSession);
    if (True(session))
    {
        // Tells the system
        return Call(ctx, base, XSessionWriteStats, systemSession, h3::native::Whole{Load64(task + 16)}, Load32(task + 24), task + 3136, overlapped);
    }
    // The system's number for "it failed"
    return 0x80004005;
})

// Makes the tasks for the statistics: one for writing, four for asking (one for each user), and 16 for writing the results of all
// players.
// (name unconfirmed)
H3_REPLACE_INT(82408128, stats_tasks_initialize, {
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, memory_fill, kStatsAreReady, 0u, 88u);
    // A new task {+0 its functions, +4 and +6 (2 bytes each) nothing to do yet}, or 0 without memory for it
    const auto MakeTask = [&](uint32_t bytes, uint32_t functions) {
        const uint32_t task = Call(ctx, base, shared_heap_allocate, bytes);
        if (task != 0)
        {
            Store16(task + 4, 0);
            Store16(task + 6, 0);
            Store32(task, functions);
        }
        return task;
    };
    // One for writing
    Store32(kStatisticsJobs, MakeTask(3184, kStatsWriteFunctions));
    // Four for asking, one for each user
    for (uint32_t user = 0; user < 4; ++user)
        Store32(kStatisticsQueries + user * 4, MakeTask(1624, kStatsQueryFunctions));
    // And 16 for writing the results of the players
    uint32_t task = 0;
    for (uint32_t player = 0; player < 16; ++player)
    {
        task = MakeTask(3184, kStatsWriteFunctions);
        Store32(kStatsWrites + player * 4, task);
    }
    Store8(kStatsAreReady, 1);
    return task;
})

// Gives back all tasks for the statistics.
// (name unconfirmed)
H3_REPLACE_INT(82408238, stats_tasks_dispose, {
    GuestFrame frame(ctx, base, 32);
    // Function 0 of a task ends it; then its memory is given back
    const auto FreeTask = [&](uint32_t taskAt) {
        const uint32_t task = Load32(taskAt);
        CallMethod(ctx, base, task, 0, 0u);
        Call(ctx, base, shared_heap_free, task);
    };
    FreeTask(kStatisticsJobs);
    // The four for asking, and the ones for the results of the 16 players
    for (uint32_t user = 0; user < 4; ++user)
        FreeTask(kStatisticsQueries + user * 4);
    for (uint32_t player = 0; player < 16; ++player)
        FreeTask(kStatsWrites + player * 4);
    Call(ctx, base, memory_fill, kStatsAreReady, 0u, 88u);
    Store8(kStatsAreReady, 0);
    return kStatsAreReady;
})

// Sends the results of a player to the online service, in the service's own numbers.
//   In:  r3 session: for which session
//        r5 statistics: {which table, +4 how many columns, +8 the columns, 24 bytes each: which one, +8 its value, 16 bytes}
// (name unconfirmed)
H3_REPLACE_INT(82408758, stats_write_own, {
    const uint32_t session = ctx.r3.u32, statistics = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3136);
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 3104u);
    const uint32_t table = Load32(statistics);
    const uint32_t count = Load32(statistics + 4);
    Store32(frame.Address(4), count);
    Store32(frame.Address(0), Load32(kStatsTables + (table << 2)));
    // Each column: its number at the service, and its value
    if (int32_t(count) > 0)
    {
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t to = frame.Address(16) + i * 24;
            Store32(to - 8, Load32(kStatsColumns + (Load32(statistics + 8 + i * 24) << 2)));
            const uint32_t start = frame.Address(0);
            // The value stands at the same place in both
            const uint32_t distance = statistics - start;
            const uint32_t from = distance + to;
            const uint64_t secondHalf = Load64(from + 8);
            Store64(to, Load64(from));
            Store64(to + 8, secondHalf);
        }
    }
    // Then put the work into the list of those that a thread does one after the other
    Call(ctx, base, statistics_to_write_fill, Load32(kStatisticsJobs), session, 0u, 1u, frame.Address(0));
    return Call(ctx, base, shared_places_add, Load32(kStatisticsJobs));
})

// Sends the results of one of the players of a match to the online service, in the service's own numbers.
//   In:  r3 player: which of the 16 tasks
//        r4 session: for which session
//        r5 playerNumber: the player's number
//        r6 tableCount: how many tables
//        r7 the tables, 392 bytes each
// (name unconfirmed)
H3_REPLACE_INT(82408850, stats_write_for_player, {
    const uint32_t tableCount = ctx.r6.u32, tables = ctx.r7.u32;
    const h3::native::Whole playerNumber{ctx.r5.u64};  // 64 bits
    const uint32_t player = ctx.r3.u32, session = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3168);
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 3104u);
    if (int32_t(tableCount) > 0)
    {
        // One table after the other
        for (uint32_t i = 0; i < tableCount; ++i)
        {
            const uint32_t table = tables + 4 + i * 392;
            const uint32_t to = frame.Address(0) + i * 776;
            const uint32_t tableNumber = Load32(table - 4);
            const uint32_t count = Load32(table);
            Store32(to + 4, count);
            Store32(to, Load32(kStatsTables + (tableNumber << 2)));
            // Each column: its number at the service, and its value
            if (int32_t(count) > 0)
            {
                for (uint32_t k = 0; k < count; ++k)
                {
                    const uint32_t toColumn = to + 16 + k * 24;
                    // The number that the service has for this column
                    Store32(toColumn - 8, Load32(kStatsColumns + (Load32(table + 4 + k * 24) << 2)));
                    const uint32_t start = table - 4;
                    const uint32_t distance = start - to;
                    const uint32_t from = distance + toColumn;
                    // The value has 16 bytes: its kind and the number itself
                    const uint64_t second = Load64(from + 8);
                    Store64(toColumn, Load64(from));
                    Store64(toColumn + 8, second);
                }
            }
        }
    }
    // Hand all over to the task for this player, and let the service do it
    const uint32_t offset = player << 2;
    Call(ctx, base, statistics_to_write_fill, Load32(kStatsWrites + offset), session, playerNumber, tableCount, frame.Address(0));
    return Call(ctx, base, shared_places_add, Load32(kStatsWrites + offset));
})

// Makes a connection to a web server, still closed, and sees to it that it is closed when the network is shut down.
//   In:  r3 stream: the connection {.., +20 (byte) it is open, .., +36 what is sent now, .., +48 the socket, .., +4168 and +4176 lengths, +4184
//        which request, +4188 the step}
// (name unconfirmed)
H3_REPLACE_INT(82408968, http_stream_construct, {
    constexpr uint32_t kHttpStreamCloseLater = 0x82409408;
    const uint32_t stream = ctx.r3.u32;
    // No socket, no request, and nothing sent or received so far
    Store8(stream + 20, 0);
    Store32(stream + 4184, kNone);
    Store64(stream + 4168, 0);
    Store64(stream + 4176, 0);
    Store32(stream + 4188, 0);
    Store32(stream + 36, 0);
    Store32(stream + 40, 0);
    Store32(stream + 44, 0);
    const uint32_t writeState = stream + 36;
    Store32(stream + 48, writeState);
    // Put it into the lists of what must be done when the network starts, stops, and is set back: only to be closed at the end
    Store32(kNetworkStartFunctions + (Load32(kNetworkPartCount) << 2), 0);
    Store32(kNetworkStopFunctions + (Load32(kNetworkPartCount) << 2), kHttpStreamCloseLater);
    Store32(kNetworkResetFunctions + (Load32(kNetworkPartCount) << 2), 0);
    Store32(kNetworkPartValues + (Load32(kNetworkPartCount) << 2), stream);
    Store32(kNetworkPartCount, Load32(kNetworkPartCount) + 1);
    return ctx.r3.u32;
})

// Tells whether a connection to a web server is in use: it is being opened, waits for the answer, or reads it.
//   In:  r3 stream: the connection (+4188 its state)
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(824089F8, http_stream_is_busy, {
    const uint32_t stream = ctx.r3.u32;
    const uint32_t state = Load32(stream + 4188);
    return state == 2 || state == 3 || state == 4 ? 1 : 0;
})

// Opens a connection to a web server.
//   In:  r3 stream: the connection (+0 the address, +20 the address as a text, +48 its socket)
//        r4 request: what will be asked
//        r5 address: the address of the server
//        r6 port: its port
//        r7 path: the path on the server, up to 255 letters
//        r8 isLocal: 1 for a server that isn't one of the game's makers
// (name unconfirmed)
H3_REPLACE_INT(82408A28, http_stream_open, {
    const uint32_t stream = ctx.r3.u32, request = ctx.r4.u32, address = ctx.r5.u32, port = ctx.r6.u32, path = ctx.r7.u32, isLocal = ctx.r8.u32;
    constexpr uint32_t kAddressText = 0x82047174;  // the pattern for an address of four numbers
    GuestFrame frame(ctx, base, 48);
    Store32(stream + 52, request);
    Store16(stream + 18, 4);
    Store32(stream, address);
    Store16(stream + 16, port);
    Store8(stream + 20, 0);
    // The address as a text, one number for each byte. (The pattern doesn't use the last two arguments; the original leaves them in the registers)
    const uint32_t first = uint32_t(int32_t(address) >> 24), second = uint32_t(int32_t(address) >> 16), third = address >> 8;
    const auto Byte = [](uint32_t value) { return value & 0xFF; };
    Call(ctx, base, text_print_16, stream + 20, kAddressText, Byte(first), Byte(second), Byte(third), Byte(address));
    if (!True(Call(ctx, base, address_is_set, stream)))
        return 0;
    // A new socket, that doesn't make anyone wait. (What the bit 64 changes for a local server isn't known)
    const uint32_t socket = Load32(stream + 48);
    Store32(socket, kNone);
    Store32(socket + 8, True(isLocal) ? 64 : 0);
    Store32(socket + 4, 2);
    if (!True(Call(ctx, base, socket_connect, Load32(stream + 48), stream)))
    {
        Call(ctx, base, socket_close, Load32(stream + 48));
        return 0;
    }
    // It is being opened; the path goes into the request. +4160 counts the tries
    Store32(stream + 4188, 1);
    Store32(stream + 4160, Load32(stream + 4160) + 1);
    const uint32_t requestNow = Load32(stream + 52);
    Call(ctx, base, csstrncpy, requestNow + 4, path, 256u);
    Store8(requestNow + 259, 0);
    return 1;
})

// Reads the next bytes of a web server's answer. First comes the head, which says whether all is well and how long the answer is; it is
// cut off here.
//   In:  r3 stream: the connection (+56 a buffer of 4096 bytes, +4152 how many are in it, +4156 how many still come, +4188 its state)
//        r4 isDoneAt: 1 goes there when that was all
//        r5 buffer: where the bytes go
//        r6 sizeAt: how many fit; their number goes there
//        r7 statusAt: where the server's status goes (200 is good)
// (name unconfirmed)
H3_REPLACE_INT(82408F30, http_stream_read, {
    constexpr uint32_t kWaitsForHead = 3, kReadsAnswer = 4;  // states of the connection
    constexpr uint32_t kBufferBytes = 4096, kNothingNow = uint32_t(-2), kAllIsWell = 200;
    const uint32_t stream = ctx.r3.u32, isDoneAt = ctx.r4.u32, buffer = ctx.r5.u32, sizeAt = ctx.r6.u32, statusAt = ctx.r7.u32;
    const uint32_t kept = stream + 56, keptBytesAt = stream + 4152, missingAt = stream + 4156, stateAt = stream + 4188;
    GuestFrame frame(ctx, base, 112);
    Store8(isDoneAt, 0);
    // How much fits into the caller's buffer; nothing has been written there yet
    uint32_t bytes = 0;
    if (sizeAt != 0)
    {
        bytes = Load32(sizeAt);
        Store32(sizeAt, 0);
    }

    // Is there room in the connection's own buffer, and is more expected? Then look what has come in
    uint32_t received = 0;
    const uint32_t room = kBufferBytes - Load32(keptBytesAt);
    if (int32_t(room) > 0 && (Load32(stateAt) == kWaitsForHead || int32_t(Load32(missingAt)) > 0))
    {
        const uint32_t result = Signed16(Call(ctx, base, socket_receive, Load32(stream + 48), kept + Load32(keptBytesAt), Signed16(room)));
        if (int32_t(result) > 0)
        {
            received = result;
            Store32(keptBytesAt, Load32(keptBytesAt) + received);
        }
        else if (result != kNothingNow)
            return 0;  // nothing at the moment is no error; everything else is one
    }

    if (Load32(stateAt) != kWaitsForHead)
        Store32(missingAt, Load32(missingAt) - received);
    else
    {
        // The head must come first: look for it in what has come so far
        const uint32_t isGoodAt = frame.Address(0), statusHere = frame.Address(4), headBytesAt = frame.Address(8),
                       bodyBytesAt = frame.Address(12);
        Store8(isGoodAt, 0);
        Store32(headBytesAt, 0);
        Store32(bodyBytesAt, 0);
        Store32(statusHere, 0);
        if (!True(Call(ctx, base, http_head_read, stream, kept, Load32(keptBytesAt), isGoodAt, headBytesAt, statusHere, bodyBytesAt)))
            return int32_t(Load32(keptBytesAt)) < int32_t(kBufferBytes) ? 1 : 0;  // wait for more, as long as there is room
        // Not complete yet, but nothing is wrong
        if (Load8(isGoodAt) == 0)
            return 1;
        const uint32_t status = Load32(statusHere);
        if (statusAt != 0)
            Store32(statusAt, status);
        if (status != kAllIsWell)
            return 0;
        // Nobody wants the answer itself: done
        if (buffer == 0 || sizeAt == 0)
        {
            Store8(isDoneAt, 1);
            return 1;
        }
        // Cut the head off; what stands behind it belongs to the answer
        const uint32_t headBytes = Load32(headBytesAt), bodyBytes = Load32(keptBytesAt) - headBytes;
        for (uint32_t i = 0; int32_t(i) < int32_t(bodyBytes); ++i)
            Store8(kept + i, Load8(kept + headBytes + i));
        Store32(keptBytesAt, bodyBytes);
        Store32(stateAt, kReadsAnswer);
        Store32(missingAt, Load32(bodyBytesAt) - bodyBytes);
    }

    // Hand over as much as is there and fits, and move the rest to the front
    if (Load32(stateAt) != kReadsAnswer || buffer == 0 || sizeAt == 0)
        return 1;
    if (int32_t(bytes) > int32_t(Load32(keptBytesAt)))
        bytes = Load32(keptBytesAt);
    Call(ctx, base, memory_copy, buffer, kept, bytes);
    Store32(sizeAt, bytes);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(keptBytesAt) - bytes); ++i)
        Store8(kept + i, Load8(kept + bytes + i));
    const uint32_t rest = Load32(keptBytesAt) - bytes;
    Store32(keptBytesAt, rest);
    if (Load32(missingAt) == 0 && rest == 0)
        Store8(isDoneAt, 1);
    return 1;
})

// Closes a connection to a web server when the network is shut down.
//   In:  r3 stream: the connection
// (name unconfirmed)
H3_REPLACE_INT(82409408, http_stream_close_later, {
    const uint32_t stream = ctx.r3.u32;
    return Call(ctx, base, stream_end_current, stream);
})

// Tells whether a text begins with a certain word.
//   In:  r3 the text
//        r4 the word
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82409410, text_begins_with, {
    const uint32_t text = ctx.r3.u32, word = ctx.r4.u32;
    // The word has 4096 letters at most
    for (uint32_t i = 0; i < 4096; ++i)
    {
        const uint32_t letter = Load8(word + i);
        // The end of the word: so far all was the same
        if (letter == 0)
            return 1;
        if (letter != Load8(text + i))
            return 0;
    }
    return 1;
})

// Counts the letters of a text, but not more than 4096.
//   In:  r3 the text
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824094C0, text_get_short_length, {
    const uint32_t text = ctx.r3.u32;
    uint32_t length = 0;
    // The end of the text is a 0
    while (length < 4096 && Load8(text + length) != 0)
        ++length;
    return length;
})
