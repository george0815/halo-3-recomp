// Lists of matches: reading them from a message, choosing which of them a group of players can play, and texts with commands in angle brackets.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(821B6FA8, bit_count);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(8257AE80, match_files_get_state);
H3_GAME_FUNCTION(8257FFD0, text_reader_run_command);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F850, game_iswspace);  // iswspace

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    uint32_t ReadBits(PPCContext& ctx, uint8_t* base, uint32_t reader, uint32_t count) { return Call(ctx, base, bitstream_read_bits, reader,
        count); }

    // Reads a text of 32 characters at most. If its end is missing, it is cut, and the reader has failed.
    void ReadName(PPCContext& ctx, uint8_t* base, uint32_t reader, uint32_t text)
    {
        constexpr uint32_t kSize = 32;
        for (uint32_t i = 0; i < kSize; ++i)
        {
            const uint32_t letter = ReadBits(ctx, base, reader, 8);
            Store8(text + i, letter);
            if ((letter & 0xFF) == 0)
                return;
        }
        Store8(text + kSize - 1, 0);
        Store8(reader + 20, 1);
    }

    // Finds the content of a file that came from the server, once for each file.
    //   owner: whose file it is; at: where it keeps {which file it has unpacked, the content, its size}; name and version: which kind
    //   it must be; contentAt and sizeAt: where to put the content and its size, or 0
    //   Gives the state of the file: 2 when it is there
    uint32_t UnpackFile(PPCContext& ctx, uint8_t* base, uint32_t at, uint32_t name, uint32_t version, uint32_t contentAt, uint32_t sizeAt)
    {
        const uint32_t owner = ctx.r3.u32;
        GuestFrame frame(ctx, base, 64);
        const uint32_t dataAt = frame.Address(0), dataSizeAt = frame.Address(4), known = owner + at;
        Store32(dataSizeAt, 0);
        Store32(dataAt, 0);
        const uint32_t state = Call(ctx, base, wanted_file_get_state, owner, dataAt, dataSizeAt);
        if (state != 2 || Load32(dataAt) == 0)
        {
            Store32(known + 4, 0);
            Store32(known + 8, 0);
        }
        else if (Load32(known) != Load32(owner + 1676))
        {
            const uint32_t content
                = Call(ctx, base, network_message_unpack, Load32(dataAt), Load32(dataSizeAt), name, version, 0u, known + 8);
            Store32(known + 4, content);
        }
        if (contentAt != 0)
            Store32(contentAt, Load32(known + 4));
        if (sizeAt != 0)
            Store32(sizeAt, Load32(known + 4) != 0 ? Load32(known + 8) : 0);
        return state;
    }
}

// Reads the list of files that belong to the matches from a message.
//   In:  r3 the reader, r4 where to put them: {how many, then 120 bytes each: {number, +4 kind (0 to 15), +8 and +9 (1 bit each), +12 size,
//        +16 name, +44 .. its sum (20 bytes), +64 second name, +96 its sum}}
//   Out: r3 = 1 if everything is possible
// (name unconfirmed)
H3_REPLACE_INT(8257DF38, message_read_match_files, {
    constexpr uint32_t kMost = 128, kFileSize = 120, kSumBits = 160, kKinds = 16;
    const uint32_t reader = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // Never more than there is room for
    const uint32_t count = ReadBits(ctx, base, reader, 6);
    Store32(list, count);
    bool isGood = count < kMost;
    for (uint32_t i = 0; isGood && int32_t(i) < int32_t(Load32(list)); ++i)
    {
        const uint32_t file = list + 4 + i * kFileSize;
        Store32(file, ReadBits(ctx, base, reader, 32));
        Store32(file + 4, ReadBits(ctx, base, reader, 4));
        Store8(file + 8, Call(ctx, base, bitstream_read_bool, reader));
        Store8(file + 9, Call(ctx, base, bitstream_read_bool, reader));
        Store32(file + 12, ReadBits(ctx, base, reader, 32));
        ReadName(ctx, base, reader, file + 16);
        Call(ctx, base, bitstream_read_raw, reader, file + 48, kSumBits);
        ReadName(ctx, base, reader, file + 68);
        Call(ctx, base, bitstream_read_raw, reader, file + 100, kSumBits);
        // (4 bits can't say more than that)
        isGood = Load32(file + 4) < kKinds;
    }
    return isGood ? 1 : 0;
})

