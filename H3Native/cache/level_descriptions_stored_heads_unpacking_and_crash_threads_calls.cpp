// The descriptions of the levels, the heads of stored files, zlib's function for unpacking, and the threads in a crash file.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82103AD8, get_current_thread_id);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(822A7020, program_place_get);
H3_GAME_FUNCTION(822A7B80, minidump_write_threads);
H3_GAME_FUNCTION(822A7D08, crash_file_write_registers);
H3_GAME_FUNCTION(822A9DF8, minidump_add_stream);
H3_GAME_FUNCTION(8239B650, inflate_blocks_reset);
H3_GAME_FUNCTION(8239B808, inflate_blocks);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::atomics::Add;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // ---- descriptions of levels ----

    // The files were made on a PC, where the lowest byte of a number comes first
    uint32_t Turned32(uint32_t number, bool isTurned) { return isTurned ? __builtin_bswap32(number) : number; }

    // Copies a text of wide letters. A turned one gets its letters turned back one by one, also those behind its end
    void CopyWideText(uint32_t to, uint32_t from, uint32_t letters, bool isTurned)
    {
        for (uint32_t i = 0; i < letters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (letters - 1) * 2, 0);
        for (uint32_t i = 0; isTurned && i < letters; ++i)
            Store16(to + i * 2, __builtin_bswap16(uint16_t(Load16(to + i * 2))));
    }

    constexpr uint32_t kNameLetters = 32, kTextLetters = 128, kPathBytes = 256;

    // ---- zlib ----

    // The stream {the packed bytes, +4 how many, +8 how many there were, .., +24 a message, +28 the state, .., +48 the check number}
    constexpr uint32_t kNextIn = 0, kLeftIn = 4, kTotalIn = 8, kMessage = 24, kState = 28, kCheckNumber = 48;

    enum InflateResult : uint32_t
    {
        kOk = 0,
        kStreamEnd = 1,
        kNeedsDictionary = 2,
        kStreamError = uint32_t(-2),
        kDataError = uint32_t(-3),
        kBufferError = uint32_t(-5),
    };

    // What comes next in the stream. The numbers of four bytes are read one byte at a time
    enum InflateStep : uint32_t
    {
        kMethod = 0,
        kFlags = 1,
        kDictionary4 = 2,
        kDictionary3 = 3,
        kDictionary2 = 4,
        kDictionary1 = 5,
        kDictionaryMissing = 6,
        kBlocks = 7,
        kCheck4 = 8,
        kCheck3 = 9,
        kCheck2 = 10,
        kCheck1 = 11,
        kIsDone = 12,
        kIsBad = 13,
    };
}

