// Functions of the library that packs and unpacks data (zlib), and for names of players and pages that the console shows (keyboard,
// messages).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "cseries/whole_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <iterator>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(8220E4E8, shared_queue_clear);
H3_GAME_FUNCTION(822FE5D8, player_name_get_message);
H3_GAME_FUNCTION(82397AD8, deflate_flush_pending);
H3_GAME_FUNCTION(823980B0, deflate_find_longest_match);
H3_GAME_FUNCTION(823982B0, deflate_fill_window);
H3_GAME_FUNCTION(82398FD0, inflate_reset);
H3_GAME_FUNCTION(82399050, inflate_end);
H3_GAME_FUNCTION(82399BB0, deflate_make_tree);
H3_GAME_FUNCTION(82399EA0, deflate_count_lengths);
H3_GAME_FUNCTION(82399FD0, deflate_write_lengths);
H3_GAME_FUNCTION(8239AC98, deflate_flush_block);
H3_GAME_FUNCTION(8239B3B0, deflate_flush_bits);
H3_GAME_FUNCTION(8239B440, deflate_end_byte);
H3_GAME_FUNCTION(8239B650, inflate_blocks_reset);
H3_GAME_FUNCTION(8239B720, inflate_blocks_new);
H3_GAME_FUNCTION(8239C168, inflate_build_tree);
H3_GAME_FUNCTION(8239D6E0, player_name_choose);
H3_GAME_FUNCTION(8239E0E8, user_show_keyboard);
H3_GAME_FUNCTION(823D3608, simulation_type_collection_fill);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F528, game_wcscmp);  // wcscmp
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(82590D78, game_free);
H3_GAME_FUNCTION(825917C8, crt_calloc);
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(8259FF10, XShowCustomMessageComposeUI);
H3_GAME_FUNCTION(8259FF88, XShowFriendsUI);
H3_GAME_FUNCTION(8259FF90, XShowKeyboardUI);
H3_GAME_FUNCTION(8259FF98, XShowGamerCardUI);
H3_GAME_FUNCTION(826BC9C0, XInviteSend);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Places in the game's memory
    constexpr uint32_t kLengthBasesUnpack = 0x820273A0;  // the first length of each code, for unpacking
    constexpr uint32_t kLengthOrder = 0x8202741C;  // the order in which the lengths of the codes are written
    constexpr uint32_t kLengthBitsUnpack = 0x82027430;  // how many more bits each has
    constexpr uint32_t kDistanceBasesUnpack = 0x820274B0;  // the first distance of each code, for unpacking
    constexpr uint32_t kDistanceBitsUnpack = 0x82027528;  // how many more bits each has
    constexpr uint32_t kLengthExtraBits = 0x82027618;  // how many more bits a length code has
    constexpr uint32_t kDistanceExtraBits = 0x82027690;  // how many more bits a distance code has
    constexpr uint32_t kDistanceCodes = 0x82027C50;  // for each distance up to 256 the number of its code
    constexpr uint32_t kFarDistanceCodes = 0x82027D50;  // the same for longer distances, in steps of 128
    constexpr uint32_t kLengthCodes = 0x82027E50;  // for each length the number of its code
    constexpr uint32_t kLengthBases = 0x82027F50;  // the first length of each code
    constexpr uint32_t kDistanceBases = 0x82027FC8;  // the first distance of each code
    constexpr uint32_t kTooManyLengthCodes = 0x82043EF0;  // a text for an error
    constexpr uint32_t kTooFewLengthCodes = 0x82043F18;  // a text for an error
    constexpr uint32_t kTooManyLetters = 0x82043F3C;  // a text for an error
    constexpr uint32_t kTooFewLetters = 0x82043F60;  // a text for an error
    constexpr uint32_t kTooManyDistances = 0x82043F80;  // a text for an error
    constexpr uint32_t kTooFewDistances = 0x82043FA0;  // a text for an error
    constexpr uint32_t kNoDistances = 0x82043FBC;  // a text for an error
    constexpr uint32_t kVerifyName = 0x82044024;  // the text "XStringVerify"
    constexpr uint32_t kInviteName = 0x82044034;  // the text "XInviteSend"
    constexpr uint32_t kComposeName = 0x8204406C;  // the text "XShowCustomMessageComposeUI"
    constexpr uint32_t kConsoleLanguageTable = 0x82044088;  // {a language of the game, (2 bytes) its number for the console}, 10 times
    constexpr uint32_t kKeyboardName = 0x820440D8;  // the text "XShowKeyboardUI"
    constexpr uint32_t kComposeFunctions = 0x82044154;  // the functions of the page for writing a message
    constexpr uint32_t kEntitiesName = 0x820447F4;  // the text "sim. gamestate entities"
    constexpr uint32_t kInviteFunctions = 0x82045838;  // the functions of the task for inviting
    constexpr uint32_t kUsualAllocate = 0x8239B4B0;  // the library's own function that gives memory
    constexpr uint32_t kUsualFree = 0x8239B4C0;  // the library's own function that takes memory back
    constexpr uint32_t kChecksum = 0x8239B4C8;  // the function that makes the check number
    constexpr uint32_t kEntitiesPart = 0x827AC878;  // the part of memory for them
    constexpr uint32_t kMessageTaskSecondText = 0x82F09FA4;  // in the task for messages: another text
    constexpr uint32_t kMessageTaskThirdText = 0x82F0A1A4;  // and one more
    constexpr uint32_t kMessageTaskTexts = 0x82F0A3A8;  // 12 more, 516 bytes each
    constexpr uint32_t kWorldMemory = 0x83084E30;  // the memory of kSimulationWorld

    // Copies a text of 16-bit letters into a field with room for `room` of them. It ends with a 0 there in any case
    void CopyLetters(uint32_t field, uint32_t text, uint32_t room)
    {
        for (uint32_t i = 0; i < room; ++i)
        {
            const uint32_t letter = Load16(text + i * 2);
            Store16(field + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(field + (room - 1) * 2, 0);
    }

    constexpr uint32_t kFailed = 0x80004005;  // "it did not work"
    constexpr uint32_t kUserSize = 2512;
}

// What the two ways of packing (deflate_fast and deflate_slow) have in common.
//
// Packing means: where the same bytes were there before, only write how far back and how many. To find such places quickly, there is a
// table that gives, for each hash (a small number made of three bytes), the last place where these bytes were. The places before that
// with the same hash are in a second table, one behind the other. Letters and repeats are collected first; how often each one appears
// is counted, because frequent ones get short codes when the block is written.
namespace packing
{
    // Where things are in the state of packing (zlib: deflate_state). +0 is the stream: it has the data and says where to write
    constexpr uint32_t kWindowSize = 36, kWindowMask = 44, kWindow = 48;              // the last bytes of the data
    constexpr uint32_t kEarlier = 56, kNewest = 60;                                   // the two tables of places
    constexpr uint32_t kHash = 64, kHashMask = 76, kHashShift = 80;
    constexpr uint32_t kBlockStart = 84, kPlace = 100, kAhead = 108;                  // places in the window; how many bytes come after
    constexpr uint32_t kRepeat = 88, kRepeatPlace = 104;                              // the repeat that begins here: how long, and where
    constexpr uint32_t kRepeatBefore = 112, kRepeatPlaceBefore = 92;                  // and the one that began a byte before
    constexpr uint32_t kLetterWaits = 96, kLongRepeat = 120, kStrategy = 128;
    constexpr uint32_t kLetterCounts = 140, kDistanceCounts = 2432;                   // 4 bytes for each code
    constexpr uint32_t kLengths = 5776, kMostCollected = 5780, kCollected = 5784, kDistances = 5788;
    constexpr uint32_t kRoomLeft = 16;                                                // in the stream: how many bytes may still be written
    // In the stream: where the data goes, how much was written, a text about an error, the state, the program's functions for memory and
    // their owner, and the check number
    constexpr uint32_t kTarget = 12, kTotalOut = 20, kStreamMessage = 24, kStreamState = 28, kAllocate = 32, kFree = 36, kMemoryOwner = 40,
        kStreamCheck = 48;
    // In the state of unpacking a block: the bits that wait, memory for the tables, and the window: a ring with the last bytes that were unpacked
    constexpr uint32_t kWaitingBitCount = 28, kWaitingBits = 32, kTables = 36, kRing = 40, kRingEnd = 44, kReadAt = 48, kWriteAt = 52;
    constexpr uint32_t kCheckFunction = 56, kCheck = 60;
    // Values
    constexpr uint32_t kLeastRepeat = 3, kEnoughAhead = 262, kFirstLengthCode = 257;
    constexpr uint32_t kFiltered = 1, kOnlyLetters = 2;                               // strategies
    constexpr uint32_t kFinish = 4;                                                   // how to end: this is the end of the data
    constexpr uint32_t kNeedsMore = 0, kBlockIsDone = 1, kIsFinishing = 2, kIsFinished = 3;  // the answers

    // The program that uses the stream gives and takes the memory
    uint32_t Allocate(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t count, uint32_t size)
    {
        return CallIndirect(ctx, base, Load32(stream + kAllocate), Load32(stream + kMemoryOwner), count, size);
    }
    void Free(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t memory)
    {
        CallIndirect(ctx, base, Load32(stream + kFree), Load32(stream + kMemoryOwner), memory);
    }

    void Add(uint32_t at, uint32_t number) { Store32(at, Load32(at) + number); }
    void Count(uint32_t at) { Store16(at, Load16(at) + 1); }
    void MixIntoHash(uint32_t state, uint32_t byte)
    {
        Store32(state + kHash, (ShiftLeft(Load32(state + kHash), Load32(state + kHashShift)) ^ byte) & Load32(state + kHashMask));
    }
    // Notes the present place in the tables. Gives the last one before it with the same three bytes, or 0
    uint32_t NotePlace(uint32_t state)
    {
        const uint32_t place = Load32(state + kPlace);
        MixIntoHash(state, Load8(Load32(state + kWindow) + place + 2));
        const uint32_t newest = Load32(state + kNewest) + Load32(state + kHash) * 2;
        const uint32_t older = Load16(newest);
        Store16(Load32(state + kEarlier) + (place & Load32(state + kWindowMask)) * 2, older);
        Store16(newest, place);
        return older;
    }
    // Both collect one piece, and say whether the block is full
    bool Collect(uint32_t state, uint32_t distance, uint32_t lengthOrLetter)
    {
        const uint32_t collected = Load32(state + kCollected);
        Store16(Load32(state + kDistances) + collected * 2, distance);
        Store8(Load32(state + kLengths) + collected, lengthOrLetter);
        Store32(state + kCollected, collected + 1);
        return collected + 1 == Load32(state + kMostCollected) - 1;
    }
    bool AddLetter(uint32_t state, uint32_t letter)
    {
        Count(state + kLetterCounts + letter * 4);
        return Collect(state, 0, letter);
    }
    bool AddRepeat(uint32_t state, uint32_t distance, uint32_t lengthAboveLeast)
    {
        const uint32_t lengthCode = Load8(kLengthCodes + uint8_t(lengthAboveLeast));
        Count(state + kLetterCounts + (kFirstLengthCode + lengthCode) * 4);
        const uint32_t before = uint16_t(uint16_t(distance) - 1);
        const uint32_t distanceCode = before < 256 ? Load8(kDistanceCodes + before) : Load8(kFarDistanceCodes + (before >> 7));
        Count(state + kDistanceCounts + distanceCode * 4);
        return Collect(state, distance, lengthAboveLeast);
    }
    // Writes the block that has been collected and copies it to where it shall go. Says whether there is still room there
    bool WriteBlock(PPCContext& ctx, uint8_t* base, uint32_t state, bool isLast)
    {
        const uint32_t start = Load32(state + kBlockStart);
        const uint32_t data = int32_t(start) >= 0 ? Load32(state + kWindow) + start : 0;
        Call(ctx, base, deflate_flush_block, state, data, Load32(state + kPlace) - start, isLast ? 1u : 0u);
        Store32(state + kBlockStart, Load32(state + kPlace));
        Call(ctx, base, deflate_flush_pending, Load32(state));
        return Load32(Load32(state) + kRoomLeft) != 0;
    }

    // Writing a block. Codes have any number of bits, so bits are collected until there are 16, which are then written as two bytes
    constexpr uint32_t kOutput = 8, kOutputSize = 20;
    constexpr uint32_t kBits = 5808, kBitCount = 5812, kLastEndBits = 5804;          // the bits that wait, and how many
    constexpr uint32_t kLengthTree = 2676;                                            // the codes for the lengths of other codes
    constexpr uint32_t kRepeatLength = 16, kFewZeros = 17, kManyZeros = 18;           // codes that stand for the same length many times
    constexpr uint32_t kEndOfBlock = 256;                                             // a code after the 256 letters
    void WriteByte(uint32_t state, uint32_t byte)
    {
        const uint32_t size = Load32(state + kOutputSize);
        Store8(Load32(state + kOutput) + size, byte);
        Store32(state + kOutputSize, size + 1);
    }
    void WriteBits(uint32_t state, uint32_t value, uint32_t count)
    {
        const uint32_t waiting = Load32(state + kBitCount);
        const uint32_t bits = ShiftLeft(value, waiting) | Load16(state + kBits);
        if (int32_t(waiting) <= int32_t(16 - count))
        {
            Store16(state + kBits, bits);
            Store32(state + kBitCount, waiting + count);
            return;
        }
        // Not all fit: write 16 bits, the lower ones first, and keep the rest of the value
        WriteByte(state, uint8_t(bits));
        WriteByte(state, uint8_t(bits >> 8));
        Store16(state + kBits, ShiftRight(uint16_t(value), uint16_t(16 - waiting)));
        Store32(state + kBitCount, waiting + count - 16);
    }
    // A tree has 4 bytes for each thing that can be written: its code, and how many bits this has
    void WriteCode(uint32_t state, uint32_t tree, uint32_t which)
    {
        WriteBits(state, Load16(tree + which * 4), Load16(tree + which * 4 + 2));
    }

    // The lengths of all codes of a tree are written before a block. The same length many times is written as one code and how often.
    // Goes through the lengths and calls found(length, how often, whether one code for them is worth it, whether it is new) for each group
    template <class Found>
    void ForEachLength(uint32_t tree, uint32_t mostCode, Found found)
    {
        uint32_t before = kNone;
        uint32_t next = Load16(tree + 2);
        uint32_t count = 0;
        // So many must there be at least for writing it as one, and so many go into one: more for zeros
        uint32_t least = next == 0 ? 3 : 4;
        uint32_t most = next == 0 ? 138 : 7;
        for (uint32_t code = 0; int32_t(code) <= int32_t(mostCode); ++code)
        {
            const uint32_t length = next;
            next = Load16(tree + (code + 1) * 4 + 2);
            ++count;
            if (count < most && length == next)
                continue;
            found(length, count, count >= least, length != before);
            count = 0;
            before = length;
            least = next == 0 || next == length ? 3 : 4;
            most = next == 0 ? 138 : next == length ? 6 : 7;
        }
    }
}

// (zlib: deflate_fast) Packs data quickly: takes the first repeat that is found.
//   In:  r3 state: the state of packing
//        r4 flush: how to end; 4 is the end of the data
//   Out: r3 = how far it is: 0 to 3
H3_REPLACE_INT(82398690, deflate_fast, {
    const uint32_t state = ctx.r3.u32, flush = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    using namespace packing;
    uint32_t older = 0;  // where the same three bytes were before, or 0
    while (true)
    {
        // Is there enough data to look ahead? If not, and there will be more, wait for it
        if (Load32(state + kAhead) < kEnoughAhead)
        {
            Call(ctx, base, deflate_fill_window, state);
            const uint32_t ahead = Load32(state + kAhead);
            if (ahead < kEnoughAhead && flush == 0)
                return kNeedsMore;
            if (ahead == 0)
                break;
        }
        if (Load32(state + kAhead) >= kLeastRepeat)
            older = NotePlace(state);
        // The same bytes were there before, and not too far back: how many are the same?
        if (older != 0 && Load32(state + kPlace) - older <= Load32(state + kWindowSize) - kEnoughAhead && Load32(state + kStrategy) != kOnlyLetters)
            Store32(state + kRepeat, Call(ctx, base, deflate_find_longest_match, state, older));

        bool isFull = false;
        const uint32_t repeat = Load32(state + kRepeat);
        if (repeat >= kLeastRepeat)
        {
            isFull = AddRepeat(state, Load32(state + kPlace) - Load32(state + kRepeatPlace), repeat - kLeastRepeat);
            const uint32_t left = Load32(state + kAhead) - repeat;
            Store32(state + kAhead, left);
            // A short one: note all places in it, so that later data can repeat them
            if (repeat <= Load32(state + kLongRepeat) && left >= kLeastRepeat)
            {
                for (uint32_t i = repeat - 1; i != 0; --i)
                {
                    Add(state + kPlace, 1);
                    older = NotePlace(state);
                }
                Add(state + kPlace, 1);
            }
            // A long one: go on behind it, and begin a new hash with the next two bytes
            else
            {
                Add(state + kPlace, repeat);
                const uint32_t next = Load32(state + kWindow) + Load32(state + kPlace);
                Store32(state + kHash, Load8(next));
                MixIntoHash(state, Load8(next + 1));
            }
            Store32(state + kRepeat, 0);
        }
        // No repeat: the byte as it is
        else
        {
            isFull = AddLetter(state, Load8(Load32(state + kWindow) + Load32(state + kPlace)));
            Add(state + kAhead, uint32_t(-1));
            Add(state + kPlace, 1);
        }
        if (isFull && !WriteBlock(ctx, base, state, false))
            return kNeedsMore;
    }
    // The end of the data: write what is left
    const bool isLast = flush == kFinish;
    if (!WriteBlock(ctx, base, state, isLast))
        return isLast ? kIsFinishing : kNeedsMore;
    return isLast ? kIsFinished : kBlockIsDone;
})

// (zlib: deflate_slow) Packs data well: before a repeat is taken, it looks whether the next byte begins a longer one.
//   In:  r3 state: the state of packing
//        r4 flush: how to end; 4 is the end of the data
//   Out: r3 = how far it is: 0 to 3
H3_REPLACE_INT(82398AA8, deflate_slow, {
    const uint32_t state = ctx.r3.u32, flush = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    using namespace packing;
    // The byte before this place: it waits until it is clear that no longer repeat begins here
    auto addWaitingLetter = [&] { return AddLetter(state, Load8(Load32(state + kWindow) + Load32(state + kPlace) - 1)); };
    uint32_t older = 0;  // where the same three bytes were before, or 0
    while (true)
    {
        // Is there enough data to look ahead? If not, and there will be more, wait for it
        if (Load32(state + kAhead) < kEnoughAhead)
        {
            Call(ctx, base, deflate_fill_window, state);
            const uint32_t ahead = Load32(state + kAhead);
            if (ahead < kEnoughAhead && flush == 0)
                return kNeedsMore;
            if (ahead == 0)
                break;
        }
        if (Load32(state + kAhead) >= kLeastRepeat)
            older = NotePlace(state);

        // Keep the repeat that began one byte before, and look for one that begins here
        const uint32_t before = Load32(state + kRepeat);
        Store32(state + kRepeatBefore, before);
        Store32(state + kRepeatPlaceBefore, Load32(state + kRepeatPlace));
        Store32(state + kRepeat, kLeastRepeat - 1);
        if (older != 0 && before < Load32(state + kLongRepeat) && Load32(state + kPlace) - older <= Load32(state + kWindowSize) - kEnoughAhead)
        {
            if (Load32(state + kStrategy) != kOnlyLetters)
                Store32(state + kRepeat, Call(ctx, base, deflate_find_longest_match, state, older));
            // A short repeat isn't worth it if it is far away, or if the data is of a kind that has few of them
            constexpr uint32_t kShort = 5, kFar = 4096;
            const uint32_t repeat = Load32(state + kRepeat);
            if (repeat <= kShort && (Load32(state + kStrategy) == kFiltered
                || (repeat == kLeastRepeat && Load32(state + kPlace) - Load32(state + kRepeatPlace) > kFar)))
                Store32(state + kRepeat, kLeastRepeat - 1);
        }

        // The one before was at least as long: take it
        if (before >= kLeastRepeat && Load32(state + kRepeat) <= before)
        {
            const uint32_t lastPlaceToNote = Load32(state + kPlace) + Load32(state + kAhead) - kLeastRepeat;
            const bool isFull = AddRepeat(state, Load32(state + kPlace) - 1 - Load32(state + kRepeatPlaceBefore), before - kLeastRepeat);
            // Its first two bytes are behind us. Note the places of the others, as far as there is data for it
            Store32(state + kAhead, Load32(state + kAhead) - (before - 1));
            for (uint32_t i = before - 2; i != 0; --i)
            {
                Add(state + kPlace, 1);
                if (Load32(state + kPlace) <= lastPlaceToNote)
                    older = NotePlace(state);
            }
            Store32(state + kRepeatBefore, 0);
            Store32(state + kLetterWaits, 0);
            Store32(state + kRepeat, kLeastRepeat - 1);
            Add(state + kPlace, 1);
            if (isFull && !WriteBlock(ctx, base, state, false))
                return kNeedsMore;
        }
        // It wasn't: then the byte before is only a letter. This one waits now
        else if (Load32(state + kLetterWaits) != 0)
        {
            if (addWaitingLetter())
                WriteBlock(ctx, base, state, false);
            Add(state + kPlace, 1);
            Add(state + kAhead, uint32_t(-1));
            if (Load32(Load32(state) + kRoomLeft) == 0)
                return kNeedsMore;
        }
        // There is none before: this one waits
        else
        {
            Store32(state + kLetterWaits, 1);
            Add(state + kPlace, 1);
            Add(state + kAhead, uint32_t(-1));
        }
    }
    // The end of the data: write what is left
    if (Load32(state + kLetterWaits) != 0)
    {
        addWaitingLetter();
        Store32(state + kLetterWaits, 0);
    }
    const bool isLast = flush == kFinish;
    if (!WriteBlock(ctx, base, state, isLast))
        return isLast ? kIsFinishing : kNeedsMore;
    return isLast ? kIsFinished : kBlockIsDone;
})

// (zlib: inflateEnd) Ends unpacking and gives all memory back.
//   In:  r3 the stream
//   Out: r3 = 0, or an error (below 0)
H3_REPLACE_INT(82399050, inflate_end, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kStreamError = uint32_t(-2);
    using namespace packing;
    const uint32_t state = stream != 0 ? Load32(stream + kStreamState) : 0;
    if (state == 0 || Load32(stream + kFree) == 0)
        return kStreamError;
    // The state of the blocks has two pieces of memory of its own
    if (const uint32_t blocks = Load32(state + 20); blocks != 0)
    {
        Call(ctx, base, inflate_blocks_reset, blocks, stream, 0u);
        Free(ctx, base, stream, Load32(blocks + kRing));
        Free(ctx, base, stream, Load32(blocks + kTables));
        Free(ctx, base, stream, blocks);
    }
    // At last the state itself; without it, the stream can't be used any more
    Free(ctx, base, stream, Load32(stream + kStreamState));
    Store32(stream + kStreamState, 0);
    return 0;
})

