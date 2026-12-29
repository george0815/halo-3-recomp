// Unpacks data that was packed the way zip files are ("deflate"). Such data consists of codes for single bytes, and of codes for "copy so
// many bytes from so far back". Frequent codes are short, rare ones are long (Huffman codes), and each part of the data brings its own codes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82314928, inflate_wait_for_more);
H3_GAME_FUNCTION(82314990, bitstream_read_byte);
H3_GAME_FUNCTION(82314BB0, inflate_bits_read);
H3_GAME_FUNCTION(82314C98, inflate_symbol_read);
H3_GAME_FUNCTION(823163B8, inflate_make_codes_and_unpack);
H3_GAME_FUNCTION(823168C0, inflate_run);
H3_GAME_FUNCTION(82317108, inflate_make_length_codes);
H3_GAME_FUNCTION(8258F458, game_abort);
H3_GAME_FUNCTION(8259FE40, SwitchToFiber);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    // The stream: what is being unpacked, and how far it is
    //   +0 64 bits that were already taken, +8 how many of them are left, less 32; +16, +304 and +336 how long the codes are, for bytes and
    //   lengths, for distances, and for these lengths themselves
    constexpr uint32_t kCodeLengths = 16, kDistanceLengths = 304, kLengthLengths = 336;
    // The codes, ready for use: 256 entries for the next 8 bits, and a tree for what is longer (see ReadCode)
    constexpr uint32_t kCodes = 356, kDistances = 1380, kLengths = 2404, kCodesTree = 3428, kDistancesTree = 5732, kLengthsTree = 5988;
    constexpr uint32_t kInput = 6140, kOutput = 6144;  // where to note how many bytes are left to read, and how much room is left
    constexpr uint32_t kNext = 6148, kLeft = 6152;     // the next byte to read, and how many there are
    constexpr uint32_t kBegin = 6156;                  // where the unpacked data begins
    constexpr uint32_t kTo = 6160, kRoom = 6164;       // where the next byte goes, and how much room there is
    constexpr uint32_t kStatus = 6172, kFiber = 6180;  // how it goes; and who provides more data ("fiber": a second line of work)
    constexpr uint32_t kBadCodes = uint32_t(-5), kBadDistance = uint32_t(-6), kNoRoom = uint32_t(-7);
    constexpr uint32_t kMostCodes = 286, kMostDistances = 30;

    // Stops because of a mistake in the data: notes how far it is and lets the other fiber go on. That one never comes back here; if it
    // did, the game would end
    void Fail(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t status)
    {
        const uint32_t input = Load32(stream + kInput);
        Store32(input, Load32(input) - Load32(stream + kLeft));
        const uint32_t output = Load32(stream + kOutput);
        Store32(output, Load32(output) - Load32(stream + kRoom));
        Store32(stream + kStatus, status);
        if (const uint32_t fiber = Load32(stream + kFiber); fiber != 0)
            Call(ctx, base, SwitchToFiber, fiber);
        Call(ctx, base, game_abort);
    }

    // Finds the code at the begin of some bits. Gives {upper half: how many bits it has, lower half: its number}
    //   bits: the next ones; later: those after the first 8
    uint32_t ReadCode(uint32_t table, uint32_t tree, uint32_t bits, uint32_t later)
    {
        uint32_t entry = Load32(table + (bits & 0xFF) * 4);
        // Below 0: the code is longer. Each further bit says left or right in the tree
        for (; int32_t(entry) < 0; later >>= 1)
            entry = Load32(tree + ((later & 1) - entry - 1) * 4);
        return entry;
    }

    // Makes the table and the tree for some codes. Only their lengths are known: the codes are given out in order, short ones first.
    //   lengths: one byte for each code, 0 = isn't used; count: how many; treeSize: how many numbers the tree has; counted, firsts and
    //   codes: room on the stack
    // Gives the number that the next part of the tree would get
    uint32_t MakeCodes(PPCContext& ctx, uint8_t* base, uint32_t count, uint32_t treeSize, uint32_t counted, uint32_t firsts, uint32_t codes)
    {
        constexpr uint32_t kLongest = 16, kQuick = 8, kTableSize = 256;
        const uint32_t stream = ctx.r3.u32, lengths = ctx.r4.u32, table = ctx.r5.u32, tree = ctx.r6.u32;
        const auto LengthOf = [&](uint32_t which) { return uint32_t(Byte(lengths + which)); };
        // How many codes are there of each length?
        for (uint32_t i = 0; i <= kLongest; ++i)
            Store32(counted + i * 4, 0);
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t slot = counted + LengthOf(i) * 4;
            Store32(slot, Load32(slot) + 1);
        }

        // So the first code of each length is known
        Store32(firsts + 4, 0);
        Store32(firsts, 0);
        uint32_t code = 0;
        for (uint32_t length = 1; length < kLongest; ++length)
        {
            code = (code + Load32(counted + length * 4)) * 2;
            Store32(firsts + (length + 1) * 4, code);
        }
        // All possible codes must be used up. Only a single code may be alone
        if (code != 1u << kLongest)
        {
            uint32_t used = 0;
            for (uint32_t length = kLongest; length > 0; --length)
            {
                used += Load32(counted + length * 4);
                if (used > 1)
                    return Call(ctx, base, inflate_wait_for_more, stream, uint32_t(-1));
            }
        }
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t slot = firsts + LengthOf(i) * 4, own = Load32(slot);
            Store32(codes + i * 4, own);
            Store32(slot, own + 1);
        }

        for (uint32_t i = 0; i < kTableSize; ++i)
            Store32(table + i * 4, 0);
        for (uint32_t i = 0; i < treeSize; ++i)
            Store32(tree + i * 4, 0);
        // The parts of the tree have numbers below 0, two for each: one for the way left, one for the way right
        uint32_t nextNode = uint32_t(-1);
        const auto FollowOrGrow = [&](uint32_t slot) {
            if (const uint32_t node = Load32(slot); node != 0)
                return node;
            const uint32_t node = nextNode;
            nextNode -= 2;
            Store32(slot, node);
            return node;
        };
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t length = LengthOf(i);
            if (length == 0)
                continue;
            // The bits of a code come the other way round in the data
            uint32_t own = Load32(codes + i * 4), turned = 0, left = length;
            do
            {
                turned = turned << 1 | (own & 1);
                own >>= 1;
            } while (--left != 0);
            const uint32_t entry = length << 16 | i;

            if (int32_t(length) <= int32_t(kQuick))
            {
                // Short: it is found at once, whatever the bits after it are
                const uint32_t step = ShiftBit(length);
                for (uint32_t at = turned; at < kTableSize; at += step)
                    Store32(table + at * 4, entry);
                continue;
            }
            // Long: the first 8 bits lead into the tree, the others through it
            uint32_t node = FollowOrGrow(table + (turned & 0xFF) * 4);
            uint32_t rest = turned >> 8;
            for (uint32_t bit = kQuick + 1; bit < length; ++bit)
            {
                node = FollowOrGrow(tree + ((rest & 1) - node - 1) * 4);
                rest >>= 1;
            }
            Store32(tree + ((rest & 1) - node - 1) * 4, entry);
        }
        return nextNode;
    }
}

