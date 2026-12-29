// The list of games that a search has found, files that were loaded from the network, servers, what the system is told about players, and
// how the state of a player's motion is read from a message.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/network_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82095E20, system_get_date);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219F058, sha1_make);  // sha1(data, bytes, ..., digest out)
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AE838, path_add_part);
H3_GAME_FUNCTION(821AE8C8, path_remove_last_part);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821ED870, file_write_whole_begin);
H3_GAME_FUNCTION(82205AF8, vector3d_is_finite);
H3_GAME_FUNCTION(82220B48, bits_read_speed);
H3_GAME_FUNCTION(82220C70, bits_read_axes);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823D1D68, session_send_join_refuse);
H3_GAME_FUNCTION(823D2F40, connections_measure_begin);
H3_GAME_FUNCTION(823D5920, match_watcher_find_console);
H3_GAME_FUNCTION(823E4A78, matchmaking_describe_party_for_search);
H3_GAME_FUNCTION(823E5458, matchmaking_describe_party_for_gathering);
H3_GAME_FUNCTION(824032D8, found_games_get_state);
H3_GAME_FUNCTION(824038A0, found_games_choose_next_queries);
H3_GAME_FUNCTION(824050B8, network_list_remove_file);
H3_GAME_FUNCTION(82405210, web_cache_find_file);
H3_GAME_FUNCTION(824052C0, web_cache_stop_entry);
H3_GAME_FUNCTION(82405358, network_list_make_room);
H3_GAME_FUNCTION(824059C8, text_print_260);
H3_GAME_FUNCTION(82405A18, text_append_print_41);
H3_GAME_FUNCTION(824066E0, server_job_begin);
H3_GAME_FUNCTION(82406838, upload_take_answer);
H3_GAME_FUNCTION(82406B90, server_queue_end_connection);
H3_GAME_FUNCTION(82406C10, server_address_complete);
H3_GAME_FUNCTION(8240A970, objects_get_shared_things);
H3_GAME_FUNCTION(82410130, motion_is_sensible);
H3_GAME_FUNCTION(8241A780, shared_thing_note_change_for_console);
H3_GAME_FUNCTION(8241C560, event_make);
H3_GAME_FUNCTION(824231F8, match_rate_for_party);
H3_GAME_FUNCTION(82478FD0, saving_indicator_is_shown);
H3_GAME_FUNCTION(8258DEF0, memory_move);  // memmove
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(82591F00, text_copy_checked);
H3_GAME_FUNCTION(82609A70, XNetXnAddrToMachineId);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    uint32_t Now(PPCContext& ctx, uint8_t* base) { return Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4)
        : Call(ctx, base, system_milliseconds); }

    // The game's locks, 36 bytes each {.., +8 how often it is taken, +12 the system's object}
    constexpr uint32_t kListLock = 50, kServersLock = 27;
    void ReleaseLock(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        const uint32_t lock = kLocks + which * 36;
        h3::native::cseries::atomics::Add(base, lock + 8, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
    }

    // What the system is told about players {bits, .., +8 more, .., +16 the users, 4056 bytes each, .., +16240 names, 72 bytes each}
    constexpr uint32_t kUserBytes = 4056;
    constexpr uint32_t kReportNames = kUserFiles + 16240, kReportNamesEnd = kUserFiles + 20848;

    // Files in the network {.., +16 how many, .., +24 the files, 5224 bytes each, .., +48 questions, 16 bytes each}
    constexpr uint32_t kFileBytes = 5224;

    // A list of things to load {1 when it is in use, +4 the last number, +12 128 records, .., +23052 1 when something changed}
    constexpr uint32_t kRecords = 128, kRecordBytes = 180, kListChanged = 23052;
    // In a record: its state, number, what loads it, the result and how many bytes, the name, a check number, who asked, the short name
    constexpr uint32_t kState = 12, kNumber = 16, kWork = 20, kResult = 24, kLoaded = 28, kName = 44, kCheck = 124, kAsker = 144,
        kShort = 148;
    constexpr uint32_t kPathForm = 0x8203D118, kFolder = 0x82046D68, kByteForm = 0x82046D98;  // texts
    constexpr uint32_t kNameBytes = 80;

    // Servers that wait for an answer {.., +8 how many, +12 them, 1656 bytes each {number, +4 the state, .., +12 the address, ..}}
    constexpr uint32_t kServerBytes = 1656;
    uint32_t FindServer(uint32_t servers, uint32_t number)
    {
        const int32_t count = int32_t(Load32(servers + 8));
        for (int32_t i = 0; i < count; ++i)
            if (Load32(servers + 12 + uint32_t(i) * kServerBytes) == number)
                return uint32_t(i);
        return kNone;
    }

    // How many letters a text has
    uint32_t Length(uint32_t text)
    {
        uint32_t length = 0;
        while (Load8(text + length) != 0)
            ++length;
        return length;
    }
}