// Finds out which players of a session may play a list of matches (a playlist), one bit for each player and each rule.
//   In:  r3 the list {+52 (2 bytes) its number, +96 which countries, +100 and +104 the least and the most experience, +108 and +112 the same
//          for the games played, +124 which access, +128 which kind of account: 0 or 1, 2 any}; r4 the session {+40 each machine (280 bytes), +4524
//          which players, +4540 each player (312 bytes)}; r5 where to put it: {everybody, +4 guests, +8 enough is known, +12 without a bit whose
//          meaning isn't known, +16 their machine has looked at this list, +20 the lowest number of a message that a machine has found, +24 the
//          country, +28, +32, +36 always, +40 to +60 games, experience, access, account, +64 the maps}
//   Out: r3 = -1
// (name unconfirmed)
H3_REPLACE_INT(8257E0F0, matches_check_players, {
    constexpr uint32_t kFileCount = 0x36B7C, kFiles = 0x36B8C, kFileSize = 120, kResultSize = 68, kNotLooked = 42;
    constexpr uint32_t kNoList = 0xFFFF, kAnyAccount = 2, kFirstAccount = 0, kSecondAccount = 1;
    const uint32_t list = ctx.r3.u32, session = ctx.r4.u32, result = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    // The maps that everyone must have, one bit each
    uint32_t neededMaps = 0;
    if (Call(ctx, base, match_files_get_state) == 2)
        for (int32_t i = 0; i < int32_t(Load32(kOnlineSettings + kFileCount)); ++i)
        {
            const uint32_t file = kOnlineSettings + kFiles + uint32_t(i) * kFileSize;
            // Not everyone needs this one
            if (Load8(file - 3) != 0)
                continue;
            for (uint32_t map = 0; map < 32; ++map)
                if (Load32(kMapKinds + map * 8) == Load32(file))
                {
                    neededMaps |= 1u << map;
                    break;
                }
        }
    Call(ctx, base, memory_fill, result, 0u, kResultSize);
    uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, session);
    if (player == kNone)
        return player;
    const uint32_t number = Load16(list + 52), countries = Load32(list + 96), access = Load32(list + 124), account = Load32(list + 128);
    const int32_t leastExperience = int32_t(Load32(list + 100)), mostExperience = int32_t(Load32(list + 104));
    const int32_t leastGames = int32_t(Load32(list + 108)), mostGames = int32_t(Load32(list + 112));
    for (; player != kNone; player = Call(ctx, base, bit_vector16_next_set_4524, session, player))
    {
        const uint32_t bit = ShiftBit(player), data = session + player * 312, machine = session + Load32(data + 4540) * 280;
        const auto Mark = [&](uint32_t rule, bool isFulfilled) {
            if (isFulfilled)
                Store32(result + rule, Load32(result + rule) | bit);
        };
        // Everybody, then: is a guest (their number says so), one whose meaning isn't known, and: all that must be known is there
        Mark(0, true);
        Mark(4, (Load16(data + 4624) & 0xF) == 9 && (Load16(data + 4624) & 0xC0) != 0);
        Mark(12, (Load32(data + 4660) & 2) == 0);
        Mark(8, Load8(data + 4672) != 0 && Load8(data + 4732) != 0 && Load8(data + 4800) != 0 && Load8(data + 4816) != 0);
        // Has the player's machine looked at this list already, and what did it find? The lowest number of a message counts
        const uint32_t lookedAt = Load32(machine + 208);
        Mark(16, lookedAt == number);
        if (lookedAt == kNoList)
            Store32(result + 20, kNotLooked);
        const int32_t problem = int32_t(Load32(machine + 212)), lowest = int32_t(Load32(result + 20));
        if (problem != 0 && (lowest == 0 || problem < lowest))
            Store32(result + 20, uint32_t(problem));
        Mark(64, (Load32(machine + 184) & neededMaps) == neededMaps);
        // The player's country is one of up to four
        bool isRightCountry = countries == kNone;
        for (uint32_t left = countries; left != 0 && !isRightCountry; left >>= 8)
            isRightCountry = (left & 0xFF) == (Load32(data + 4648) & 0xFF);
        Mark(24, isRightCountry);
        // Three rules that nobody can break
        Mark(28, true);
        Mark(32, true);
        Mark(36, true);
        const int32_t experience = int32_t(Load32(data + 4676)), games = int32_t(Load32(data + 4704) + Load32(data + 4692));
        Mark(48, experience >= leastExperience);
        Mark(52, mostExperience == 0 || experience <= mostExperience);
        Mark(40, games >= leastGames);
        Mark(44, mostGames == 0 || games <= mostGames);
        Mark(56, access == kNone || (Load8(data + 4638) & ShiftBit(access)) != 0);
        const bool isSecond = Load8(data + 4639) != 0;
        Mark(60, account == kAnyAccount || (account == kFirstAccount && !isSecond) || (account == kSecondAccount && isSecond));
    }
    return player;
})