// (zlib: inflateInit) Prepares unpacking with a window of 32,768 bytes.
//   In:  r3 the stream
//   Out: r3 = 0, or an error (below 0)
H3_REPLACE_INT(82399120, inflate_begin, {
    constexpr uint32_t kBadStream = uint32_t(-2), kNoMemory = uint32_t(-4), kStateSize = 24, kWindowBits = 15;
    // Parts of a stream (z_stream) and of the state that zlib keeps for it
    constexpr uint32_t kMessage = 24, kState = 28, kAllocate = 32, kFree = 36, kHandedOn = 40;
    constexpr uint32_t kHasNoHead = 12, kBits = 16, kBlocks = 20;
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (stream == 0)
        return kBadStream;
    // Who gives none gets the usual functions for memory
    const uint32_t allocate = Load32(stream + kAllocate);
    Store32(stream + kMessage, 0);
    if (allocate == 0)
    {
        Store32(stream + kHandedOn, 0);
        Store32(stream + kAllocate, kUsualAllocate);
    }
    if (Load32(stream + kFree) == 0)
        Store32(stream + kFree, kUsualFree);
    const uint32_t state = CallIndirect(ctx, base, Load32(stream + kAllocate), Load32(stream + kHandedOn), 1u, kStateSize);
    Store32(stream + kState, state);
    if (state == 0)
        return kNoMemory;
    // The state, and the part that unpacks the blocks. Data with zlib's own head and end also has a checksum
    const auto State = [&] { return Load32(stream + kState); };
    Store32(state + kBlocks, 0);
    Store32(State() + kHasNoHead, 0);
    Store32(State() + kBits, kWindowBits);
    const uint32_t checksum = Load32(State() + kHasNoHead) != 0 ? 0 : kChecksum;
    const uint32_t blocks = Call(ctx, base, inflate_blocks_new, stream, checksum, 1u << kWindowBits);
    Store32(State() + kBlocks, blocks);
    if (Load32(State() + kBlocks) == 0)
    {
        Call(ctx, base, inflate_end, stream);  // give everything back
        return kNoMemory;
    }
    Call(ctx, base, inflate_reset, stream);  // to the beginning
    return 0;
})