// How far is the system with what it is told about a user?
//   In:  r3 which user
//   Out: r3 = 0 if there is nothing, 1 or 3 if it isn't finished, 2 if it is
// (name unconfirmed)
H3_REPLACE_INT(82400C70, user_report_get_state, {
    constexpr uint32_t kIsUsed = 1, kIsSent = 4, kIsAnswered = 0x20;
    const uint32_t user = kUserFiles + 16 + ctx.r3.u32 * kUserBytes, bits = Load8(user), all = Load8(kUserFiles);
    if ((bits & kIsUsed) == 0)
        return 0;
    bool isFinished = (all & kIsSent) != 0 && (bits & kIsSent) != 0;
    // There are questions whose answers are needed, too
    if ((Load32(user + 48) | Load32(kUserFiles + 8)) != 0)
        isFinished = isFinished && (bits & kIsAnswered) != 0;
    // 1 or 3: bit 4 of what holds for all users goes along as the 2
    if (!isFinished)
        return (all << 1 & 2) | 1;
    Store8(kUserFiles, all & ~1u);
    return 2;
})

// Notes a player's name and some bits, so that the system is told about them. A player that is noted already gets the bits, too.
//   In:  r3 who it is, 8 bytes; r4 the controller; r5 the name, 16-bit letters; r6 8 bytes more; r7 the bits
// (name unconfirmed)
H3_REPLACE_INT(82400DF8, player_report_add, {
    constexpr uint32_t kEntryBytes = 72, kLetters = 16, kEntryName = 24, kEntryBits = 64, kIsTold = 68;
    const uint32_t who = ctx.r3.u32, controller = ctx.r4.u32, name = ctx.r5.u32, more = ctx.r6.u32, bits = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t entry = kReportNames;
    for (; Load8(entry) != 0; entry += kEntryBytes)
    {
        bool isSame = true;
        // The same player? Then only add the bits, and tell the system once more
        for (uint32_t i = 0; i < 8 && isSame; ++i)
            isSame = Load8(entry + 8 + i) == Load8(who + i);
        if (isSame)
        {
            const uint32_t known = Load32(entry + kEntryBits);
            if (known == bits)
                return ctx.r3.u32;
            Store32(entry + kEntryBits, known | bits);
            Store8(entry + kIsTold, 0);
            return ctx.r3.u32;
        }
        if (entry + kEntryBytes >= kReportNamesEnd)
            return ctx.r3.u32;
    }
    // A new entry: empty it, and copy the name, up to 15 letters
    for (uint32_t i = 0; i < kEntryBytes; i += 8)
        Store64(entry + i, 0);
    for (uint32_t i = 0; i < kLetters; ++i)
    {
        const uint32_t letter = Load16(name + i * 2);
        Store16(entry + kEntryName + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(entry + kEntryName + (kLetters - 1) * 2, 0);
    Store64(entry + 56, Load64(more));
    // Which console it is, by its number in the online service
    if (True(Call(ctx, base, console_is_online)))
        Call(ctx, base, XNetXnAddrToMachineId, controller, entry + 16);
    Store32(entry + kEntryBits, bits);
    Store8(entry + kIsTold, 0);
    Store64(entry + 8, Load64(who));
    Store8(entry, 1);
    return ctx.r3.u32;
})

// Empties what the system is told about a user, and the two questions that belong to it.
//   In:  r3 which user
// (name unconfirmed)
H3_REPLACE_INT(82401040, user_report_reset, {
    constexpr uint32_t kQuestions = 0x830B0ABC, kMoreQuestions = 0x830AF958, kQuestionBytes = 12196;
    const uint32_t which = ctx.r3.u32, user = kUserFiles + 16 + which * kUserBytes, question = kQuestions + which * kQuestionBytes;
    GuestFrame frame(ctx, base, 48);
    // Begin with everything 0
    Call(ctx, base, memory_fill, user, 0u, kUserBytes);
    // No question is under way; note when it was emptied
    Store32(user + 64, kNone);
    Store32(user + 3980, Now(ctx, base));
    const uint32_t now = Now(ctx, base);
    Store32(user + 4044, now);
    Store32(user + 4048, 1);
    Call(ctx, base, wanted_file_end, question);
    Store32(question + 7732, Load32(question + 1676));
    Call(ctx, base, wanted_file_end, kMoreQuestions + which * kQuestionBytes);
    return ctx.r3.u32;
})

// Asks the consoles of found games how good the connections to them are, for up to 64 of them at once.
//   In:  r4 which of the questions: several can be under way
// (name unconfirmed)
H3_REPLACE_INT(824039B0, found_games_measure, {
    constexpr uint32_t kMost = 64, kAddressBytes = 60, kMeasureTries = kNetworkSettings + 696;
    const uint32_t which = ctx.r4.u32, question = kFoundGames + 48 + which * 16;  // {the measurement, +4 the kind, +8 how many, +12 since when}
    GuestFrame frame(ctx, base, 4208);
    const uint32_t countAt = frame.Address(0), list = frame.Address(16), addresses = frame.Address(272);
    if (Load32(question) != kNone)
        return ctx.r3.u32;
    // Games that wait for the first question (how good the connection is), or if there are none, those for the second one
    Store32(countAt, 0);
    uint32_t kind = 0;
    Call(ctx, base, found_games_choose_next_queries, kFoundGames, 0u, list, kMost, countAt);
    if (Load32(countAt) == 0)
    {
        kind = 1;
        Call(ctx, base, found_games_choose_next_queries, kFoundGames, 1u, list, kMost, countAt);
    }
    const int32_t count = int32_t(Load32(countAt));
    if (count <= 0)
        return ctx.r3.u32;
    // For each of them: the number of its session, the key for it, and the address of its console
    const uint32_t games = Load32(kFoundGames + 24);
    for (uint32_t i = 0; i < uint32_t(count); ++i)
    {
        const uint32_t game = games + Load32(list + i * 4) * kFileBytes, address = addresses + i * kAddressBytes;
        Copy(address, game + 24, 8);
        Call(ctx, base, memory_copy, address + 8, game + 68, 16u);
        Call(ctx, base, memory_copy, address + 24, game + 32, 36u);
    }
    // Ask all of them together, and note in each game which question it belongs to
    const uint32_t measurement = Call(ctx, base, connections_measure_begin, kind, uint32_t(count), addresses, Load32(kMeasureTries));
    Store32(question, measurement);
    if (measurement == kNone)
        return ctx.r3.u32;
    for (uint32_t i = 0; i < uint32_t(count); ++i)
    {
        const uint32_t game = Load32(kFoundGames + 24) + Load32(list + i * 4) * kFileBytes;
        Store32(game + 96, which);
        Store32(game + 100, i);
        Store32(game + 104, 0);
    }
    Store32(question + 8, uint32_t(count));
    Store32(question + 12, Now(ctx, base));
    Store32(question + 4, kind);
    return ctx.r3.u32;
})

// Marks the found games whose last answer is too old, so that they are asked once more what is played there.
// (name unconfirmed)
H3_REPLACE_INT(82404028, found_games_check_times, {
    constexpr uint32_t kIsOld = 2, kIsBad = 4, kMustWait = 8, kLongest = kNetworkSettings + 700;
    GuestFrame frame(ctx, base, 64);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kFoundGames + 16)); ++i)
    {
        const uint32_t game = Load32(kFoundGames + 24) + i * kFileBytes;
        // Only those that have answered (+93), and that aren't bad, waiting or marked already
        if (Load8(game + 93) == 0 || (Load8(game) & (kIsBad | kMustWait | kIsOld)) != 0)
            continue;
        const uint32_t since = Load32(game + 5208), now = Now(ctx, base);
        if (int32_t(now - since) > int32_t(Load32(kLongest)))
            Store8(game, Load8(game) | kIsOld);
    }
    return ctx.r3.u32;
})