// Gives the list of all matches from the file that came from the server.
//   In:  r3 what is known of matches {+20788 which file it has unpacked, the content, its size}, r4 where to put the content, r5 its size;
//        both can be 0
//   Out: r3 = the state of the file: 2 when it is there
// (name unconfirmed)
H3_REPLACE_INT(8257E548, matches_get_list_file, {
    constexpr uint32_t kFile = 20788, kName = 0x6D686466, kVersion = 3;  // "mhdf"
    return UnpackFile(ctx, base, kFile, kName, kVersion, ctx.r4.u32, ctx.r5.u32);
})

// Gives the set of games of the chosen list from the file that came from the server.
//   In:  r3 what is known of matches {+19252 which file it has unpacked, the content, its size}, r4 where to put the content, r5 its size;
//        both can be 0
//   Out: r3 = the state of the file: 2 when it is there
// (name unconfirmed)
H3_REPLACE_INT(8257E618, matches_get_game_set_file, {
    constexpr uint32_t kFile = 19252, kName = 0x67736574, kVersion = 6;  // "gset"
    return UnpackFile(ctx, base, kFile, kName, kVersion, ctx.r4.u32, ctx.r5.u32);
})

// Reads 32 numbers from a message; those that are 0 are only named.
//   In:  r3 the reader {.., +8 its size in bytes, +20 (byte) it has failed, +24 how many bits it has read}, r4 where to put {one bit for
//        each number that is 0, the numbers}
//   Out: r3 = 1 if the message was long enough
// (name unconfirmed)
H3_REPLACE_INT(8257E750, message_read_numbers, {
    const uint32_t reader = ctx.r3.u32, numbers = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t zeros = ReadBits(ctx, base, reader, 32);
    Store32(numbers, zeros);
    for (uint32_t i = 0; i < 32; ++i)
        Store32(numbers + 4 + i * 4, (zeros & 1u << i) != 0 ? 0 : ReadBits(ctx, base, reader, 32));
    // Has it read more than there is?
    const bool isTooLong = int32_t(Load32(reader + 24)) > int32_t(Load32(reader + 8) << 3);
    return isTooLong || Load8(reader + 20) != 0 ? 0 : 1;
})