// (zlib: init_block) Sets the counts of all codes to 0 for a new block.
//   In:  r3 state: the state of packing
H3_REPLACE_INT(823997F0, deflate_begin_block, {
    // The three trees of codes {how often each one is used (2 bytes), its length (2 bytes)}
    constexpr uint32_t kLetters = 140, kDistances = 2432, kLengths = 2676, kEndOfBlock = 256;
    const uint32_t state = ctx.r3.u32;
    const auto Clear = [&](uint32_t tree, uint32_t count) {
        for (uint32_t i = 0; i < count; ++i)
            Store16(tree + i * 4, 0);
    };
    Clear(state + kLetters, 286);
    Clear(state + kDistances, 30);
    Clear(state + kLengths, 19);
    // How long the block would get with the usual codes and with its own, how many pieces it has, and how many repetitions
    Store32(state + 5796, 0);
    Store32(state + 5792, 0);
    Store32(state + 5800, 0);
    Store32(state + 5784, 0);
    // Each block has one sign for its end
    Store16(state + kLetters + kEndOfBlock * 4, 1);
    return ctx.r3.u32;
})

// (zlib: gen_bitlen) Finds how many bits each code gets, not more than are allowed.
//   In:  r3 state: the state of packing
//        r4 description: the description of the tree: +0 the tree, +4 its largest code, +8 fixed facts
H3_REPLACE_INT(82399958, deflate_make_code_lengths, {
    constexpr uint32_t kLengths = 16, kNodes = 573;
    // In the state: how many codes there are of each length, the nodes sorted by how often they come, where these begin, the sizes
    constexpr uint32_t kCounts = 2868, kSorted = 2900, kSortedBegin = 5196, kSize = 5792, kFixedSize = 5796;
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    const uint32_t tree = Load32(description), mostCode = Load32(description + 4), facts = Load32(description + 8);
    // The fixed facts {the fixed tree or 0, extra bits of the codes, the first code that has some, .., +16 the longest length}
    const uint32_t fixedTree = Load32(facts), extraBits = Load32(facts + 4), extraBase = Load32(facts + 8);
    const uint32_t mostLength = Load32(facts + 16);
    // A node of a tree {how often it comes, first the parent and then the length of its code}, 2 bytes each
    const auto Node = [](uint32_t ofTree, uint32_t node) { return ofTree + node * 4; };
    const auto Sorted = [&](uint32_t place) { return Load32(state + kSorted + place * 4); };
    const auto CountAt = [&](uint32_t length) { return state + kCounts + length * 2; };
    const auto AddCount = [&](uint32_t length, uint32_t by) { Store16(CountAt(length), Load16(CountAt(length)) + by); };
    for (uint32_t i = 0; i < kLengths; ++i)
        Store16(CountAt(i), 0);

    // The first one is the root. Each other node is one bit longer than its parent, which comes before it
    const uint32_t root = Load32(state + kSortedBegin);
    Store16(Node(tree, Sorted(root)) + 2, 0);
    int32_t tooLong = 0;
    for (uint32_t place = root + 1; int32_t(place) < int32_t(kNodes); ++place)
    {
        const uint32_t number = Sorted(place), node = Node(tree, number);
        uint32_t length = Load16(Node(tree, Load16(node + 2)) + 2) + 1;
        if (int32_t(length) > int32_t(mostLength))
        {
            length = mostLength;
            ++tooLong;
        }
        Store16(node + 2, length);
        if (int32_t(number) > int32_t(mostCode))
            continue;  // it isn't a code, but holds two others together
        // Count it, and add to the size that the packed data will have with this tree and with the fixed one
        AddCount(length, 1);
        const uint32_t extra = int32_t(number) >= int32_t(extraBase) ? Load32(extraBits + (number - extraBase) * 4) : 0;
        const uint32_t times = Load16(node);
        Store32(state + kSize, Load32(state + kSize) + times * (length + extra));
        if (fixedTree != 0)
            Store32(state + kFixedSize, Load32(state + kFixedSize) + times * (Load16(Node(fixedTree, number) + 2) + extra));
    }
    if (tooLong == 0)
        return ctx.r3.u32;

    // Some codes were too long and are cut off now. To make room for two of them, take the longest code that is short enough and make it
    // one bit longer: then another one fits beside it
    for (; tooLong > 0; tooLong -= 2)
    {
        uint32_t length = mostLength - 1;
        while (Load16(CountAt(length)) == 0)
            --length;
        AddCount(length, uint32_t(-1));
        AddCount(length + 1, 2);
        AddCount(mostLength, uint32_t(-1));
    }
    // Give the new lengths: the rarest codes get the longest ones
    uint32_t place = kNodes;
    for (uint32_t length = mostLength; length != 0; --length)
        for (uint32_t left = Load16(CountAt(length)); left != 0;)
        {
            const uint32_t number = Sorted(--place), node = Node(tree, number);
            if (int32_t(number) > int32_t(mostCode))
                continue;
            if (const uint32_t old = Load16(node + 2); old != length)
            {
                Store32(state + kSize, Load32(state + kSize) + (length - old) * Load16(node));
                Store16(node + 2, length);
            }
            --left;
        }
    return ctx.r3.u32;
})