// Works out which of the found games fit the party that this console searches for, how well, and sorts them.
//   Out: r3 = 1 if this console searches for a match
// (name unconfirmed)
H3_REPLACE_INT(82404160, found_games_sort_by_fit, {
    enum { kSearches = 9, kSearchesToo = 10, kHasMeasured = 2, kHasAnsweredAll = 3, kFits = 2 };
    constexpr uint32_t kComesBefore = 0x824040F0;  // the function that compares two of them
    GuestFrame frame(ctx, base, 304);
    const uint32_t howGoodAt = frame.Address(0), stateAt = frame.Address(8), wanted = frame.Address(32);
    uint32_t looks = 0;
    // What is wanted: the party that looks for a match of others, or the one that gathers players for its own
    if (Load8(kLifeCycle) != 0)
    {
        if (const uint32_t state = Load32(kLifeCycle + life_cycle::kState); state == kSearches)
            looks = Call(ctx, base, matchmaking_describe_party_for_search, kStateFindMatch, wanted);
        else if (state == kSearchesToo)
            looks = Call(ctx, base, matchmaking_describe_party_for_gathering, kStateFindAndAssemble, wanted);
    }
    if (!True(looks))
        return 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kFoundGames + 16)); ++i)
    {
        const uint32_t game = Load32(kFoundGames + 24) + i * kFileBytes;
        Call(ctx, base, found_games_get_state, kFoundGames, i, stateAt);
        const uint32_t state = Load32(stateAt);
        Store8(game + 5212, 0);
        // Only a game that has answered can be rated. Of one that has answered both questions it is known how long the way there takes
        if (state != kHasMeasured && state != kHasAnsweredAll)
            continue;
        Store32(howGoodAt, 0);
        Store32(wanted + 4, state == kHasAnsweredAll ? Load32(game + 120) : 0);
        if (Call(ctx, base, match_rate_for_party, game + 4992, wanted, howGoodAt) != kFits)
            continue;
        const uint32_t howGood = Load32(howGoodAt);
        Store8(game + 5212, 1);
        Store32(game + 5216, howGood);
    }
    Call(ctx, base, crt_sort, Load32(kFoundGames + 24), Load32(kFoundGames + 16), kFileBytes, kComesBefore);
    return 1;
})