// Takes the description of a level, as it stands in its file, into the table of the campaign's levels or into that of the levels for multiplayer
// games.
//   In:  r3 description: {.., +12 the number of the level, +16 bits, see Level, +20 its name in 12 languages, 32 wide letters each, +788 a text
//        about it, 128 letters each, +3860 the name of its picture, +4116 the name of its file, +4372 and +4376 two numbers, +4380 13 bytes about
//        multiplayer games, .., +4400 four places where one can begin, 3,848 bytes each {(byte) 1 if it is there, .., +2 (2 bytes) the parts of
//        the level that are loaded for it, .., +8 its names, +776 its texts}}
//        r4 (byte) isTurned: 1 if the lowest byte of each number comes first
//        r5 folder: in which folder its files are, if it was downloaded
//        r6 (byte) isDownloaded: 1 if it comes from a downloaded packet
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E6B28, level_description_take, {
    enum Level : uint32_t { kIsDownloaded = 1 << 0, kIsMenu = 1 << 4, kIsCampaign = 1 << 5, kIsMatch = 1 << 6 };
    constexpr uint32_t kOneOf[] = { 1 << 7, 1 << 8, 1 << 9 };  // only the first of these bits counts
    constexpr uint32_t kMenuEntry = kCampaigns + 16;           // the menu has only one level, which isn't in a table
    constexpr uint32_t kLockNumber = 22, kLevelSize = 864, kPlacesSize = 1292, kPlaceInFile = 3848, kMostPlaces = 4;
    constexpr uint32_t kFolderOfMaps = 0x82000E18;                             // "d:\maps\"
    constexpr uint32_t kInFolder = 0x8203D118;                                 // "%s\%s"
    constexpr uint32_t kInMaps = 0x8203BA04, kInMapsImages = 0x8203D1A4;       // "%s%s", "%simages\%s"
    const uint32_t description = ctx.r3.u32, folder = ctx.r5.u32;
    const bool isTurned = True(ctx.r4.u32), isDownloaded = True(ctx.r6.u32);
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, lock_take, kLockNumber);
    const auto Release = [&] {
        Add(base, kLevelsLockDepth, -1);
        return Call(ctx, base, __imp__RtlLeaveCriticalSection, kLevelsLock);
    };
    uint32_t language = Load32(kConsoleLanguage);
    if (language == kNone)
    {
        language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, language);
    }
    const uint32_t bits = Turned32(Load32(description + 16), isTurned);

    // Which table is it for? Take a new entry there
    uint32_t level = kMenuEntry;
    if ((bits & kIsMenu) == 0)
    {
        if ((bits & (kIsCampaign | kIsMatch)) == 0)
            return Release();
        const uint32_t table = Load32((bits & kIsCampaign) != 0 ? kCampaignLevels : kMatchLevels);
        const uint32_t number = Call(ctx, base, datum_new, table);
        if (number == kNone)
            return Release();
        level = Load32(table + 68) + (number & 0xFFFF) * kLevelSize;
        if (level == 0)
            return Release();
    }

    // {.., +2 (2 bytes) bits, +4 its number, +8 its name, +72 the text about it, +328 where its file is, +584 where its picture is, +840 ..}
    uint32_t newBits = (isDownloaded ? kIsDownloaded : 0) | (bits & 0xE);
    newBits |= (bits & kIsMenu) != 0 ? kIsMenu : (bits & kIsCampaign) != 0 ? kIsCampaign : bits & kIsMatch;
    for (const uint32_t bit : kOneOf)
        if ((bits & bit) != 0)
        {
            newBits |= bit;
            break;
        }
    Store16(level + 2, newBits);
    Store32(level + 4, Turned32(Load32(description + 12), isTurned));
    CopyWideText(level + 8, description + 20 + language * kNameLetters * 2, kNameLetters, isTurned);
    CopyWideText(level + 72, description + 788 + language * kTextLetters * 2, kTextLetters, isTurned);
    Store32(level + 840, Turned32(Load32(description + 4372), isTurned));
    Store32(level + 844, Turned32(Load32(description + 4376), isTurned));
    for (uint32_t i = 0; i < 13; ++i)
        Store8(level + 848 + i, Load8(description + 4380 + i));

    // The places in the campaign where one can begin have a table of their own
    if ((Load16(level + 2) & kIsCampaign) != 0)
        if (const uint32_t number = Call(ctx, base, datum_new, Load32(kLevelPictures)); number != kNone)
        {
            // {.., +2 (2 bytes) how many, +4 the number of the level, +8 their names, +264 the texts about them, +1288 which parts are loaded}
            const uint32_t places = Load32(Load32(kLevelPictures) + 68) + (number & 0xFFFF) * kPlacesSize;
            uint32_t count = 0;
            for (uint32_t i = 0; i < kMostPlaces; ++i)
            {
                const uint32_t place = description + 4400 + i * kPlaceInFile;
                if (Load8(place) == 0)
                    continue;
                CopyWideText(places + 8 + i * kNameLetters * 2, place + 8 + language * kNameLetters * 2, kNameLetters, isTurned);
                CopyWideText(places + 264 + i * kTextLetters * 2, place + 776 + language * kTextLetters * 2, kTextLetters, isTurned);
                Store8(places + 1288 + i, Load8(place + (isTurned ? 2 : 3)));
                ++count;
            }
            Store16(places + 2, count);
            Store32(places + 4, Load32(level + 4));
        }

    // Where its files are
    const uint32_t file = level + 328, picture = level + 584;
    if (isDownloaded)
    {
        Call(ctx, base, text_print_limited, file, kPathBytes, kInFolder, folder, description + 4116);
        Call(ctx, base, text_print_limited, picture, kPathBytes, kInFolder, folder, description + 3860);
    }
    else
    {
        Store32(kMapsFolder, kFolderOfMaps);
        Call(ctx, base, text_print_limited, file, kPathBytes, kInMaps, kFolderOfMaps, description + 4116);
        Store32(kMapsFolder, kFolderOfMaps);
        Call(ctx, base, text_print_limited, picture, kPathBytes, kInMapsImages, kFolderOfMaps, description + 3860);
    }
    return Release();
})