// Unpacks one part of the data whose codes are ready, until its end. This is where most of the time goes, so the original keeps
// everything in registers, and brings the stream up to date only when it has to wait for more data.
//   In:  r3 the stream
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82315B70, inflate_codes, {
    constexpr uint32_t kEnd = 256, kFirstWithExtra = 265;  // numbers of codes: up to 255 they stand for a byte, from 257 on for a length
    // For each length: how many more bits follow, and the shortest it can be; and the same for distances
    constexpr uint32_t kLengthBits = 0x8202A3E8, kLengthBase = 0x8202A468;
    constexpr uint32_t kDistanceBits = 0x8202A4E8, kDistanceBase = 0x8202A568;
    constexpr uint32_t kBitMasks = 0x8202A5E8;
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    uint64_t bits = Load64(stream);
    int32_t count = int32_t(Load32(stream + 8));  // how many bits there are, less 32
    uint32_t next = Load32(stream + kNext), left = Load32(stream + kLeft), to = Load32(stream + kTo), room = Load32(stream + kRoom);
    uint32_t result = stream;

    const auto NoteAll = [&] {
        Store32(stream + kTo, to);
        Store32(stream + kRoom, room);
        Store32(stream + kNext, next);
        Store32(stream + kLeft, left);
    };
    // Leaves out some bits, and takes 32 more when there are less than 32
    const auto Skip = [&](uint32_t length) {
        bits = (length & 64) != 0 ? 0 : bits >> (length & 63);
        count -= int32_t(length);
        if (count >= 0)
            return;
        uint32_t more = 0;
        if (int32_t(left) >= 4)
        {
            more = ByteSwap(Load32(next));
            next += 4;
            left -= 4;
        }
        else
        {
            // Near the end of what is there: one byte after another, which waits for more data
            NoteAll();
            for (uint32_t i = 0; i < 4; ++i)
            {
                result = Call(ctx, base, bitstream_read_byte, stream);
                more |= result << (i * 8);
            }
            to = Load32(stream + kTo);
            room = Load32(stream + kRoom);
            next = Load32(stream + kNext);
            left = Load32(stream + kLeft);
        }
        count += 32;
        bits |= (count & 64) != 0 ? 0 : uint64_t(more) << (count & 63);
    };
    // Some codes are followed by a number of a few bits
    const auto ReadExtra = [&](uint32_t length) {
        const uint32_t value = Load32(kBitMasks + length * 4) & uint32_t(bits);
        Skip(length);
        return value;
    };
    const auto Stop = [&](uint32_t status) {
        NoteAll();
        Fail(ctx, base, stream, status);
        return result;
    };

    for (;;)
    {
        const uint32_t first = ReadCode(stream + kCodes, stream + kCodesTree, uint32_t(bits), uint32_t(bits >> 8));
        uint32_t symbol = first & 0xFFFF, length = uint32_t(int32_t(first) >> 16);
        if (symbol < kEnd)
        {
            // A byte. Often the next code stands for one as well, and there are enough bits for both
            const uint32_t rest = (length & 64) != 0 ? 0 : uint32_t(bits >> (length & 63));
            const uint32_t second = ReadCode(stream + kCodes, stream + kCodesTree, rest, rest >> 8);
            length += uint32_t(int32_t(second) >> 16);
            const uint32_t secondSymbol = second & 0xFFFF;
            const uint32_t needed = secondSymbol < kEnd ? 2 : 1;
            if (int32_t(room - needed) < 0)
                return Stop(kNoRoom);
            room -= needed;
            Store8(to++, symbol);
            if (secondSymbol < kEnd)
            {
                Store8(to++, secondSymbol);
                Skip(length);
                continue;
            }
            symbol = secondSymbol;
        }
        Skip(length);
        if (symbol == kEnd)
            break;

        // Copy something from before: first how much
        uint32_t bytes = Load32(kLengthBase + (symbol - kEnd - 1) * 4);
        if (symbol >= kFirstWithExtra)
            bytes += ReadExtra(Load32(kLengthBits + (symbol - kEnd - 1) * 4));
        if (int32_t(bytes) > int32_t(room))
            return Stop(kNoRoom);
        // Then from how far back
        const uint32_t code = ReadCode(stream + kDistances, stream + kDistancesTree, uint32_t(bits), uint32_t(bits >> 8));
        Skip(uint32_t(int32_t(code) >> 16));
        const uint32_t which = code & 0xFFFF, extra = ReadExtra(Load32(kDistanceBits + which * 4));
        const uint32_t distance = Load32(kDistanceBase + which * 4) + extra, from = to - distance;
        if (from < Load32(stream + kBegin))
            return Stop(kBadDistance);

        const bool overlaps = int32_t(bytes) > int32_t(distance);
        if (overlaps && distance == 1)
            result = Call(ctx, base, large_memset, to, uint32_t(Load8(from)), bytes);  // the same byte again and again
        else if (!overlaps && int32_t(bytes) > 8)
            result = Call(ctx, base, memory_copy_fast, to, from, bytes);
        else
            // When both overlap, this repeats what it has just written: that is meant to be so
            for (uint32_t i = 0; int32_t(i) < int32_t(bytes); ++i)
                Store8(to + i, Load8(from + i));
        to += bytes;
        room -= bytes;
    }
    NoteAll();
    Store64(stream, bits);
    Store32(stream + 8, uint32_t(count));
    return result;
})