// Remembers for a name what the network answered: a check number, or that there is nothing. The oldest entry goes if there is no room.
//   In:  r3 the list; r4 the name; r5 the check number, 20 bytes, or 0; r6 for how many seconds
// (name unconfirmed)
H3_REPLACE_INT(824046A8, network_answers_remember, {
    constexpr uint32_t kAnswers = 32, kAnswerBytes = 108,
        kFirst = 17228;  // an answer {the state, +4 the name, +84 the number, +104 until when}
    enum { kIsThere = 2, kIsNotThere = 3 };
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, number = ctx.r5.u32, seconds = ctx.r6.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t shortName = frame.Address(0);
    Call(ctx, base, csstrncpy, shortName, name, kNameBytes);
    Store8(shortName + kNameBytes - 1, 0);
    const auto AnswerAt = [list](uint32_t i) { return list + kFirst + i * kAnswerBytes; };
    const auto IsUsed = [](uint32_t answer) { return Load32(answer) == kIsThere || Load32(answer) == kIsNotThere; };
    // Is there an entry for this name already?
    uint32_t place = kNone;
    for (uint32_t i = 0; i < kAnswers && place == kNone; ++i)
        if (IsUsed(AnswerAt(i)) && Call(ctx, base, game_strncmp, shortName, AnswerAt(i) + 4, kNameBytes) == 0)
            place = i;
    if (place == kNone)
    {
        // A free one, or the one that ends first
        int32_t first = 0x7FFFFFFF;
        for (uint32_t i = 0; i < kAnswers; ++i)
        {
            if (!IsUsed(AnswerAt(i)))
            {
                place = i;
                break;
            }
            if (const int32_t until = int32_t(Load32(AnswerAt(i) + 104)); until < first)
            {
                place = i;
                first = until;
            }
        }
    }
    // Write it: the name, the number if there is one, and until when it counts
    const uint32_t answer = AnswerAt(place);
    Call(ctx, base, memory_copy, answer + 4, name, kNameBytes);
    if (number != 0)
        Call(ctx, base, memory_copy, answer + 84, number, 20u);
    Store32(answer, number != 0 ? kIsThere : kIsNotThere);
    Store32(answer + 104, Call(ctx, base, system_milliseconds) + seconds * 1000);
    return ctx.r3.u32;
})

// Makes room for a new file: deletes the oldest ones until all together aren't larger than allowed.
//   In:  r3 the list {.., +8 how many bytes at most, +12 its 128 records}; r4 how many bytes the new one has
//   Out: r3 = 1 if there is room, or 0 if a file couldn't be deleted
// (name unconfirmed)
H3_REPLACE_INT(82405358, network_list_make_room, {
    constexpr uint32_t kMostBytes = 8, kTime = 32;  // in the list; in a record: when it was used last (two words)
    constexpr uint32_t kFileMark = 0x66696C6F;      // "filo", the first word of what describes a file
    const uint32_t list = ctx.r3.u32, bytes = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 656);
    // What describes a file {mark, +4 (16 bits) bit 0: it has a path, +6 (16 bits), +8 the path, .., +264}, and a path
    const uint32_t file = frame.Address(16), path = frame.Address(288);
    // (The original never sets the first value. It only counts when the first record isn't in use)
    uint64_t oldestTime = Load64(frame.Address(0));
    uint32_t answer = 1, all;
    do
    {
        all = bytes;
        for (uint32_t i = 0; i < kRecords; ++i)
            if (Load32(list + i * kRecordBytes + kState) != 0)
                all += Load32(list + i * kRecordBytes + kAsker);
        if (int32_t(all) <= int32_t(Load32(list + kMostBytes)))
            return answer;

        // Find the oldest one
        uint32_t oldest = kNone;
        for (uint32_t i = 0; i < kRecords; ++i)
        {
            const uint32_t record = list + i * kRecordBytes;
            if (Load32(record + kState) == 0)
                continue;
            if (const uint64_t time = Load64(record + kTime); i == 0 || time < oldestTime)
            {
                oldestTime = time;
                oldest = i;
            }
        }
        if (oldest == kNone)
            return 1;

        // Delete its file, "cache1:\webcache\<short name>", and forget it
        const uint32_t record = list + oldest * kRecordBytes;
        Call(ctx, base, text_print_260, path, kPathForm, kFolder, record + kShort);
        Store8(file, 0);
        Call(ctx, base, memory_fill, file + 1, 0u, 271u);
        Call(ctx, base, memory_fill, file, 0u, 272u);
        const uint32_t hasPath = Load16(file + 4) & 1;
        Store32(file, kFileMark);
        Store16(file + 6, 0xFFFF);
        Store32(file + 264, kNone);
        if (hasPath != 0)
            Call(ctx, base, path_remove_last_part, file + 8);
        Call(ctx, base, path_add_part, file + 8, 256u, path);
        Store16(file + 4, Load16(file + 4) | 1);
        answer = Call(ctx, base, file_delete, file);
        if (!True(answer))
            return answer;
        Store32(record + kState, 0);
        // One file less: count again. (The old sum was too large, so this only ends here if the limit has been raised meanwhile)
    } while (int32_t(all) > int32_t(Load32(list + kMostBytes)));
    return answer;
})