// (zlib: scan_tree) Counts how often each code length appears; the same length many times is written as one code.
//   In:  r3 state: the state of packing
//        r4 the tree
//        r5 mostCode: its largest code
H3_REPLACE_INT(82399EA0, deflate_count_lengths, {
    const uint32_t state = ctx.r3.u32, tree = ctx.r4.u32, mostCode = ctx.r5.u32;
    using namespace packing;
    auto countCode = [&](uint32_t which, uint32_t times) {
        const uint32_t at = state + kLengthTree + which * 4;
        Store16(at, Load16(at) + times);
    };
    // A mark behind the last one: a length that no code has
    Store16(tree + (mostCode + 1) * 4 + 2, kNone);
    ForEachLength(tree, mostCode, [&](uint32_t length, uint32_t count, bool isWorthIt, bool isNew) {
        if (!isWorthIt)
            countCode(length, count);
        else if (length != 0)
        {
            // The length itself must come once before it is repeated
            if (isNew)
                countCode(length, 1);
            countCode(kRepeatLength, 1);
        }
        else
            countCode(count <= 10 ? kFewZeros : kManyZeros, 1);
    });
    return ctx.r3.u32;
})

// (zlib: send_tree) Writes the code lengths of a tree; the same length many times is written as one code.
//   In:  r3 state: the state of packing
//        r4 the tree
//        r5 mostCode: its largest code
H3_REPLACE_INT(82399FD0, deflate_write_lengths, {
    const uint32_t state = ctx.r3.u32, tree = ctx.r4.u32, mostCode = ctx.r5.u32;
    using namespace packing;
    const uint32_t codes = state + kLengthTree;
    ForEachLength(tree, mostCode, [&](uint32_t length, uint32_t count, bool isWorthIt, bool isNew) {
        // Too few: write each one
        if (!isWorthIt)
        {
            for (uint32_t i = 0; i < count; ++i)
                WriteCode(state, codes, length);
        }
        // 3 to 6 times the same as before. If there was another one before, it must be written once
        else if (length != 0)
        {
            if (isNew)
            {
                WriteCode(state, codes, length);
                --count;
            }
            WriteCode(state, codes, kRepeatLength);
            WriteBits(state, count - 3, 2);
        }
        // 3 to 10 zeros
        else if (count <= 10)
        {
            WriteCode(state, codes, kFewZeros);
            WriteBits(state, count - 3, 3);
        }
        // 11 to 138 zeros
        else
        {
            WriteCode(state, codes, kManyZeros);
            WriteBits(state, count - 11, 7);
        }
    });
    return ctx.r3.u32;
})

// (zlib: build_bl_tree) Makes the tree with which the code lengths are written, and finds the last one that is needed.
//   In:  r3 state: the state of packing
//   Out: r3 = the number of the last length
H3_REPLACE_INT(8239A548, deflate_make_length_tree, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    using namespace packing;
    constexpr uint32_t kMostLetter = 2836, kMostDistance = 2848, kLengthDescription = 2856;  // the largest code of the two trees; the third tree
    constexpr uint32_t kBitsNeeded = 5792;
    // How often does each length appear in the two trees? From that comes the best tree for writing the lengths
    Call(ctx, base, deflate_count_lengths, state, state + kLetterCounts, Load32(state + kMostLetter));
    Call(ctx, base, deflate_count_lengths, state, state + kDistanceCounts, Load32(state + kMostDistance));
    Call(ctx, base, deflate_make_tree, state, state + kLengthDescription);
    // The lengths are written in a certain order, the rare ones at the end. Those at the end that don't appear are left out, but three always stay
    uint32_t last = 18;
    while (last >= 3 && Load16(state + kLengthTree + Load8(kLengthOrder + last) * 4 + 2) == 0)
        --last;
    // Each one takes 3 bits, and 14 bits say how many of everything there are
    Add(state + kBitsNeeded, last * 3 + 17);
    return last;
})

// (zlib: send_all_trees) Writes the head of a block: how many codes, the lengths of the length codes, and both trees.
//   In:  r3 state: the state of packing
//        r4 letterCodes: how many codes for letters and lengths
//        r5 distanceCodes: how many codes for distances
//        r6 lengthCodes: how many codes for the code lengths
H3_REPLACE_INT(8239A648, deflate_write_trees, {
    const uint32_t state = ctx.r3.u32, letterCodes = ctx.r4.u32, distanceCodes = ctx.r5.u32, lengthCodes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    using namespace packing;
    // How many codes there are of each kind, without those that are always there
    WriteBits(state, letterCodes - kFirstLengthCode, 5);
    WriteBits(state, distanceCodes - 1, 5);
    WriteBits(state, lengthCodes - 4, 4);
    // How many bits the codes for lengths have: 3 bits for each, in a fixed order, because the last ones are often not needed
    for (uint32_t i = 0; int32_t(i) < int32_t(lengthCodes); ++i)
        WriteBits(state, Load16(state + kLengthTree + Load8(kLengthOrder + i) * 4 + 2), 3);
    // With these codes the two trees
    Call(ctx, base, deflate_write_lengths, state, state + kLetterCounts, letterCodes - 1);
    Call(ctx, base, deflate_write_lengths, state, state + kDistanceCounts, distanceCodes - 1);
    return state;
})

// (zlib: _tr_stored_block) Writes a block without packing it: three bits, its size, its size turned around, and the bytes.
//   In:  r3 state: the state of packing
//        r4 data: the bytes
//        r5 size: how many
//        r6 isLast: 1 for the last block
H3_REPLACE_INT(8239A8E8, deflate_write_stored_block, {
    const uint32_t state = ctx.r3.u32, data = ctx.r4.u32, size = ctx.r5.u32, isLast = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    using namespace packing;
    // The head: is it the last block, and its kind (two more bits, 0 for "not packed")
    WriteBits(state, isLast, 3);
    // The data begins with a whole byte
    Call(ctx, base, deflate_end_byte, state);
    Store32(state + kLastEndBits, 8);
    // The size, and once more with all bits turned around, so that the reader can check it
    WriteByte(state, uint8_t(size));
    WriteByte(state, uint8_t(size >> 8));
    WriteByte(state, uint8_t(~size));
    WriteByte(state, uint8_t(~size >> 8));
    for (uint32_t i = 0; i < size; ++i)
        WriteByte(state, Load8(data + i));
    return state;
})