// Unpacks a part of the data that brings its own codes: reads how long they are, makes them, and goes on with the data.
//   In:  r3 the stream
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82316440, inflate_own_codes, {
    constexpr uint32_t kOrder = 0x8202A3D4;  // in which order the lengths of the lengths' codes come: 19 bytes
    constexpr uint32_t kRepeatLast = 16;
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 416);
    const uint32_t lengths = frame.Address(0);
    const auto ReadBits = [&](uint32_t count) { return Call(ctx, base, inflate_bits_read, stream, count); };

    Call(ctx, base, large_memset, stream + kCodeLengths, 0u, 288u);
    Call(ctx, base, large_memset, stream + kDistanceLengths, 0u, 32u);
    Call(ctx, base, large_memset, stream + kLengthLengths, 0u, 19u);
    // How many codes there are, for letters and for distances
    const uint32_t codeCount = ReadBits(5) + 257;
    if (int32_t(codeCount) > int32_t(kMostCodes))
        Fail(ctx, base, stream, kBadCodes);
    const uint32_t distanceCount = ReadBits(5) + 1;
    if (int32_t(distanceCount) > int32_t(kMostDistances))
        Fail(ctx, base, stream, kBadCodes);
    const int32_t all = int32_t(codeCount + distanceCount);

    // The lengths of all codes are packed with codes, too. Those come first
    const int32_t lengthCount = int32_t(ReadBits(4) + 4);
    for (int32_t i = 0; i < lengthCount; ++i)
    {
        const uint32_t length = ReadBits(3);
        Store8(stream + kLengthLengths + Load8(kOrder + uint32_t(i)), length);
    }
    Call(ctx, base, inflate_make_length_codes, stream, stream + kLengthLengths, stream + kLengths, stream + kLengthsTree);

    // Then the lengths themselves
    for (int32_t i = 0; i < all;)
    {
        const uint32_t symbol = Call(ctx, base, inflate_symbol_read, stream, stream + kLengths, stream + kLengthsTree);
        uint32_t length = 0;
        int32_t times = 0;
        // 0 to 15 is a length; the three above that say that something comes several times
        if (int32_t(symbol) < int32_t(kRepeatLast))
        {
            length = symbol;
            times = 1;
        }
        else
        {
            switch (symbol)
            {
            case 16:
                times = int32_t(ReadBits(2) + 3);
                length = i == 0 ? 0 : Load8(lengths + uint32_t(i) - 1);
                break;
            case 17:
                times = int32_t(ReadBits(3) + 3);
                break;
            case 18:
                times = int32_t(ReadBits(7) + 11);
                break;
            }
        }
        if (i + times > all)
        {
            Fail(ctx, base, stream, kBadCodes);
            return ctx.r3.u32;
        }
        for (; times != 0; --times)
            Store8(lengths + uint32_t(i++), length);
    }
    Call(ctx, base, memory_copy_fast, stream + kCodeLengths, lengths, codeCount);
    Call(ctx, base, memory_copy_fast, stream + kDistanceLengths, lengths + codeCount, distanceCount);
    // Makes the codes and unpacks the data with them
    return Call(ctx, base, inflate_make_codes_and_unpack, stream);
})