// Begins to write something that came from the internet into a file of the web cache. The file's name is made of the check number of its name.
//   In:  r3 the cache; r4 the name; r5 the bytes; r6 how many; r7 the check number, 20 bytes; r8 where to put the record's number, or 0
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(82404C08, network_list_begin_file, {
    constexpr uint32_t kIsWritten = 3, kLetters = 20;
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, data = ctx.r5.u32, bytes = ctx.r6.u32, check = ctx.r7.u32, numberOut = ctx.r8.u32;
    GuestFrame frame(ctx, base, 448);
    const uint32_t nameCheck = frame.Address(0), letters = frame.Address(32), path = frame.Address(80);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kListLock);
    uint32_t isGood = 0;
    // The list must work, the name must fit, and there must be room for the bytes
    if (Load8(list) != 0 && Length(name) < kNameBytes && True(Call(ctx, base, network_list_make_room, list, bytes)))
    {
        uint32_t place = Call(ctx, base, web_cache_find_file, list, name, check);
        if (place != kNone)
        {
            // It is there already: stop that and use its record
            Call(ctx, base, web_cache_stop_entry, list, place);
            isGood = 1;
        }
        else
        {
            for (uint32_t i = 0; i < kRecords && place == kNone; ++i)
                if (Load32(list + i * kRecordBytes + kState) == 0)
                    place = i;
            if (place != kNone)
            {
                const uint32_t record = list + place * kRecordBytes;
                Call(ctx, base, text_copy_checked, record + kName, kNameBytes, name);
                isGood = Call(ctx, base, sha1_make, name, Length(name), 1u, nameCheck);
                // Now write the file: its record says for whom it is, its check number, the date, and its number in the order of all
                if (True(isGood))
                {
                    // The check number as 40 letters
                    Store8(letters, 0);
                    for (uint32_t i = 0; i < kLetters; ++i)
                        Call(ctx, base, text_append_print_41, letters, kByteForm, uint32_t(Load8(nameCheck + i)));
                    Call(ctx, base, csstrncpy, record + kShort, letters, kLetters * 2 + 1);
                    Store8(record + kShort + kLetters * 2, 0);
                }
            }
        }
        if (True(isGood))
        {
            const uint32_t record = list + place * kRecordBytes;
            Call(ctx, base, text_print_260, path, kPathForm, kFolder, record + kShort);
            Call(ctx, base, memory_copy, record + kCheck, check, 20u);
            isGood = 0;
            Store32(record + kAsker, bytes);
            Call(ctx, base, system_get_date, record + 32);
            const uint32_t number = Load32(list + 4);
            Store32(record + kNumber, number);
            Store32(list + 4, number + 1);
            const uint32_t work = Call(ctx, base, file_write_whole_begin, path, data, bytes, 1u, 9u, 5u, record + kResult,
                record + kLoaded);
            Store32(record + kWork, work);
            Store32(record + kState, kIsWritten);
            if (work != kNone)
            {
                if (numberOut != 0)
                    Store32(numberOut, Load32(record + kNumber));
                Store8(list + kListChanged, 1);
                isGood = 1;
            }
        }
        // It didn't work: forget it again
        if (!True(isGood) && place != kNone)
            Call(ctx, base, network_list_remove_file, list, list + place * kRecordBytes + kName);
    }
    ReleaseLock(ctx, base, kListLock);
    return isGood;
})