// Looks whether the head of a stored file can be right: nothing stands behind the ends of its texts, its numbers are possible, and they fit to its
// kind.
//   In:  r3 head: {a number, 8 bytes, +8 the name, 16 wide letters, +40 the text about it, 128 letters, +168 who has made it, 16 letters, +184 the
//        kind of file, .., +189 three bytes that must be 0, .., +220 the campaign, or -1, .., +228 the kind of game, 0 for the campaign, +232 the
//        difficulty, or -1, +236 (2 bytes) the playlist, or -1, +238 (2 bytes) must be 0}
//   Out: r3 = 1 if it is in order
// (name unconfirmed)
H3_REPLACE_INT(821E8D88, stored_head_is_in_order, {
    constexpr uint32_t kFirstRules = 1, kLastRules = 9, kChangedMap = 10, kFilm = 11, kPicture = 13;  // kinds of files
    constexpr uint32_t kKinds = 14, kKindsOfGames = 11, kDifficulties = 4, kNoPlaylist = 0xFFFF;
    const uint32_t head = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t zeros = frame.Address(0);
    for (uint32_t i = 0; i < 3; ++i)
        Store8(zeros + i, 0);
    // Behind the end of a text there may only be zeros
    const auto IsClean = [&](uint32_t text, uint32_t letters, uint32_t letterSize) {
        const auto Letter = [&](uint32_t i) { return letterSize == 2 ? Load16(text + i * 2) : Load8(text + i); };
        uint32_t i = 0;
        while (i < letters && Letter(i) != 0)
            ++i;
        while (i < letters && Letter(i) == 0)
            ++i;
        return i == letters;
    };
    const uint32_t kind = Load32(head + 184), game = Load32(head + 228), difficulty = Load32(head + 232);
    bool isGood = IsClean(head + 8, 16, 2) && IsClean(head + 40, 128, 1) && IsClean(head + 168, 16, 1) && CompareBytes(head + 189, zeros, 3) == 0
        && Load16(head + 238) == 0 && game < kKindsOfGames && kind < kKinds;
    // (The original forgets all that it has found out up to here if there is no difficulty)
    isGood = (isGood && difficulty < kDifficulties) || difficulty == kNone;

    const bool hasNoPlaylist = Load16(head + 236) == kNoPlaylist;
    if (kind >= kFirstRules && kind <= kLastRules)
        return isGood && game != 0 && difficulty == kNone && hasNoPlaylist;
    if (kind == kChangedMap)
        return isGood && difficulty == kNone && hasNoPlaylist;
    // Films and pictures from the campaign know the difficulty
    if (kind >= kFilm && kind <= kPicture && Load32(head + 220) != kNone)
        return isGood && game == 0 && difficulty != kNone;
    return isGood;
})

