// Functions for packed data and for the files that are written when the game crashes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8239C940, inflate_flush);
H3_GAME_FUNCTION(8239D148, inflate_fast);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(826F2E60, OpenThread);
H3_GAME_FUNCTION(826F2EB0, thread_get_information);  // name unconfirmed
H3_GAME_FUNCTION(826F2F68, GetThreadContext);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using h3::native::With;

    // Places in the game's memory
    constexpr uint32_t kWrongLength = 0x82043FE0;  // "invalid literal/length code"
    constexpr uint32_t kWrongDistance = 0x82043FFC;  // "invalid distance code"
    constexpr uint32_t kLowBits = 0x8273A9B8;  // how many low bits: for each number from 0 to 16 a word with that many bits set

    // Results of zlib
    constexpr uint32_t kDone = 0, kAtEnd = 1, kWrongUse = uint32_t(-2), kWrongData = uint32_t(-3);

    // What is unpacked next (zlib: inflate_codes_mode)
    enum Mode : uint32_t
    {
        kStart, kLength, kLengthRest, kDistance, kDistanceRest, kCopy, kLetter, kWash, kEnd, kWrong
    };

    // Unpacks codes: single letters, and pieces that were there before, as "how long and how far back".
    //   blocks: the state of the unpacking {what, .., +28 how many bits are kept, +32 these bits, .., +40 the window (a ring with what was
    //     unpacked), +44 its end, +48 up to where it was read, +52 up to where it was written}
    //   stream: {+0 the packed data, +4 how much of it, +8 how much was read in all, .., +24 a message}
    //   codes: {the mode, +4 the length of a piece, or the tree for its distance, +8 the tree, the letter, or how many more bits, +12 how
    //     many bits to look at, or how far back, +16 (byte) and +17 (byte) how many bits a length and a distance begin with, +20 and +24
    //   their trees} A tree has entries of 8 bytes: {(byte) what it is, (byte) how many bits, +4 a number or where to go on}
    struct CodeReader
    {
        PPCContext& ctx;
        uint8_t* base;
        uint32_t blocks, stream, codes, result;
        uint32_t bits = 0, bitCount = 0, input = 0, inputLeft = 0, write = 0, room = 0;

        // How much can be written to the window before something must be read or the end comes
        uint32_t RoomInWindow() const
        {
            const uint32_t read = Load32(blocks + 48);
            return write < read ? read - write - 1 : Load32(blocks + 44) - write;
        }
        void LoadState()
        {
            write = Load32(blocks + 52);
            room = RoomInWindow();
            input = Load32(stream);
            inputLeft = Load32(stream + 4);
            bits = Load32(blocks + 32);
            bitCount = Load32(blocks + 28);
        }
        void StoreState()
        {
            Store32(blocks + 32, bits);
            Store32(blocks + 28, bitCount);
            Store32(stream + 4, inputLeft);
            Store32(stream + 8, Load32(stream + 8) + input - Load32(stream));
            Store32(stream, input);
            Store32(blocks + 52, write);
        }
        void SetMode(Mode mode) { Store32(codes, mode); }

        // Copies the unpacked data out of the window
        void Flush()
        {
            Store32(blocks + 52, write);
            result = Call(ctx, base, inflate_flush, blocks, stream, result);
            write = Load32(blocks + 52);
            room = RoomInWindow();
        }
        // Goes back to the window's beginning, when there is room
        void GoAround()
        {
            if (write == Load32(blocks + 44) && Load32(blocks + 48) != Load32(blocks + 40))
            {
                write = Load32(blocks + 40);
                room = RoomInWindow();
            }
        }
        // Writes a byte into the window. False if there is no room
        bool Write(uint32_t byteAt)
        {
            if (room == 0)
                GoAround();
            if (room == 0)
            {
                Flush();
                GoAround();
                if (room == 0)
                    return false;
            }
            result = kDone;
            Store8(write++, Load8(byteAt));
            room--;
            return true;
        }

        // Gets at least so many bits from the packed data. False if there are no more
        bool Need(uint32_t count)
        {
            for (; bitCount < count; bitCount += 8)
            {
                if (inputLeft == 0)
                    return false;
                result = kDone;
                inputLeft--;
                bits |= uint32_t(uint64_t(Load8(input++)) << (bitCount & 63));
            }
            return true;
        }
        uint32_t LookAt(uint32_t count) const { return bits & Load32(kLowBits + count * 4); }
        void Drop(uint32_t count)
        {
            bits = uint32_t(uint64_t(bits) >> (count & 63));
            bitCount -= count;
        }

        // Something is wrong with the data
        bool Stop(uint32_t message)
        {
            SetMode(kWrong);
            Store32(stream + 24, message);
            result = kWrongData;
            return false;
        }

        // The steps give back whether to go on with the next one
        bool Start()
        {
            // With enough data and room there is a faster way for many codes at once
            if (room >= 258 && inputLeft >= 10)
            {
                StoreState();
                result = Call(ctx, base, inflate_fast, Load8(codes + 16), Load8(codes + 17), Load32(codes + 20), Load32(codes + 24),
                    blocks, stream);
                LoadState();
                if (result != kDone)
                {
                    SetMode(result == kAtEnd ? kWash : kWrong);
                    return true;
                }
            }
            Store32(codes + 12, Load8(codes + 16));
            Store32(codes + 8, Load32(codes + 20));
            SetMode(kLength);
            return ReadLength();
        }
        // The next step in a tree: gives its entry. False without more data
        bool NextEntry(uint32_t& entry)
        {
            const uint32_t count = Load32(codes + 12);
            if (!Need(count))
                return false;
            entry = Load32(codes + 8) + LookAt(count) * 8;
            Drop(Load8(entry + 1));
            return true;
        }
        bool GoDeeper(uint32_t entry, uint32_t count)
        {
            Store32(codes + 12, count);
            Store32(codes + 8, entry + Load32(entry + 4) * 8);
            return true;
        }
        bool ReadLength()
        {
            uint32_t entry;
            if (!NextEntry(entry))
                return false;
            const uint32_t kind = Load8(entry);
            if (kind == 0)
            {
                Store32(codes + 8, Load32(entry + 4));
                SetMode(kLetter);
                return true;
            }
            // A piece: its length, and how many bits must be added to that
            if ((kind & 16) != 0)
            {
                Store32(codes + 8, kind & 15);
                Store32(codes + 4, Load32(entry + 4));
                SetMode(kLengthRest);
                return true;
            }
            if ((kind & 64) == 0)
                return GoDeeper(entry, kind);
            if ((kind & 32) == 0)
                return Stop(kWrongLength);
            SetMode(kWash);
            return true;
        }
        bool ReadLengthRest()
        {
            const uint32_t count = Load32(codes + 8);
            if (!Need(count))
                return false;
            Store32(codes + 4, Load32(codes + 4) + LookAt(count));
            Drop(count);
            Store32(codes + 12, Load8(codes + 17));
            Store32(codes + 8, Load32(codes + 24));
            SetMode(kDistance);
            return ReadDistance();
        }
        bool ReadDistance()
        {
            uint32_t entry;
            if (!NextEntry(entry))
                return false;
            const uint32_t kind = Load8(entry);
            if ((kind & 16) != 0)
            {
                Store32(codes + 8, kind & 15);
                Store32(codes + 12, Load32(entry + 4));
                SetMode(kDistanceRest);
                return true;
            }
            return (kind & 64) == 0 ? GoDeeper(entry, kind) : Stop(kWrongDistance);
        }
        bool ReadDistanceRest()
        {
            const uint32_t count = Load32(codes + 8);
            if (!Need(count))
                return false;
            Store32(codes + 12, Load32(codes + 12) + LookAt(count));
            Drop(count);
            SetMode(kCopy);
            return CopyPiece();
        }
        // Copies a piece that was unpacked before, from another place in the ring
        bool CopyPiece()
        {
            uint32_t from = write - Load32(codes + 12);
            while (from < Load32(blocks + 40))
                from += Load32(blocks + 44) - Load32(blocks + 40);
            while (Load32(codes + 4) != 0)
            {
                if (!Write(from))
                    return false;
                if (++from == Load32(blocks + 44))
                    from = Load32(blocks + 40);
                Store32(codes + 4, Load32(codes + 4) - 1);
            }
            SetMode(kStart);
            return true;
        }
        bool WriteLetter()
        {
            // (the letter is the lowest byte of the word)
            if (!Write(codes + 11))
                return false;
            SetMode(kStart);
            return true;
        }
        // The end: gives a byte back that wasn't needed, and waits until all of the window is read
        bool Wash()
        {
            if (bitCount > 7)
            {
                bitCount -= 8;
                inputLeft++;
                input--;
            }
            Flush();
            if (Load32(blocks + 48) != write)
                return false;
            SetMode(kEnd);
            result = kAtEnd;
            return false;
        }

        bool NextStep()
        {
            switch (Load32(codes))
            {
            case kStart: return Start();
            case kLength: return ReadLength();
            case kLengthRest: return ReadLengthRest();
            case kDistance: return ReadDistance();
            case kDistanceRest: return ReadDistanceRest();
            case kCopy: return CopyPiece();
            case kLetter: return WriteLetter();
            case kWash: return Wash();
            case kEnd: result = kAtEnd; return false;
            case kWrong: result = kWrongData; return false;
            default: result = kWrongUse; return false;
            }
        }
    };
}