// Forgets a file that was loaded from the network, and lets the system delete it.
//   In:  r3 the list; r4 the name
//   Out: r3 = 1 if it was there
// (name unconfirmed)
H3_REPLACE_INT(824050B8, network_list_remove_file, {
    constexpr uint32_t kIsDeleted = 4, kDeletes = 5, kPriority = 9, kDeleteWork = 0x821EF790;
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 864);
    // An order {the path, 256 bytes, +260 where to put the result, ..}; the file by its path; the path
    const uint32_t order = frame.Address(0), file = frame.Address(288), path = frame.Address(560);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kListLock);
    uint32_t isThere = 0;
    if (Load8(list) != 0)
    {
        const uint32_t place = Call(ctx, base, web_cache_find_file, list, name, 0u);
        if (place != kNone)
        {
            isThere = 1;
            Call(ctx, base, web_cache_stop_entry, list, place);
            const uint32_t record = list + place * kRecordBytes, resultAt = record + kResult;
            Call(ctx, base, text_print_260, path, kPathForm, kFolder, record + kShort);
            // The order for the thread that works with files: delete this file, and put the result into the record
            Store8(file, 0);
            Call(ctx, base, memory_fill, file + 1, 0u, 271u);
            Call(ctx, base, file_reference_make, file, path, 0u);
            if (resultAt != 0)
            {
                h3::native::cseries::atomics::Barrier();
                h3::native::cseries::atomics::Exchange(base, resultAt, 0);
            }
            Call(ctx, base, memory_fill, order, 0u, 288u);
            Call(ctx, base, csstrncpy, order, path, 256u);
            Store8(order + 255, 0);
            Store8(order + 256, 0);
            Store32(order + 260, resultAt);
            const uint32_t work = Call(ctx, base, file_work_add, uint32_t(kDeletes), order, uint32_t(kPriority), kDeleteWork,
                                       record + kLoaded, 1u);
            Store32(record + kWork, work);
            if (work != kNone)
                Store32(record + kState, kIsDeleted);
            Store8(list + kListChanged, 1);
        }
    }
    // Now the other threads may use it again
    Call(ctx, base, lock_release, kListLock);
    return isThere;
})

// Takes a server out of the list of those that wait for an answer.
//   In:  r3 the list; r4 its number
// (name unconfirmed)
H3_REPLACE_INT(824064B8, server_queue_remove, {
    const uint32_t servers = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kServersLock);
    if (const uint32_t place = FindServer(servers, number); place != kNone)
    {
        // The one that is connected loses the connection
        const uint32_t server = servers + 12 + place * kServerBytes;
        if (Load32(server + 4) == 1)
            Call(ctx, base, server_queue_end_connection, servers, server, 0u, 0u);
        const uint32_t left = Load32(servers + 8) - 1;
        Store32(servers + 8, left);
        Call(ctx, base, memory_move, server, server + kServerBytes, (left - place) * kServerBytes);
    }
    ReleaseLock(ctx, base, kServersLock);
    return ctx.r3.u32;
})

// Goes on with asking a server, which must be the first one in the list: connects, or takes the answer; and ends it if that is all.
//   In:  r3 the list; r4 the server; r5 where the answer goes; r6 how many bytes fit there; r7 where to put how many came;
//        r8 where to put 1 when it is finished; r9 where to put what went wrong, or 0
//   Out: r3 = 0 it waits, 1 it worked, 2 it didn't, 3 it didn't, but is tried again
// (name unconfirmed)
H3_REPLACE_INT(82406938, server_queue_step, {
    enum { kWaits = 0, kWorked = 1, kFailed = 2, kIsTriedAgain = 3 };
    enum { kNotFound = 1, kBadQuestion = 2, kServerFailed = 3 };  // what went wrong; as the server says: 404, 400, 500
    const uint32_t servers = ctx.r3.u32, server = ctx.r4.u32, answer = ctx.r5.u32, most = ctx.r6.u32, bytesOut = ctx.r7.u32;
    const uint32_t finishedOut = ctx.r8.u32, whyOut = ctx.r9.u32;
    GuestFrame frame(ctx, base, 624);
    const uint32_t waitsAt = frame.Address(0), codeAt = frame.Address(4);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kServersLock);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kServersLock);
    const uint32_t place = FindServer(servers, Load32(server));
    ReleaseLock(ctx, base, kServersLock);
    Store32(bytesOut, 0);
    Store8(finishedOut, 0);
    uint32_t result = kFailed, why = 0;
    const uint32_t state = Load32(server + 4);
    if (place != 0)
        result = kWaits;
    else if (state == 0)
        result = True(Call(ctx, base, saving_indicator_is_shown)) ? uint32_t(kWaits) : Call(ctx, base, server_job_begin, servers, server);
    else if (state == 1)
    {
        Store8(waitsAt, 0);
        Store32(codeAt, 0);
        if (True(Call(ctx, base, upload_take_answer, servers, answer, most, bytesOut, waitsAt, codeAt)))
            result = Load8(waitsAt) != 0 ? kWorked : kWaits;
        else if (const uint32_t code = Load32(codeAt); code == 404)
            why = kNotFound;
        else if (code == 400)
            why = kBadQuestion;
        else if (code == 500)
            why = kServerFailed;
    }
    if (whyOut != 0)
        Store32(whyOut, why);
    if (result == kWorked || result == kFailed)
    {
        // The whole address, as a text that is only there for looking at it
        const uint32_t address = frame.Address(result == kWorked ? 16 : 272);
        Store8(address, 0);
        Call(ctx, base, server_address_complete, server + 12, address);
        if (result == kFailed)
        {
            const uint32_t again = why == kNotFound || why == kBadQuestion ? 0 : 1;
            Call(ctx, base, server_queue_end_connection, servers, server, again, again);
            const int32_t triesLeft = int32_t(Load32(server + 1652));
            Store32(server + 4, 0);
            if (again != 0 && triesLeft > 0)
            {
                // Now the other threads may use it again
                Call(ctx, base, lock_release, kServersLock);
                return kIsTriedAgain;
            }
        }
        // The first one goes
        const uint32_t left = Load32(servers + 8) - 1;
        Store32(servers + 8, left);
        Call(ctx, base, memory_move, servers + 12, servers + 12 + kServerBytes, left * kServerBytes);
        Store8(finishedOut, 1);
    }
    // Now the other threads may use it again
    Call(ctx, base, lock_release, kServersLock);
    return result;
})