// (zlib: inflate) Unpacks as much as possible: first the head of the stream, then its blocks, and at the end it compares a check number.
//   In:  r3 stream: see kNextIn and what follows; its state is {the next step, +4 the number that is compared, or how something was packed, +8 the
//        number as it stands in the stream, +12 1 if there is neither head nor check number, +16 how large the window may be (as a power of 2),
//        +20 the state of the blocks}
//        r4 flush: 4 if all has to be unpacked now
//   Out: r3 = see InflateResult
H3_REPLACE_INT(82399238, inflate, {
    constexpr uint32_t kFinish = 4, kDeflated = 8, kHasDictionary = 0x20;
    constexpr uint32_t kUnknownMethod = 0x82043D9C, kInvalidWindow = 0x82043DB8, kBadHead = 0x82043DCC;  // messages
    constexpr uint32_t kNeedsDictionaryText = 0x82043DE4, kBadCheck = 0x82043DF4;
    constexpr uint32_t kNumber = 4, kExpected = 8, kHasNoHead = 12, kWindowBits = 16, kBlocksState = 20;  // in the state
    const uint32_t stream = ctx.r3.u32;
    if (stream == 0 || Load32(stream + kState) == 0 || Load32(stream + kNextIn) == 0)
        return kStreamError;
    // If nothing more can be done: that is only an error if all has to be unpacked now
    const uint32_t whenStuck = ctx.r4.u32 == kFinish ? kBufferError : kOk;
    uint32_t result = kBufferError;
    GuestFrame frame(ctx, base, 160);
    const auto State = [&] { return Load32(stream + kState); };
    const auto GoTo = [&](uint32_t step) { Store32(State(), step); };
    // The stream is broken
    const auto Fail = [&](uint32_t message) {
        constexpr uint32_t kCanNotSync = 5;
        GoTo(kIsBad);
        Store32(stream + kMessage, message);
        Store32(State() + kNumber, kCanNotSync);
    };
    const auto IsEmpty = [&] { return Load32(stream + kLeftIn) == 0; };
    const auto NextByte = [&] {
        result = whenStuck;
        Store32(stream + kLeftIn, Load32(stream + kLeftIn) - 1);
        Store32(stream + kTotalIn, Load32(stream + kTotalIn) + 1);
        const uint32_t next = Load32(stream + kNextIn), byte = Load8(next);
        Store32(stream + kNextIn, next + 1);
        return byte;
    };
    for (;;)
    {
        const uint32_t step = Load32(State());
        switch (step)
        {
        // The head of the stream: two bytes {how it is packed, bits}
        case kMethod:
        {
            if (IsEmpty())
                return result;
            const uint32_t method = NextByte();
            Store32(State() + kNumber, method);
            if ((method & 0xF) != kDeflated)
                Fail(kUnknownMethod);
            else if ((method >> 4) + 8 > Load32(State() + kWindowBits))
                Fail(kInvalidWindow);
            else
                GoTo(kFlags);
            break;
        }
        case kFlags:
        {
            if (IsEmpty())
                return result;
            const uint32_t flags = NextByte();
            if (((Load32(State() + kNumber) << 8) + flags) % 31 != 0)
                Fail(kBadHead);
            else
                GoTo((flags & kHasDictionary) != 0 ? kDictionary4 : kBlocks);
            break;
        }
        // Numbers of four bytes, one byte at a time: which dictionary was used, and at the end the check number
        case kDictionary4:
        case kDictionary3:
        case kDictionary2:
        case kDictionary1:
        case kCheck4:
        case kCheck3:
        case kCheck2:
        case kCheck1:
        {
            // The highest byte comes first
            const bool isCheck = step >= kCheck4;
            const uint32_t left = (isCheck ? kCheck1 : kDictionary1) - step;
            if (IsEmpty())
                return result;
            const uint32_t part = NextByte() << (left * 8);
            Store32(State() + kExpected, (left == 3 ? 0 : Load32(State() + kExpected)) + part);
            if (left != 0)
            {
                GoTo(step + 1);
                break;
            }
            if (!isCheck)
            {
                // The caller has to give the dictionary with this number
                Store32(stream + kCheckNumber, Load32(State() + kExpected));
                GoTo(kDictionaryMissing);
                return kNeedsDictionary;
            }
            if (Load32(State() + kNumber) != Load32(State() + kExpected))
                Fail(kBadCheck);
            else
                GoTo(kIsDone);
            break;
        }
        // The caller goes on without having given the dictionary
        case kDictionaryMissing:
            GoTo(kIsBad);
            Store32(stream + kMessage, kNeedsDictionaryText);
            Store32(State() + kNumber, 0);
            return kStreamError;
        // The blocks themselves. Behind the last one stands the check number, if the stream has one
        case kBlocks:
            result = Call(ctx, base, inflate_blocks, Load32(State() + kBlocksState), stream, result);
            if (result == kDataError)
            {
                GoTo(kIsBad);
                Store32(State() + kNumber, 0);
                break;
            }
            if (result == kOk)
                result = whenStuck;
            if (result != kStreamEnd)
                return result;
            result = whenStuck;
            Call(ctx, base, inflate_blocks_reset, Load32(State() + kBlocksState), stream, State() + kNumber);
            GoTo(Load32(State() + kHasNoHead) != 0 ? kIsDone : kCheck4);
            break;
        case kIsDone:
            return kStreamEnd;
        case kIsBad:
            return kDataError;
        default:
            return kStreamError;
        }
    }
})