// (zlib: _tr_align) Writes an empty block, so that all data before it can be unpacked; twice if the reader could need more bits.
//   In:  r3 state: the state of packing
H3_REPLACE_INT(8239AA40, deflate_write_empty_block, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    using namespace packing;
    // A block of the kind with fixed codes that only has the code for the end: 3 and 7 bits
    auto writeEmptyBlock = [&] {
        constexpr uint32_t kFixedCodes = 1;
        WriteBits(state, kFixedCodes << 1, 3);
        WriteBits(state, 0, 7);
        Call(ctx, base, deflate_flush_bits, state);
    };
    writeEmptyBlock();
    // A reader looks 9 bits ahead. If the end of the block before and this one don't have so many, write another one
    if (int32_t(Load32(state + kLastEndBits) + 1 + 10 - Load32(state + kBitCount)) < 9)
        writeEmptyBlock();
    Store32(state + kLastEndBits, 7);
    return state;
})

// (zlib: compress_block) Writes the data of a block with the two trees: letters as they are, repeats as a length and a distance.
//   In:  r3 state: the state of packing
//        r4 letterTree: the tree for letters and lengths
//        r5 distanceTree: the tree for distances
H3_REPLACE_INT(8239AF48, deflate_write_block, {
    const uint32_t state = ctx.r3.u32, letterTree = ctx.r4.u32, distanceTree = ctx.r5.u32;
    using namespace packing;
    for (uint32_t i = 0; i < Load32(state + kCollected); ++i)
    {
        const uint32_t distance = Load16(Load32(state + kDistances) + i * 2);
        const uint32_t lengthOrLetter = Load8(Load32(state + kLengths) + i);
        // A letter
        if (distance == 0)
        {
            WriteCode(state, letterTree, lengthOrLetter);
            continue;
        }
        // A repeat. Lengths that are almost the same have one code, and some bits after it say which one it is
        const uint32_t lengthCode = Load8(kLengthCodes + lengthOrLetter);
        WriteCode(state, letterTree, kFirstLengthCode + lengthCode);
        if (const uint32_t extraBits = Load32(kLengthExtraBits + lengthCode * 4); extraBits != 0)
            WriteBits(state, lengthOrLetter - Load32(kLengthBases + lengthCode * 4), extraBits);
        // The distance in the same way, with the other tree
        const uint32_t before = distance - 1;
        const uint32_t distanceCode = before < 256 ? Load8(kDistanceCodes + before) : Load8(kFarDistanceCodes + (before >> 7));
        WriteCode(state, distanceTree, distanceCode);
        if (const uint32_t extraBits = Load32(kDistanceExtraBits + distanceCode * 4); extraBits != 0)
            WriteBits(state, before - Load32(kDistanceBases + distanceCode * 4), extraBits);
    }
    WriteCode(state, letterTree, kEndOfBlock);
    // Note how many bits the end had (see deflate_write_empty_block)
    Store32(state + kLastEndBits, Load16(letterTree + kEndOfBlock * 4 + 2));
    return ctx.r3.u32;
})

// (zlib: bi_flush) Writes the bits that wait, as far as they are whole bytes.
//   In:  r3 state: the state of packing
H3_REPLACE_INT(8239B3B0, deflate_flush_bits, {
    const uint32_t state = ctx.r3.u32;
    using namespace packing;
    const uint32_t count = Load32(state + kBitCount);
    if (count == 16)
    {
        // Two whole bytes, the lower one first
        WriteByte(state, Load16(state + kBits) & 0xFF);
        WriteByte(state, Load8(state + kBits));
        Store16(state + kBits, 0);
        Store32(state + kBitCount, 0);
    }
    else if (int32_t(count) >= 8)
    {
        // One byte; the rest moves down
        WriteByte(state, Load16(state + kBits) & 0xFF);
        Store32(state + kBitCount, Load32(state + kBitCount) - 8);
        Store16(state + kBits, Load8(state + kBits));
    }
    return state;
})

// (zlib: bi_windup) Writes all bits that wait and begins with a new byte.
//   In:  r3 state: the state of packing
H3_REPLACE_INT(8239B440, deflate_end_byte, {
    const uint32_t state = ctx.r3.u32;
    using namespace packing;
    // The bits that are missing in the last byte are 0
    const int32_t count = int32_t(Load32(state + kBitCount));
    if (count > 0)
        WriteByte(state, Load16(state + kBits) & 0xFF);
    if (count > 8)
        WriteByte(state, Load8(state + kBits));
    Store16(state + kBits, 0);
    Store32(state + kBitCount, 0);
    return state;
})

// (zlib: zcalloc) Asks for memory for some things of the same size.
//   In:  r4 count: how many
//        r5 size: how many bytes each
//   Out: r3 = the memory
H3_REPLACE_INT(8239B4B0, zlib_allocate, {
    const uint32_t count = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, crt_calloc, count, size);
})

// (zlib: zcfree) Gives memory back.
//   In:  r4 the memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8239B4C0, zlib_free, {
    const uint32_t memory = ctx.r4.u32;
    return Call(ctx, base, game_free, memory);
})

// (zlib: adler32) Makes a check number of some bytes: two sums, each without the multiples of 65,521.
//   In:  r3 before: the check number of what came before
//        r4 data: the bytes, or 0 to begin
//        r5 size: how many
//   Out: r3 = the check number
H3_REPLACE_INT(8239B4C8, data_get_adler32, {
    constexpr uint32_t kDivisor = 65521;  // the biggest prime number below 65,536
    constexpr uint32_t kPortion = 5552;   // so many bytes can be added before the second sum could become too big for 32 bits
    const uint32_t before = ctx.r3.u32, data = ctx.r4.u32, size = ctx.r5.u32;
    if (data == 0)
        return 1;
    // The sum of all bytes, and the sum of all the sums on the way: so the order of the bytes matters too
    uint32_t sum = before & 0xFFFF, sumOfSums = before >> 16;
    for (uint32_t i = 0; i < size;)
    {
        const uint32_t end = i + std::min(size - i, kPortion);
        for (; i < end; ++i)
        {
            sum += Load8(data + i);
            sumOfSums += sum;
        }
        sum %= kDivisor;
        sumOfSums %= kDivisor;
    }
    return sumOfSums << 16 | sum;
})

// (zlib: inflate_blocks_reset) Begins with the first block again.
//   In:  r3 blocks: the state of the blocks
//        r4 the stream
//        r5 checkAt: gets the check number, or 0
//   Out: r3 = a leftover
H3_REPLACE_INT(8239B650, inflate_blocks_reset, {
    const uint32_t blocks = ctx.r3.u32, stream = ctx.r4.u32, checkAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    using namespace packing;
    enum Mode : uint32_t { kReadsLengths = 4, kReadsLengthCodes = 5, kUnpacks = 6 };
    if (checkAt != 0)
        Store32(checkAt, Load32(blocks + kCheck));
    // Give back what was only needed for the block in work
    const uint32_t mode = Load32(blocks);
    if (mode == kReadsLengths || mode == kReadsLengthCodes)
        Free(ctx, base, stream, Load32(blocks + 12));
    if (Load32(blocks) == kUnpacks)
        Free(ctx, base, stream, Load32(blocks + 4));
    // No bits wait, and the window is empty
    const uint32_t ring = Load32(blocks + kRing), checkFunction = Load32(blocks + kCheckFunction);
    Store32(blocks, 0);
    Store32(blocks + kWaitingBitCount, 0);
    Store32(blocks + kWaitingBits, 0);
    Store32(blocks + kWriteAt, ring);
    Store32(blocks + kReadAt, ring);
    if (checkFunction == 0)
        return ctx.r3.u32;
    // The check number of nothing is where it begins
    const uint32_t check = CallIndirect(ctx, base, checkFunction, 0u, 0u, 0u);
    Store32(blocks + kCheck, check);
    Store32(stream + kStreamCheck, check);
    return check;
})

// (zlib: inflate_blocks_new) Asks for memory for unpacking blocks.
//   In:  r3 the stream
//        r4 checkFunction: the function for the check number, or 0
//        r5 windowSize: how large the window is
//   Out: r3 = the state of the blocks, or 0
H3_REPLACE_INT(8239B720, inflate_blocks_new, {
    const uint32_t stream = ctx.r3.u32, checkFunction = ctx.r4.u32, windowSize = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    using namespace packing;
    constexpr uint32_t kStateSize = 64, kEntries = 1440, kEntrySize = 8;
    const uint32_t blocks = Allocate(ctx, base, stream, 1, kStateSize);
    if (blocks == 0)
        return 0;
    // The tables for reading codes, and the window with the last bytes that were unpacked
    const uint32_t tables = Allocate(ctx, base, stream, kEntrySize, kEntries);  // (the original asks for 8 times 1,440 bytes)
    Store32(blocks + kTables, tables);
    const uint32_t ring = tables != 0 ? Allocate(ctx, base, stream, 1, windowSize) : 0;
    if (tables != 0)
        Store32(blocks + kRing, ring);
    if (ring != 0)
    {
        // Everything is there: begin with the first block
        Store32(blocks + kCheckFunction, checkFunction);
        Store32(blocks + kRingEnd, ring + windowSize);
        Store32(blocks, 0);
        Call(ctx, base, inflate_blocks_reset, blocks, stream, 0u);
        return blocks;
    }
    // Not enough memory: give back what is there already
    if (tables != 0)
        Free(ctx, base, stream, Load32(blocks + kTables));
    Free(ctx, base, stream, blocks);
    return 0;
})