// (zlib: inflate_codes) Unpacks letters and pieces, until there is no more data, no room, or the end of the block.
//   In:  r3 blocks: the state of the unpacking, see CodeReader
//        r4 stream: the packed data and where the unpacked goes
//        r5 result: the result until now
//   Out: r3 = the result: 0, 1 at the end of the block, or an error below 0
H3_REPLACE_INT(8239CAA0, zlib_inflate_codes, {
    const uint32_t blocks = ctx.r3.u32, stream = ctx.r4.u32, result = ctx.r5.u32;
    GuestFrame frame(ctx, base, 240);
    CodeReader reader{ctx, base, blocks, stream, Load32(blocks + 4), result};
    // Go on where it was interrupted the last time, and keep where it stops now
    reader.LoadState();
    while (reader.NextStep())
    {
    }
    reader.StoreState();
    return Call(ctx, base, inflate_flush, blocks, stream, reader.result);
})

// Describes a thread for the file that is written when the game crashes: what it was doing, and which part of its stack to keep.
//   In:  r4 thread: the number of the thread
//        r5 entry: filled in here, or 0: {the thread, +4 how often it was stopped, +12 its priority, +16 its own data, +24 where its
//          stack is, +32 how much of it, +40 how large the registers are and +44 where, +48 the registers, .., +2672 and +2676 the stack
//          for the game itself}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822AA1E0, thread_fill_dump_entry, {
    const uint32_t thread = ctx.r4.u32, entry = ctx.r5.u32;
    constexpr uint32_t kAllRegisters = 23, kRegistersSize = 2624;
    if (entry == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Ask the system for the thread, for what it says about it, and for its registers
    const uint32_t about = frame.Address(0), handle = Call(ctx, base, OpenThread, thread);
    Call(ctx, base, thread_get_information, handle, about);
    // Which registers the system shall write there: all
    Store32(entry + 48, kAllRegisters);
    Call(ctx, base, GetThreadContext, handle, entry + 48);
    Store32(entry + 12, Load32(about + 4));
    Store32(entry + 8, 0);
    Store64(entry + 16, uint64_t(int64_t(int32_t(Load32(about + 8)))));
    Store32(entry + 4, Load32(about));
    Store32(entry + 40, kRegistersSize);
    Store32(entry + 44, 0);
    Store32(entry, thread);
    // Keep what is in use of the stack, and what lies below that, if the stack pointer is where it should be. Else keep all of it
    const int64_t pointer = int32_t(Load64(entry + 80)), lowest = int32_t(Load32(about + 20)), highest = int32_t(Load32(about + 16));
    const int64_t below = Load32(about + 32);
    const bool isInside = pointer >= lowest && pointer < highest && pointer - below >= lowest;
    const uint32_t start = uint32_t(isInside ? pointer - below : lowest), size = uint32_t(highest) - start;
    Store32(entry + 2672, start);
    Store32(entry + 2676, size);
    Store32(entry + 36, 0);
    Store32(entry + 32, size);
    Store64(entry + 24, uint64_t(int64_t(int32_t(start))));
    return Call(ctx, base, CloseHandle, handle);
})