// Writes the threads of the program into a crash file: how many there are, then each with its registers.
//   In:  r3 writer: what writes the file {+0 the file, +4 what crashed {.., +4 the registers then}, +8 in which thread, +12 what knows about the
//        system, .., +20 0 if the lowest byte of each number has to come first, ..}
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A78F0, crash_file_write_threads, {
    constexpr uint32_t kIsOpen = 8, kWrite = 12, kGetPosition = 20;                         // functions of the file
    constexpr uint32_t kBeginThreads = 16, kEndThreads = 20, kListThreads = 24, kGetThread = 28;  // functions of what knows about the system
    constexpr uint32_t kMostThreads = 64, kThreadSize = 2680, kRegistersSize = 2624, kEntryInFile = 48;
    constexpr uint32_t kThreadList = 3;  // which part of the file this is
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 171856);
    const uint32_t countAt = frame.Address(0), written = frame.Address(8), numbers = frame.Address(16);
    const uint32_t threads = frame.Address(272);  // {its number, .., +48 its registers}, 2,680 bytes each
    const auto AskFile = [&](uint32_t function, auto... arguments) { return CallMethod(ctx, base, Load32(writer), function, arguments...); };
    const auto AskSystem = [&](uint32_t function, auto... arguments) {
        return CallMethod(ctx, base, Load32(writer + 12), function, arguments...);
    };
    if (!True(AskFile(kIsOpen)) || Load32(writer + 12) == 0)
        return 0;
    Store32(countAt, 0);
    Call(ctx, base, memory_fill, numbers, 0u, kMostThreads * 4);
    Call(ctx, base, memory_fill, threads, 0u, kMostThreads * kThreadSize);
    AskSystem(kBeginThreads);
    AskSystem(kListThreads, numbers, kMostThreads, countAt);

    const uint32_t size = Load32(countAt) * kEntryInFile + 4;
    Call(ctx, base, minidump_add_stream, writer, AskFile(kGetPosition), size, kThreadList);
    Store32(written, Load32(countAt));
    bool isGood = false;
    if (True(AskFile(kIsOpen)))
    {
        if (Load32(writer + 20) == 0)
            Store32(written, __builtin_bswap32(Load32(written)));
        isGood = True(AskFile(kWrite, written, 4u));
    }

    for (uint32_t i = 0; i < Load32(countAt); ++i)
    {
        const uint32_t thread = threads + i * kThreadSize;
        AskSystem(kGetThread, Load32(numbers + i * 4), thread);
        const uint32_t number = Load32(thread), ownNumber = Call(ctx, base, get_current_thread_id);
        if (number == Load32(writer + 8))
            // This one has crashed: its registers were kept
            Call(ctx, base, memory_copy, thread + 48, Load32(Load32(writer + 4) + 4), kRegistersSize);
        else if (number == ownNumber)
        {
            // This one writes the file. It only knows where it is, and where its stack is
            Store64(written, 0);
            Store32(thread + 56, Call(ctx, base, program_place_get));
            Store64(thread + 80, ctx.r1.u64);
        }
    }
    isGood = isGood && True(Call(ctx, base, minidump_write_threads, writer, threads, Load32(countAt)));
    isGood = isGood && True(Call(ctx, base, crash_file_write_registers, writer, threads, Load32(countAt)));
    AskSystem(kEndThreads);
    return isGood;
})