// (zlib: inflate_trees_bits) Makes the table with which code lengths are read.
//   In:  r3 lengths: the 19 lengths
//        r4 bitsAt: how many bits the table looks at; gets the real number
//        r5 treeAt: gets the table
//        r6 room: the memory for tables
//        r7 the stream
//   Out: r3 = 0, or an error (below 0)
H3_REPLACE_INT(8239C680, inflate_make_length_tree, {
    const uint32_t lengths = ctx.r3.u32, bitsAt = ctx.r4.u32, treeAt = ctx.r5.u32, room = ctx.r6.u32, stream = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    using namespace packing;
    constexpr uint32_t kDataError = uint32_t(-3), kNoMemory = uint32_t(-4), kIncomplete = uint32_t(-5), kLengthCount = 19;
    const uint32_t used = frame.Address(16);
    Store32(used, 0);
    // The function that makes the table needs some memory of its own
    const uint32_t work = Allocate(ctx, base, stream, kLengthCount, 4);
    if (work == 0)
        return kNoMemory;
    // (The last two arguments are on the stack)
    Store32(frame.Address(12), work);
    Store32(frame.Address(4), used);
    uint32_t error = Call(ctx, base, inflate_build_tree, lengths, kLengthCount, kLengthCount, 0u, 0u, treeAt, bitsAt, room);
    // The data is damaged: more or fewer codes than there can be
    if (error == kDataError)
        Store32(stream + kStreamMessage, kTooManyLengthCodes);
    else if (error == kIncomplete || Load32(bitsAt) == 0)
    {
        Store32(stream + kStreamMessage, kTooFewLengthCodes);
        error = kDataError;
    }
    Free(ctx, base, stream, work);
    return error;
})

// (zlib: inflate_trees_dynamic) Makes the two tables with which letters, lengths and distances are read.
//   In:  r3 letterCodes: how many codes for letters and lengths
//        r4 distanceCodes: how many codes for distances
//        r5 lengths: the code lengths, 4 bytes each: first those for the letters, then those for the distances
//        r6 letterBitsAt: how many bits the first table looks at
//        r7 distanceBitsAt: how many bits the second table looks at
//        r8 letterTreeAt: gets the first table
//        r9 distanceTreeAt: gets the second table
//        r10 room: the memory for tables
//        on the stack stream: the packed stream {.., +24 what went wrong, in words, .., +32 a function that gives memory, +36 one that takes
//          it back, +40 what both want to be told}
//   Out: r3 = 0, or an error (below 0)
H3_REPLACE_INT(8239C768, inflate_make_trees, {
    // The names in zlib: Z_DATA_ERROR, Z_MEM_ERROR and Z_BUF_ERROR
    constexpr uint32_t kIsDamaged = uint32_t(-3), kNoMemory = uint32_t(-4), kIsIncomplete = uint32_t(-5);
    constexpr uint32_t kPlainLetters = 257;  // the 256 bytes and "end"; the codes behind them are lengths
    const uint32_t letterCodes = ctx.r3.u32, distanceCodes = ctx.r4.u32, lengths = ctx.r5.u32, letterBitsAt = ctx.r6.u32,
        distanceBitsAt = ctx.r7.u32, letterTreeAt = ctx.r8.u32, distanceTreeAt = ctx.r9.u32, room = ctx.r10.u32;
    const uint32_t stream = Load32(ctx.r1.u32 + 84);
    GuestFrame frame(ctx, base, 128);
    const uint32_t roomUsed = frame.Address(16);
    Store32(roomUsed, 0);
    const uint32_t work = CallIndirect(ctx, base, Load32(stream + 32), Load32(stream + 40), 288u, 4u);
    if (work == 0)
        return kNoMemory;

    const auto Build = [&](uint32_t from, uint32_t count, uint32_t plainCodes, uint32_t bases, uint32_t bits, uint32_t treeAt,
                           uint32_t bitsAt) {
        // The ninth and the tenth argument
        Store32(frame.Address(12), work);
        Store32(frame.Address(4), roomUsed);
        return Call(ctx, base, inflate_build_tree, from, count, plainCodes, bases, bits, treeAt, bitsAt, room);
    };
    // Gives the memory back, and notes what was wrong
    const auto End = [&](uint32_t answer, uint32_t words) {
        if (words != 0)
            Store32(stream + 24, words);
        CallIndirect(ctx, base, Load32(stream + 36), Load32(stream + 40), work);
        return answer;
    };

    // The table for letters and lengths
    const uint32_t error = Build(lengths, letterCodes, kPlainLetters, kLengthBasesUnpack, kLengthBitsUnpack, letterTreeAt, letterBitsAt);
    if (error == kIsDamaged)
        return End(kIsDamaged, kTooManyLetters);
    if (error == kNoMemory)
        return End(kNoMemory, 0);
    if (error != 0 || Load32(letterBitsAt) == 0)
        return End(kIsDamaged, kTooFewLetters);

    // The table for distances. It may be empty if there are only plain letters
    const uint32_t distanceError = Build(lengths + letterCodes * 4, distanceCodes, 0, kDistanceBasesUnpack, kDistanceBitsUnpack,
        distanceTreeAt, distanceBitsAt);
    if (distanceError == kIsDamaged)
        return End(kIsDamaged, kTooManyDistances);
    if (distanceError == kIsIncomplete)
        return End(kIsDamaged, kTooFewDistances);
    if (distanceError == kNoMemory)
        return End(kNoMemory, 0);
    if (distanceError != 0 || (Load32(distanceBitsAt) == 0 && letterCodes > kPlainLetters))
        return End(kIsDamaged, kNoDistances);
    return End(0, 0);
})

// (zlib: inflate_flush) Copies the unpacked data from the window to where it shall go; the window is a ring, so this can be two pieces.
//   In:  r3 blocks: the state of the blocks
//        r4 the stream
//        r5 error: the result until now
//   Out: r3 = the result
H3_REPLACE_INT(8239C940, inflate_flush, {
    const uint32_t blocks = ctx.r3.u32, stream = ctx.r4.u32, error = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    using namespace packing;
    constexpr uint32_t kNoProgress = uint32_t(-5);
    uint32_t result = error, target = Load32(stream + kTarget), read = Load32(blocks + kReadAt);
    // Copies from the window up to a certain place, as much as fits
    const auto CopyUpTo = [&](uint32_t end) {
        const uint32_t room = Load32(stream + kRoomLeft), count = std::min(end - read, room);
        if (count != 0 && result == kNoProgress)
            result = 0;
        Store32(stream + kRoomLeft, room - count);
        Add(stream + kTotalOut, count);
        // Go on with the check number
        if (const uint32_t checkFunction = Load32(blocks + kCheckFunction); checkFunction != 0)
        {
            const uint32_t check = CallIndirect(ctx, base, checkFunction, Load32(blocks + kCheck), read, count);
            Store32(blocks + kCheck, check);
            Store32(stream + kStreamCheck, check);
        }
        Call(ctx, base, memory_copy, target, read, count);
        target += count;
        read += count;
    };
    // If the new data goes on at the beginning of the window, first only the part up to its end
    const uint32_t written = Load32(blocks + kWriteAt);
    CopyUpTo(read > written ? Load32(blocks + kRingEnd) : written);
    if (const uint32_t ringEnd = Load32(blocks + kRingEnd); read == ringEnd)
    {
        // Then the rest from its beginning
        read = Load32(blocks + kRing);
        if (Load32(blocks + kWriteAt) == ringEnd)
            Store32(blocks + kWriteAt, read);
        CopyUpTo(Load32(blocks + kWriteAt));
    }
    Store32(stream + kTarget, target);
    Store32(blocks + kReadAt, read);
    return result;
})

// Says whether a name is one of the 83 names that the game gives to players without a name of their own.
//   In:  r3 the name
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8239D5F8, player_name_is_from_list, {
    constexpr uint32_t kNames = 83, kRoom = 16;
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 592);
    // From the settings of the whole game to those for multiplayer {.., +12 the texts}
    const uint32_t gameGlobals = Load32(kGameGlobalsTag), tag = gameGlobals != 0 ? Load32(gameGlobals + 416) : kNone;
    if (tag == kNone || int32_t(Load32(TagData(tag))) <= 0)
        return 0;
    const uint32_t settings = Load32(TagData(tag) + 4), texts = settings + 12;
    if (Load32(texts) == kNone)
        return 0;
    const uint32_t shortText = frame.Address(0), text = frame.Address(32);
    bool isFromList = false;
    for (uint32_t i = 0; i < kNames; ++i)
    {
        // A player's name has at most 15 letters
        Store16(text, 0);
        const uint32_t nameId = Call(ctx, base, player_name_get_message, i);
        Call(ctx, base, text_list_find, Load32(texts), nameId, text);
        CopyLetters(shortText, text, kRoom);
        if (Call(ctx, base, game_wcscmp, shortText, name) == 0)
            isFromList = true;
    }
    return isFromList;
})

// Chooses one of the 83 names of the game by chance.
//   In:  r3 name: gets the name (16 letters)
//   Out: r3 = 1, or 0 if there is no list
H3_REPLACE_INT(8239D6E0, player_name_choose, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 528);
    constexpr uint32_t kMultiplayerTag = 416, kNameCount = 83, kLetters = 16;
    const uint32_t globals = Load32(kGameGlobalsTag), multiplayer = globals != 0 ? Load32(globals + kMultiplayerTag) : kNone;
    if (multiplayer == kNone)
        return 0;
    // The part that all kinds of matches share: {.., +12 the list with names for players, ..}
    const uint32_t shared = TagData(multiplayer);
    if (int32_t(Load32(shared)) <= 0 || Load32(Load32(shared + 4) + 12) == kNone)
        return 0;
    const uint32_t names = Load32(Load32(shared + 4) + 12), text = frame.Address(0);
    Store16(text, 0);
    // The next random number, from the row of the network code
    Store32(NetworkRandomSeed(), Load32(NetworkRandomSeed()) * 0x19660D + 0x3C6EF35F);
    const uint32_t nameId = Call(ctx, base, player_name_get_message, Load16(NetworkRandomSeed()) * kNameCount >> 16);
    Call(ctx, base, text_list_find, names, nameId, text);
    Call(ctx, base, ustrncpy, name, text, kLetters);
    return 1;
})

