// The outer part of unpacking (zlib): from one block to the next.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8239C680, inflate_make_length_tree);
H3_GAME_FUNCTION(8239C768, inflate_make_trees);
H3_GAME_FUNCTION(8239C940, inflate_flush);
H3_GAME_FUNCTION(8239CAA0, zlib_inflate_codes);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;

    // The names of zlib are in brackets
    struct BlockReader
    {
        // What comes next (inflate_block_mode)
        enum { kKind = 0, kLength = 1, kStored = 2, kCounts = 3, kLengthsOfLengths = 4, kLengths = 5, kCodes = 6, kRest = 7, kDone = 8,
            kIsWrong = 9 };
        enum { kGoOn = 0, kAtEnd = 1, kNoSuchStep = -2, kWrongData = -3, kNoMemory = -4 };  // results
        // Parts of the state. What belongs to the present step: a length or the counts, how many lengths are read, the lengths, and the table
        // for reading them
        enum { kLeft = 4, kIndex = 8, kList = 12, kTableBits = 16, kTable = 20, kIsLast = 24 };
        static constexpr uint32_t kLowBits = 0x8273A9B8;  // {0, 1, 3, 7, ..}
        static constexpr uint32_t kLengthCodes = 19;

        PPCContext& ctx;
        uint8_t* base;
        uint32_t blocks, stream, room;  // room: 16 bytes for some numbers
        uint32_t answer;
        uint32_t input = 0, inputLeft = 0, bits = 0, bitCount = 0, output = 0, outputLeft = 0;

        // ---- the state ----

        void SetRoom()
        {
            const uint32_t read = Load32(blocks + 48);
            outputLeft = output < read ? read - output - 1 : Load32(blocks + 44) - output;
        }
        void Load()
        {
            input = Load32(stream);
            inputLeft = Load32(stream + 4);
            bits = Load32(blocks + 32);
            bitCount = Load32(blocks + 28);
            output = Load32(blocks + 52);
            SetRoom();
        }
        void Save() const
        {
            Store32(blocks + 28, bitCount);
            Store32(blocks + 32, bits);
            Store32(stream + 4, inputLeft);
            Store32(stream + 8, Load32(stream + 8) + (input - Load32(stream)));
            Store32(stream, input);
            Store32(blocks + 52, output);
        }
        // Hands out what is in the window
        void Flush()
        {
            Store32(blocks + 52, output);
            answer = Call(ctx, base, inflate_flush, blocks, stream, answer);
            output = Load32(blocks + 52);
        }
        void Next(uint32_t step) const { Store32(blocks, step); }
        // Each step gives whether it goes on
        bool Stop(int32_t result)
        {
            answer = uint32_t(result);
            return false;
        }
        bool Wrong(uint32_t message)
        {
            Next(kIsWrong);
            Store32(stream + 24, message);
            return Stop(kWrongData);
        }

        uint32_t TakeMemory(uint32_t count, uint32_t size)
        {
            return CallIndirect(ctx, base, Load32(stream + 32), Load32(stream + 40), count, size);
        }
        void GiveBack(uint32_t memory) { CallIndirect(ctx, base, Load32(stream + 36), Load32(stream + 40), memory); }

        // ---- the data ----

        // Are there so many bits? Otherwise it goes on when there is more data
        bool Need(uint32_t count)
        {
            for (; bitCount < count; bitCount += 8)
            {
                if (inputLeft == 0)
                    return false;
                answer = kGoOn;
                --inputLeft;
                bits |= uint32_t(uint64_t(Load8(input++)) << (bitCount & 63));
            }
            return true;
        }
        void Drop(uint32_t count)
        {
            bits = uint32_t(uint64_t(bits) >> (count & 63));
            bitCount -= count;
        }
        static uint32_t LowBits(uint32_t count) { return Load32(kLowBits + count * 4); }

        // How many codes the block has: those for letters and lengths, and those for distances
        uint32_t LetterCodes() const { return 257 + (Load32(blocks + kLeft) & 31); }
        uint32_t DistanceCodes() const { return 1 + (Load32(blocks + kLeft) >> 5 & 31); }

        // ---- the steps ----

        // A block begins with 3 bits: whether it is the last one, and its kind
        bool ReadKind()
        {
            constexpr uint32_t kBadKind = 0x82043E7C;                                        // a message
            constexpr uint32_t kLetterTree = 0x8273AA00, kDistanceTree = 0x8273BA00;         // the tables that need not be in the data
            enum { kIsStored = 0, kHasUsualCodes = 1, kHasOwnCodes = 2 };
            if (!Need(3))
                return false;
            const uint32_t kind = bits >> 1 & 3;
            Store32(blocks + kIsLast, bits & 1);
            switch (kind)
            {
            case kIsStored:
                Drop(3);
                Drop(bitCount & 7);  // it begins with a whole byte
                Next(kLength);
                return true;
            case kHasUsualCodes:
                if (!MakeCodes(9, 5, kLetterTree, kDistanceTree))
                {
                    Store32(blocks + kLeft, 0);
                    return Stop(kNoMemory);
                }
                Drop(3);
                Next(kCodes);
                return true;
            case kHasOwnCodes:
                Drop(3);
                Next(kCounts);
                return true;
            default:
                Drop(3);
                return Wrong(kBadKind);
            }
        }

        // The length of a block that isn't packed comes twice, the second time with all bits turned around
        bool ReadLength()
        {
            constexpr uint32_t kBadLength = 0x82043E90;  // a message
            if (!Need(32))
                return false;
            const uint32_t length = bits & 0xFFFF;
            if (~bits >> 16 != length)
                return Wrong(kBadLength);
            Store32(blocks + kLeft, length);
            bits = bitCount = 0;
            Next(length != 0 ? kStored : AfterBlock());
            return true;
        }
        uint32_t AfterBlock() const { return Load32(blocks + kIsLast) != 0 ? kRest : kKind; }

        // Copies what isn't packed
        bool CopyStored()
        {
            if (inputLeft == 0)
                return false;
            // The window is a ring. When it is full, it goes out
            const auto GoToBegin = [&] {
                const uint32_t window = Load32(blocks + 40);
                if (output == Load32(blocks + 44) && Load32(blocks + 48) != window)
                {
                    output = window;
                    SetRoom();
                }
            };
            if (outputLeft == 0)
            {
                GoToBegin();
                if (outputLeft == 0)
                {
                    Flush();
                    SetRoom();
                    GoToBegin();
                    if (outputLeft == 0)
                        return false;
                }
            }
            answer = kGoOn;
            const uint32_t count = std::min(std::min(Load32(blocks + kLeft), inputLeft), outputLeft);
            Call(ctx, base, memory_copy, output, input, count);
            input += count;
            inputLeft -= count;
            output += count;
            outputLeft -= count;
            const uint32_t left = Load32(blocks + kLeft) - count;
            Store32(blocks + kLeft, left);
            if (left == 0)
                Next(AfterBlock());
            return true;
        }

        // How many codes the block has of its own
        bool ReadCounts()
        {
            constexpr uint32_t kTooMany = 0x82043EB0;  // a message
            constexpr uint32_t kBits = 14, kMost = 29;
            if (!Need(kBits))
                return false;
            const uint32_t counts = bits & 0x3FFF;
            Store32(blocks + kLeft, counts);
            if ((counts & 31) > kMost || (counts >> 5 & 31) > kMost)
                return Wrong(kTooMany);
            const uint32_t list = TakeMemory(LetterCodes() + DistanceCodes(), 4);
            Store32(blocks + kList, list);
            if (list == 0)
                return Stop(kNoMemory);
            Drop(kBits);
            Store32(blocks + kIndex, 0);
            Next(kLengthsOfLengths);
            return true;
        }

        // The lengths of the codes are packed, too. First come the lengths of the codes for that
        bool ReadLengthsOfLengths()
        {
            constexpr uint32_t kOrder = 0x820275A0, kFirstBits = 7;  // in which order they come
            const auto SetNext = [&](uint32_t length) {
                const uint32_t index = Load32(blocks + kIndex);
                Store32(Load32(blocks + kList) + Load32(kOrder + index * 4) * 4, length);
                Store32(blocks + kIndex, Load32(blocks + kIndex) + 1);
            };
            while (Load32(blocks + kIndex) < 4 + (Load32(blocks + kLeft) >> 10))
            {
                if (!Need(3))
                    return false;
                SetNext(bits & 7);
                Drop(3);
            }
            while (Load32(blocks + kIndex) < kLengthCodes)
                SetNext(0);
            Store32(blocks + kTableBits, kFirstBits);
            const uint32_t result = Call(ctx, base, inflate_make_length_tree, Load32(blocks + kList), blocks + kTableBits, blocks + kTable,
                Load32(blocks + 36), stream);
            if (result != 0)
                return StopWithList(result);
            Store32(blocks + kIndex, 0);
            Next(kLengths);
            return true;
        }
        // The tables couldn't be made
        bool StopWithList(uint32_t result)
        {
            if (result == uint32_t(kWrongData))
            {
                GiveBack(Load32(blocks + kList));
                Next(kIsWrong);
            }
            return Stop(int32_t(result));
        }

        // Then the lengths themselves, and with them the tables
        bool ReadLengths()
        {
            constexpr uint32_t kBadRepeat = 0x82043ED4;  // a message
            while (Load32(blocks + kIndex) < LetterCodes() + DistanceCodes())
            {
                const uint32_t tableBits = Load32(blocks + kTableBits);
                if (!Need(tableBits))
                    return false;
                // {.., +1 (byte) how many bits, .., +4 what it stands for}
                const uint32_t entry = Load32(blocks + kTable) + (LowBits(tableBits) & bits) * 8;
                const uint32_t length = Load8(entry + 1), code = Load32(entry + 4);
                if (code < 16)
                {
                    Drop(length);
                    Store32(Load32(blocks + kList) + Load32(blocks + kIndex) * 4, code);
                    Store32(blocks + kIndex, Load32(blocks + kIndex) + 1);
                    continue;
                }
                // 16 repeats the last one 3 to 6 times; 17 and 18 stand for 3 to 10 or 11 to 138 times 0
                const uint32_t countBits = code == 18 ? 7 : code - 14, fewest = code == 18 ? 11 : 3;
                if (!Need(length + countBits))
                    return false;
                Drop(length);
                uint32_t count = fewest + (LowBits(countBits) & bits), index = Load32(blocks + kIndex);
                Drop(countBits);
                if (index + count > LetterCodes() + DistanceCodes() || (code == 16 && index < 1))
                {
                    GiveBack(Load32(blocks + kList));
                    return Wrong(kBadRepeat);
                }
                const uint32_t repeated = code == 16 ? Load32(Load32(blocks + kList) + index * 4 - 4) : 0;
                do
                    Store32(Load32(blocks + kList) + index++ * 4, repeated);
                while (--count != 0);
                Store32(blocks + kIndex, index);
            }

            Store32(blocks + kTable, 0);
            const uint32_t letterBits = room, distanceBits = room + 4, letterTree = room + 8, distanceTree = room + 12;
            Store32(letterBits, 9);
            Store32(distanceBits, 6);
            Store32(ctx.r1.u32 + 84, stream);  // the last argument is on the stack
            const uint32_t result = Call(ctx, base, inflate_make_trees, LetterCodes(), DistanceCodes(), Load32(blocks + kList), letterBits,
                distanceBits, letterTree, distanceTree, Load32(blocks + 36));
            if (result != 0)
                return StopWithList(result);
            if (!MakeCodes(Load32(letterBits), Load32(distanceBits), Load32(letterTree), Load32(distanceTree)))
                return Stop(kNoMemory);
            GiveBack(Load32(blocks + kList));
            Next(kCodes);
            return true;
        }

        // Makes what the next step needs: {what comes next, .., +16 and +17 (bytes) how many bits lead into each table, +20 and +24 the tables}
        // (inflate_codes_new)
        bool MakeCodes(uint32_t letterBits, uint32_t distanceBits, uint32_t letterTree, uint32_t distanceTree)
        {
            constexpr uint32_t kSize = 28;
            const uint32_t codes = TakeMemory(1, kSize);
            if (codes == 0)
                return false;
            Store32(codes, 0);
            Store8(codes + 16, letterBits);
            Store8(codes + 17, distanceBits);
            Store32(codes + 20, letterTree);
            Store32(codes + 24, distanceTree);
            Store32(blocks + kLeft, codes);
            return true;
        }

        // Unpacks the letters of the block
        bool ReadCodes()
        {
            Save();
            answer = Call(ctx, base, zlib_inflate_codes, blocks, stream, answer);
            if (answer != kAtEnd)
            {
                Load();
                return false;
            }
            answer = kGoOn;
            GiveBack(Load32(blocks + kLeft));
            Load();
            Next(AfterBlock());
            return true;
        }

        // After the last block: everything must go out
        bool HandOutRest()
        {
            Flush();
            if (Load32(blocks + 48) != output)
                return false;
            Next(kDone);
            return Stop(kAtEnd);
        }

        bool Step()
        {
            switch (Load32(blocks))
            {
            case kKind: return ReadKind();
            case kLength: return ReadLength();
            case kStored: return CopyStored();
            case kCounts: return ReadCounts();
            case kLengthsOfLengths: return ReadLengthsOfLengths();
            case kLengths: return ReadLengths();
            case kCodes: return ReadCodes();
            case kRest: return HandOutRest();
            case kDone: return Stop(kAtEnd);
            case kIsWrong: return Stop(kWrongData);
            default: return Stop(kNoSuchStep);
            }
        }
    };
}

// (zlib: inflate_blocks) Unpacks block after block, as far as there is data and room. What it was doing is kept, so that it goes on
// there next time.
//   In:  r3 blocks: the state {what comes next, +4 to +20 what belongs to it, +24 whether this is the last block, +28 how many bits
//          wait, +32 those, +36 the memory for tables, +40 the window, +44 its end, +48 what was read from it, +52 what was written}
//        r4 stream: the stream {the data, +4 how many bytes, +8 how many there were, .., +24 a message, .., +32 takes memory, +36 gives
//          it back, +40 for these two}
//        r5 before: the result until now
//   Out: r3 = 0 = go on, 1 = the end, or an error below 0
H3_REPLACE_INT(8239B808, inflate_blocks, {
    GuestFrame frame(ctx, base, 272 - 80);
    BlockReader reader{ctx, base, ctx.r3.u32, ctx.r4.u32, frame.Address(16), ctx.r5.u32};
    // Take out where it was interrupted the last time, and keep where it stops now
    reader.Load();
    while (reader.Step())
    {
    }
    reader.Save();
    reader.Flush();
    return reader.answer;
})