// Where the fiber that unpacks begins: it does all the work and never comes back.
//   In:  r3 the stream
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(823169F8, inflate_fiber_begin, {
    return Call(ctx, base, inflate_run, ctx.r3.u32);
})

// Makes the codes for bytes and lengths ready for use.
//   In:  r3 the stream; r4 how long each code is: 288 bytes; r5 where the table goes: 256 numbers; r6 where the tree goes: 576 numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82316A00, inflate_make_codes, {
    GuestFrame frame(ctx, base, 1424);
    return MakeCodes(ctx, base, 288, 576, frame.Address(80), frame.Address(0), frame.Address(160));
})

// Makes the codes for distances ready for use.
//   In:  as for inflate_make_codes, but 32 lengths, and 64 numbers in the tree
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82316DC0, inflate_make_distance_codes, {
    GuestFrame frame(ctx, base, 288);
    return MakeCodes(ctx, base, 32, 64, frame.Address(80), frame.Address(0), frame.Address(80));
})

// Makes the codes with which the lengths of the other codes are packed ready for use.
//   In:  as for inflate_make_codes, but 19 lengths, and 38 numbers in the tree
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82317108, inflate_make_length_codes, {
    GuestFrame frame(ctx, base, 192);
    return MakeCodes(ctx, base, 19, 38, frame.Address(0), frame.Address(80), frame.Address(0));
})