// Chooses a name of the game by chance that no other player has. It tries a hundred times.
//   In:  r3 name: gets the name (16 letters)
//        r6 usedNames: sixteen places of names, or 0 for none
//   Out: r3 = 1 if it is one that nobody has
H3_REPLACE_INT(8239D7B8, player_name_choose_unused, {
    constexpr int32_t kMostTries = 100, kPlayers = 16, kNameBytes = 32;
    const uint32_t name = ctx.r3.u32, usedNames = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const auto IsUsed = [&] {
        for (int32_t player = 0; player < kPlayers; ++player)
        {
            const uint32_t used = Load32(usedNames + uint32_t(player) * 4);
            if (used != 0 && Call(ctx, base, game_wcscmp, used, name) == 0)  // 0: the texts are the same
                return true;
        }
        return false;
    };
    // Begin with everything 0
    Call(ctx, base, memory_fill, name, 0u, uint32_t(kNameBytes));
    for (int32_t tries = 0; tries < kMostTries; ++tries)
    {
        if (!True(Call(ctx, base, player_name_choose, name)))
            return 0;
        if (!IsUsed())
            return 1;
    }
    return 0;
})

// Gives the name of a task of the console: "XStringVerify", which tests whether a text is allowed.
//   Out: r3 = the name
H3_REPLACE_INT(8239DA40, verify_task_get_name, {
    return kVerifyName;
})

// Gives the name of a task of the console: "XInviteSend", which invites friends.
//   Out: r3 = the name
H3_REPLACE_INT(8239DA50, invite_task_get_name, {
    return kInviteName;
})

// Gives the name of a task of the console: "XShowCustomMessageComposeUI", the page for writing a message.
//   Out: r3 = the name
H3_REPLACE_INT(8239DA60, message_task_get_name, {
    return kComposeName;
})

// Opens the page of the console for writing a message to other players. The texts for its button are prepared for each language.
//   In:  r3 task: the task {.., +8 the user, .., +16 (12 bytes) and +28 (33 letters) and +64 (92 bytes) what the message carries along, ..,
//        +156, +668 and +1180 three texts, .., +1696 the text of the button in each of the game's languages, 516 bytes each, ..}
//        r4 later: where the console tells how it ended
//   Out: r3 = 0, or an error
// (name unconfirmed)
H3_REPLACE_INT(8239DA70, message_task_start, {
    constexpr uint32_t kUser = 8, kButtonTexts = 1696, kButtonTextSize = 516;  // in the task
    // Room for 4 buttons {which one, +4 its text, +52 bits, +56 its text for each language {the language, the text}}, and how many there are
    constexpr uint32_t kButtons = 7884, kButtonSize = 628, kButtonCount = 10396, kMostButtons = 4;
    constexpr uint32_t kText = 4, kBits = 52, kTexts = 56, kTextSize = 52, kIsUsed = 1, kButtonNumber = 3;
    constexpr uint32_t kCarried = 10400, kCarriedSize = 144;                   // what goes along with the message: for the game that gets it
    constexpr uint32_t kLanguages = 12, kConsoleLanguages = 10, kEnglish = 0;  // how many the game has, and how many of them the console has
    constexpr uint32_t kFailed = 0x80004005, kUserSize = 2512;
    const uint32_t task = ctx.r3.u32, later = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const auto CopyText = [](uint32_t to, uint32_t from) {
        constexpr uint32_t kLetters = 23;
        for (uint32_t i = 0; i < kLetters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (kLetters - 1) * 2, 0);
    };

    // One button, with its text in all languages that the console knows as well. The English one is for all others
    Call(ctx, base, memory_fill, task + kButtons, 0u, kMostButtons * kButtonSize);
    Store32(task + kButtonCount, 0);
    Store32(task + kButtons, kButtonNumber);
    const uint32_t button = task + kButtons + Load32(task + kButtonCount) * kButtonSize;
    uint32_t text = button + kTexts;
    for (uint32_t language = 0; language < kLanguages; ++language)
        for (uint32_t i = 0; i < kConsoleLanguages; ++i)
        {
            const uint32_t entry = kConsoleLanguageTable + i * 8, from = task + kButtonTexts + language * kButtonTextSize;
            if (Load32(entry) != language)
                continue;
            if (language == kEnglish)
                CopyText(button + kText, from);
            Store32(text, Load16(entry + 4));
            CopyText(text + 4, from);
            text += kTextSize;
        }
    Store32(button + kBits, kIsUsed);
    Store32(task + kButtonCount, Load32(task + kButtonCount) + 1);

    // What the message carries along
    Store64(task + kCarried, Load64(task + 16));
    Store32(task + kCarried + 8, Load32(task + 24));
    Call(ctx, base, csstrncpy, task + kCarried + 12, task + 28, 33u);
    Call(ctx, base, memory_copy, task + kCarried + 48, task + 64, 92u);
    if (!True(Call(ctx, base, local_user_is_online, kConsoleUsers + Load32(task + kUser) * kUserSize)))
        return kFailed;
    // Seven more arguments, on the stack: 0, the buttons, how many, what is carried along, its size, 0, and where to tell how it ended
    Store32(frame.Address(4), 0);
    Store32(frame.Address(12), task + kButtons);
    Store32(frame.Address(20), Load32(task + kButtonCount));
    Store32(frame.Address(28), task + kCarried);
    Store32(frame.Address(36), kCarriedSize);
    Store32(frame.Address(44), 0);
    Store32(frame.Address(52), later);
    return Call(ctx, base, XShowCustomMessageComposeUI, Load32(task + kUser), 0u, 0u, 0u, task + 156, task + 668, task + 1180, 0u);
})

// Empties the task for testing texts.
//   In:  r3 the task
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8239DDA0, verify_task_clear, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t left = Call(ctx, base, shared_queue_clear, task);
    Store32(task + 2060, 0);
    return left;
})

// Takes the answers of the console: for each text, 1 if it is allowed.
//   In:  r3 the task: +2060 how many texts, +2064 the answers, 1 byte each, +2094 what the console has written, 4 bytes each
//   Out: r3 as it came
H3_REPLACE_INT(8239DE70, verify_task_take_results, {
    const uint32_t task = ctx.r3.u32;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(task + 2060)); ++i)
    {
        // A number below 0 is an error: this text isn't allowed
        const int32_t result = int32_t(Load32(Load32(task + 2094) + i * 4));
        Store8(task + 2064 + i, result >= 0 ? 1 : 0);
    }
    return task;
})

// Asks the console to invite a friend, if the user is online.
//   In:  r3 the task: +8 the user, +16 the number of the friend, 8 bytes, +24 the text
//        r4 overlapped: tells when it is done
//   Out: r3 = 0, or an error
// (name unconfirmed)
H3_REPLACE_INT(8239DEC0, invite_task_start, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Without Xbox Live there are no friends
    if (!True(Call(ctx, base, local_user_is_online, kConsoleUsers + Load32(task + 8) * kUserSize)))
        return kFailed;
    return Call(ctx, base, XInviteSend, Load32(task + 8), 1u, task + 16, task + 24, overlapped);
})

// Prepares the page for writing messages and the task for inviting before the game begins.
//   Out: r3 = the page
H3_REPLACE_INT(8239DF30, message_task_construct, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kFriends = 12, kFriendTextSize = 516;
    // The page for writing: no user, and nothing is written
    Store16(kMessageTaskKind, 0);
    Store16(kMessageTaskState, 0);
    Store32(kMessageTask, kComposeFunctions);
    Store32(kMessageTaskNumber, kNone);
    Store64(kMessageTaskOwner, 0);
    Store32(kMessageTaskUser, kNone);
    Store8(kMessageTaskMark, 0);
    Store16(kMessageTaskText, 0);
    Store16(kMessageTaskSecondText, 0);
    Store16(kMessageTaskThirdText, 0);
    // A text for each of twelve
    for (uint32_t i = 0; i < kFriends; ++i)
        Store16(kMessageTaskTexts + i * kFriendTextSize, 0);
    // The task for inviting
    Store16(kInviteTaskKind, 0);
    Store16(kInviteTaskState, 0);
    Store32(kInviteTask, kInviteFunctions);
    Store32(kInviteTaskNumber, kNone);
    Store32(kInviteTaskCount, kNone);
    Call(ctx, base, memory_fill, kInviteTaskAnswer, 0u, 0x4C90u);
    Store32(kInviteTaskPlace, 0);
    return kMessageTask;
})

// Lets the console show a page about another player, if the user is online.
//   In:  r3 the user
//        r4 other: the other player
//   Out: r3 = 0, or an error
// (name unconfirmed)
H3_REPLACE_INT(8239E008, user_show_page_about_player, {
    const uint32_t user = ctx.r3.u32, other = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The page needs Xbox Live
    if (!True(Call(ctx, base, local_user_is_online, kConsoleUsers + user * kUserSize)))
        return kFailed;
    return Call(ctx, base, XShowGamerCardUI, user, other);
})