// Sends the messages that were kept for the consoles of a session, and forgets them.
// (name unconfirmed)
H3_REPLACE_INT(82407B58, session_send_kept_messages, {
    constexpr uint32_t kWhere = kJoiningState + 472, kCount = kJoiningState + 476, kMessage = kJoiningState + 488;
    enum { kNowhere = 0, kInLobby = 1, kInGame = 3, kNowhereToo = 4 };
    GuestFrame frame(ctx, base, 32);
    const uint32_t where = Load32(kWhere);
    if (where == kNowhere || where == kNowhereToo)
        return ctx.r3.u32;
    uint32_t session = 0;
    // The messages belong to a session of the lobby or of the match, if that still goes on
    if ((where == kInLobby || where == kInGame) && Load8(kLifeCycle) != 0)
        session = Load32(kLifeCycle + (where == kInLobby ? 88 : 96));
    if (session != 0)
        // (The original sends the first message again and again, not each one)
        for (int32_t i = 0; i < int32_t(Load32(kCount)); ++i)
            Call(ctx, base, session_send_join_refuse, session, kMessage, 9u);  // always the first one
    Store32(kCount, 0);
    return ctx.r3.u32;
})

// Lets the owners of the things that the consoles share take what changed, and tells the connections about what was taken.
//   In:  r3 the shared things {.., +8 the connections, +12 the owners: one for each kind of thing, +16 1024 things, 40 bytes each}
// (name unconfirmed)
H3_REPLACE_INT(824095C0, shared_things_apply_changes, {
    constexpr uint32_t kThings = 1024, kThingBytes = 40, kConnections = 15;
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t changesAt = frame.Address(0);
    // Each connection notes what it must tell its console about this thing
    const auto TellAll = [&](uint32_t number, uint32_t changes) {
        const uint32_t connections = Load32(shared + 8);
        for (uint32_t i = 0; i < kConnections; ++i)
            if (const uint32_t connection = Load32(connections + 4 + i * 4); connection != 0)
                Call(ctx, base, shared_thing_note_change_for_console, connection, number, changes);
    };
    // The owner of the thing (function +84) takes what it understands of the changes into the data
    const auto TakeChanges = [&](uint32_t thing, uint32_t changes) {
        const uint32_t owner = Load32(Load32(shared + 12) + (Load32(thing + 4) + 1) * 4);
        const uint32_t size = Load32(thing + 32), data = Load32(thing + 36);
        Store32(changesAt, changes);
        if (!True(CallMethod(ctx, base, owner, 84, thing, changesAt, size, data)))
            return;
        const uint32_t all = Load32(changesAt) | Load32(thing + 20);
        Store32(changesAt, all);
        if (all != 0)
            TellAll(Load32(thing), all);
    };
    for (uint32_t i = 0; i < kThings; ++i)
    {
        // {the number, +4 the kind, +8 1 if it is there, .., +16 what changed, +20 what changed too, .., +32 and +36 the data}
        const uint32_t thing = shared + 16 + i * kThingBytes, changes = Load32(thing + 16);
        if (Load32(thing) == kNone || changes == 0)
            continue;
        if (Load8(thing + 8) != 0)
            TakeChanges(thing, changes);
        // Nothing is new any more
        Store32(thing + 16, 0);
        Store32(thing + 20, 0);
    }
    return ctx.r3.u32;
})