// Which one of three sets do at least two agree on? If all differ: the first one, unless each has one member or none.
//   In:  r3 {three sets of bits}
//   Out: r3 = the set, or 0
// (name unconfirmed)
H3_REPLACE_INT(8257F558, sets_get_agreed, {
    const uint32_t first = Load32(ctx.r3.u32), second = Load32(ctx.r3.u32 + 4), third = Load32(ctx.r3.u32 + 8);
    GuestFrame frame(ctx, base, 32);
    // Two are the same: that one
    if (first == second || third == first)
        return first;
    if (second == third)
        return second;
    // No agreement: is there any that lets one choose between two or more?
    for (const uint32_t set : { first, second, third })
        if (set != 0 && Call(ctx, base, bit_count, set) != 1)
            return first;
    return 0;
})

// Reads a text in which words stand between commands in angle brackets, and writes what it means. Several spaces become what they were,
// line ends are left out.
//   In:  r3 the reader {its functions: +4 one word, +12 1: a word was wrong, 2: there was no room}, r4 the text (2 bytes for each letter),
//        r5 where to, r6 the room in letters
//   Out: r3 (byte) = 1 if everything could be read
// (name unconfirmed)
H3_REPLACE_INT(8257FBE8, text_expand_commands, {
    constexpr uint32_t kIsWrong = 1, kIsCut = 2, kByteOrder = 0xFEFF, kWrongByteOrder = 0xFFFE, kHardSpace = 160;
    const uint32_t reader = ctx.r3.u32, to = ctx.r5.u32, size = ctx.r6.u32;
    uint32_t text = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t readAt = frame.Address(0), writtenAt = frame.Address(4);  // how many letters one step has read and written
    Store32(reader + 12, Load32(reader + 12) & ~kIsCut);
    // The mark at the beginning says how the bytes stand
    if (Load16(text) == kWrongByteOrder)
        return 0;
    if (Load16(text) == kByteOrder)
        text += 2;
    const auto Letter = [&](uint32_t i) { return Load16(text + i * 2); };
    const auto IsBlank = [](uint32_t letter) { return letter == ' ' || letter == '\t'; };
    uint32_t count = 0, isGood = 1;
    while (Load16(text) != 0)
    {
        isGood = 0;
        uint32_t read = 0;
        // A command: its own function writes what it stands for
        if (Load16(text) == '<')
        {
            Store32(readAt, 0);
            isGood = Call(ctx, base, text_reader_run_command, reader, text, readAt, to + count * 2, size - count, writtenAt);
            if (True(isGood))
                count += Load32(writtenAt);
            read = Load32(readAt);
        }
        if (!True(isGood) && (Load32(reader + 12) & kIsWrong) == 0)
        {
            // Spaces are kept, line ends and the like are skipped
            for (read = 0; IsBlank(Letter(read)) && int32_t(count) < int32_t(size); ++read)
                Store16(to + count++ * 2, Letter(read));
            for (;; ++read)
            {
                const uint32_t letter = Letter(read);
                if ((letter != kHardSpace && Call(ctx, base, game_iswspace, letter) == 0) || IsBlank(letter))
                    break;
            }
            isGood = 1;
            if (int32_t(read) <= 0)
            {
                // A word: the reader's own function for it
                Store32(readAt, 0);
                const uint32_t function = Load32(Load32(reader) + 4);
                isGood = CallIndirect(ctx, base, function, reader, text, readAt, to + count * 2, size - count, writtenAt);
                read = Load32(readAt);
                if (True(isGood))
                    count += Load32(writtenAt);
                else
                    Store32(reader + 12, Load32(reader + 12) | kIsWrong);
            }
        }
        if (count == size)
        {
            // No more room: the last letter makes place for the end
            --count;
            if (Load16(text) != 0)
                Store32(reader + 12, Load32(reader + 12) | kIsCut);
            break;
        }
        if (!True(isGood))
            break;
        text += read * 2;
    }
    if (True(isGood))
        Store16(to + count * 2, 0);
    return isGood;
})