// Lets the console show the page with the friends, if the user is online.
//   In:  r3 the user
//   Out: r3 = 0, or an error
// (name unconfirmed)
H3_REPLACE_INT(8239E078, user_show_friends_page, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The page needs Xbox Live
    if (!True(Call(ctx, base, local_user_is_online, kConsoleUsers + user * kUserSize)))
        return kFailed;
    return Call(ctx, base, XShowFriendsUI, user);
})

// Lets the console show its keyboard. The bits say what is written: a name, a number, an address and so on.
//   In:  r3 the user
//        r4 bits: what kind of text
//   Out: r3 = 0, or an error
H3_REPLACE_INT(8239E0E8, user_show_keyboard, {
    // The keyboards of the console, in the order of the game's bits from bit 1 on
    constexpr uint32_t kKeyboards[] = {1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x1000, 0x2000, 0x4000};
    constexpr uint32_t kUsual = 0, kLatin = 1;
    constexpr uint32_t kFailed = 0x80004005;
    const uint32_t user = ctx.r3.u32, bits = ctx.r4.u32;
    // Handed on: the text at first, the title, the description, where to put the text, for how many letters there is room, and what tells
    // when it is done
    const uint32_t text = ctx.r5.u32, title = ctx.r6.u32, description = ctx.r7.u32;
    const uint32_t result = ctx.r8.u32, room = ctx.r9.u32, overlapped = ctx.r10.u32;
    GuestFrame frame(ctx, base, 80);
    // Which letters may be written? The lowest bit that is set counts
    uint32_t keyboard = kNone;
    for (uint32_t i = 0; i < std::size(kKeyboards) && keyboard == kNone; ++i)
        if ((bits & (2u << i)) != 0)
            keyboard = kKeyboards[i];
    if (keyboard == kNone)
    {
        // The language of the console decides: 1 to 10 have a keyboard of their own
        const uint32_t language = Call(ctx, base, XGetLanguage);
        keyboard = language >= 1 && language <= 10 ? kUsual : kLatin;
    }
    // Two more settings
    if ((bits & 0x2000) != 0)
        keyboard |= 0x10000000;
    if ((bits & 0x4000) != 0)
        keyboard |= 0x20000000;
    if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + user * 2512)))
        return kFailed;
    return Call(ctx, base, XShowKeyboardUI, user, keyboard, text, title, description, result, room, overlapped);
})

// Sets the text that stands on the keyboard page at the beginning.
//   In:  r3 the task
//        r4 text: the text (up to 256 letters), or 0 for none
H3_REPLACE_INT(8239ED28, keyboard_task_set_text, {
    const uint32_t field = ctx.r3.u32 + 528, text = ctx.r4.u32;
    if (text != 0)
        CopyLetters(field, text, 256);
    else
        Store16(field, 0);
    return ctx.r3.u32;
})

// Sets the title of the keyboard page.
//   In:  r3 the task
//        r4 text: the title (up to 64 letters), or 0 for none
H3_REPLACE_INT(8239EDB8, keyboard_task_set_title, {
    const uint32_t field = ctx.r3.u32 + 1040, text = ctx.r4.u32;
    if (text != 0)
        CopyLetters(field, text, 64);
    else
        Store16(field, 0);
    return ctx.r3.u32;
})

// Sets the text of the keyboard page that explains what to write.
//   In:  r3 the task
//        r4 text: the text (up to 256 letters), or 0 for none
H3_REPLACE_INT(8239EE48, keyboard_task_set_description, {
    const uint32_t field = ctx.r3.u32 + 1168, text = ctx.r4.u32;
    if (text != 0)
        CopyLetters(field, text, 256);
    else
        Store16(field, 0);
    return ctx.r3.u32;
})

// Gives the name of a task of the console: "XShowKeyboardUI", the page with the keyboard.
//   Out: r3 = the name
H3_REPLACE_INT(8239EED8, keyboard_task_get_name, {
    return kKeyboardName;
})

// Opens the keyboard page for a user. The text is cut if it is longer than allowed.
//   In:  r3 the task: +8 the user, +12 the bits, +1680 how many letters
//        r4 overlapped: tells when it is done
//   Out: r3 = 0, or an error
H3_REPLACE_INT(8239EEE8, keyboard_task_start, {
    constexpr uint32_t kMostLetters = 256, kFailed = 0x80004005;
    // In the task: the user, bits for the kind of text, where the user's text goes, the text at first, the title, the description, and how
    // many letters there may be (with the end)
    constexpr uint32_t kUser = 8, kBits = 12, kResult = 16, kText = 528, kTitle = 1040, kDescription = 1168, kRoom = 1680;
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t room = std::min(Load32(task + kRoom), kMostLetters);
    Store32(task + kRoom, room);
    // Cut the text if it is too long
    uint32_t length = 0;
    while (length < kMostLetters && Load16(task + kText + length * 2) != 0)
        ++length;
    if (length >= room - 1 && room > 1)
        Store16(task + kText + (room - 1) * 2, 0);
    const uint32_t user = Load32(task + kUser);
    if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + user * 2512)))
        return kFailed;
    return Call(ctx, base, user_show_keyboard, user, Load32(task + kBits), task + kText, task + kTitle, task + kDescription, task + kResult,
        Load32(task + kRoom), overlapped);
})

// Takes the text that was written, and changes three signs in it that the game's texts use for something else. A small joke is hidden here:
// who writes ".fortune" gets "My modem is on fire".
//   In:  r3 the task: +16 the text, up to 256 letters
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8239F010, keyboard_task_take_text, {
    constexpr uint32_t kLetterCount = 256;
    const uint32_t task = ctx.r3.u32, text = task + 16;
    GuestFrame frame(ctx, base, 112);
    const auto Write = [](uint32_t to, std::u16string_view letters) {
        for (uint32_t i = 0; i < letters.size(); ++i)
            Store16(to + i * 2, letters[i]);
    };
    // Is it the secret word? (9 letters with the 0 at the end)
    const uint32_t question = frame.Address(0), answer = frame.Address(32);
    Write(question, u".fortune");
    Store16(question + 16, 0);
    Write(answer, u"My modem is on fire");
    Store16(answer + 38, 0);
    const uint32_t order = Call(ctx, base, game_wcsncmp, text, question, 9u);
    if (order == 0)
    {
        // It is the secret word: the answer takes its place
        for (uint32_t i = 0; i < kLetterCount; ++i)
        {
            const uint32_t letter = Load16(answer + i * 2);
            Store16(text + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(text + (kLetterCount - 1) * 2, 0);
    }

    // < becomes [, > becomes ] and | becomes -, again and again until nothing is left to change
    // Three pairs: the sign that is looked for, and the one that takes its place
    const uint32_t pairs = frame.Address(0);
    Write(pairs, u"<[>]|-");
    bool hasChanged;
    do
    {
        hasChanged = false;
        for (uint32_t i = 0; i < kLetterCount && Load16(text + i * 2) != 0; ++i)
            for (uint32_t pair = pairs; pair != pairs + 12; pair += 4)
                if (Load16(text + i * 2) == Load16(pair))
                {
                    Store16(text + i * 2, Load16(pair + 2));
                    hasChanged = true;
                    break;
                }
    } while (hasChanged);
    return order;
})

// Says whether a kind of running game has things that are shared with others: all but 4, 6 and 8.
//   In:  r3 simulation: the state of the network game: +8 its kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8239F260, simulation_kind_has_things, {
    const uint32_t simulation = ctx.r3.u32;
    const uint32_t kind = Load32(simulation + 8);
    return h3::native::simulation_world::IsClient(kind) ? 0 : 1;
})

// Asks for memory for the list of things that the network knows, at the start of the game: at most 2,048.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8239F300, simulation_entities_initialize, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kMostEntities = 2048, kEntitySize = 16, kEntitiesOfThread = 384;
    // The table of all things that the consoles tell each other about
    Store32(Load32(ctx.r13.u32) + kEntitiesOfThread, Call(ctx, base, data_make, kEntitiesName, kMostEntities, kEntitySize, 0u, kEntitiesPart));
    Store32(kSimulationWorld, kWorldMemory);
    Store32(kSimulationWatcher, kWorldTracker);
    Store32(kSimulationTypes, kEventTracker);
    // No kind of thing and no kind of event is known at first
    Store32(kEventTracker, kNone);
    Call(ctx, base, memory_fill, kEventTrackerEntries, 0u, 128u);
    Store32(kEventTrackerSecond, kNone);
    Call(ctx, base, memory_fill, kEventTrackerSecondEntries, 0u, 256u);
    // Fill in the lists of both kinds, and how long they are
    const uint32_t thingKinds = frame.Address(0), eventKinds = frame.Address(4);
    const uint32_t last = Call(ctx, base, simulation_type_collection_fill, Load32(kSimulationTypes), thingKinds, eventKinds);
    const uint32_t types = Load32(kSimulationTypes);
    Store32(types, Load32(thingKinds));
    Store32(types + 132, Load32(eventKinds));
    // It is ready, but no match runs
    Store8(kSimulationIsEnding, 0);
    Store8(kSimulationIsFilmed, 0);
    Store8(kSimulation, 1);
    return last;
})