// Sends an event of the game to the other consoles, except the one of the player who caused it.
//   In:  r3 the kind of event; r4 how many objects belong to it; r5 those; r6 the player, or -1; r7 how many bytes describe the event; r8 these
//        bytes; r9 how many milliseconds it may wait until it is sent, or -1
//   Out: r3 as it came, or a leftover
// (name unconfirmed)
H3_REPLACE_INT(8240A4D8, simulation_event_send, {
    constexpr uint32_t kPlayerBytes = 880;
    const uint32_t kind = ctx.r3.u32, count = ctx.r4.u32, objects = ctx.r5.u32, player = ctx.r6.u32;
    const uint32_t size = ctx.r7.u32, bytes = ctx.r8.u32, longestWait = ctx.r9.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t numbers = frame.Address(0);
    const uint32_t world = Load32(kSimulation + 20), kind_ = Load32(world + 8);
    if (!h3::native::simulation_world::IsDistributed(kind_))
        return ctx.r3.u32;
    const uint32_t events = Load32(world + 4) + 0x10000 - 20312;
    // Only things that the other consoles know, too, can belong to the event
    Call(ctx, base, objects_get_shared_things, count, objects, numbers);
    // The first one is needed
    if (int32_t(count) > 0 && Load32(numbers) == kNone)
        return ctx.r3.u32;
    uint32_t receivers = kNone;
    // The host sends it to all but the console of this player, who has seen it already
    if (kind_ == h3::native::simulation_world::kDistributedHost && player != kNone)
        if (const int32_t machine = Short(TlsElement(ctx, kPlayers, player, kPlayerBytes) + 26); machine != -1)
        {
            const uint32_t address = TlsSlot(ctx, tls::kPlayersGlobals) + uint32_t(machine + 2) * 6;
            if (const uint32_t which = Call(ctx, base, match_watcher_find_console, Load32(world), address); which != kNone)
                receivers = ~ShiftBit(which);
        }
    const uint32_t list = int32_t(count) > 0 ? numbers : 0;
    Call(ctx, base, event_make, events, kind, count, list, receivers, size, bytes, longestWait);
    return ctx.r3.u32;
})

// Reads from a message where something is and how it moves.
//   In:  r3 the message; r4 where to put it {the object, +4 its number, +8 bits, +12 where, +24 and +36 how it is turned, +48 and +60
//        motion}; r5 1: the object is there with its place in the list of objects
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(8240FE48, motion_read, {
    // Names of the parts, which are only there for looking at messages
    constexpr uint32_t kTurnedName = 0x82047364, kSpeedName = 0x82047374, kTurningName = 0x82047398;
    constexpr uint32_t kLeast = 0x82042914, kMostSpeed = 0x820265E8, kMostTurning = 0x8202AF7C;
    const uint32_t message = ctx.r3.u32, out = ctx.r4.u32, isObject = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Read it from the message, each number with as many bits as it was written with
    const auto Bits = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, message, bits); };
    if (True(isObject))
    {
        const uint32_t place = Bits(10), salt = Bits(4);
        Store32(out, salt << 28 | place);
    }
    else
    {
        uint32_t number = kNone;
        if (True(Call(ctx, base, bitstream_read_bool, message)))
        {
            const uint32_t high = Bits(16);
            number = high << 16 | Bits(11);
        }
        Store32(out + 4, number);
    }
    Store8(out + 8, Bits(4));
    Call(ctx, base, bitstream_read_point, message, out + 12, 16u, 0u);
    Call(ctx, base, bits_read_axes, message, kTurnedName, out + 24, out + 36);
    // The two fractions stand where the 4th and 5th number would be
    ctx.f1.f64 = Real(kLeast);
    ctx.f2.f64 = Real(kMostSpeed);
    Call(ctx, base, bits_read_speed, message, kSpeedName, out + 48, 0u, 0u, 10u);
    ctx.f1.f64 = Real(kLeast);
    ctx.f2.f64 = Real(kMostTurning);
    Call(ctx, base, bits_read_speed, message, kTurningName, out + 60, 0u, 0u, 8u);
    return True(Call(ctx, base, motion_is_sensible, out)) ? 1 : 0;
})

// Does a description of where something is and how it moves make sense?
//   In:  r3 the description, as above
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82410130, motion_is_sensible, {
    const uint32_t motion = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (motion == 0 || Load32(motion) == kNone || Load8(motion + 8) >= 16)
        return 0;
    const auto IsFinite = [&](uint32_t vector) { return True(Call(ctx, base, vector3d_is_finite, vector)); };
    return IsFinite(motion + 12) && True(Call(ctx, base, vectors_are_perpendicular_units, motion + 24, motion + 36))
        && IsFinite(motion + 48) && IsFinite(motion + 60) ? 1 : 0;
})
