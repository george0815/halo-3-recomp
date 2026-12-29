// Bitstreams: reading and writing numbers that don't use whole bytes (docs/ROADMAP.md 6.2).
//
// Network messages and saved films have to be small, so a yes or no takes one bit and a number from 0 to 15 takes
// four. The bits go through a "window", a 64-bit number: reading takes bits from its top, writing adds them at its
// bottom, and every 64 bits the next 8 bytes are read from (or written to) the buffer.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82221768, bitstream_read_bits);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Load8;

    // What a bitstream consists of. The buffer's start is at +0
    constexpr uint32_t kEnd = 4;          // the buffer's end
    constexpr uint32_t kSize = 8;         // how many bytes were written; known at the end
    constexpr uint32_t kMultiple = 12;    // the size is always a multiple of this
    constexpr uint32_t kMode = 16;        // 1 writes, 2 is done, 3 and 4 read
    constexpr uint32_t kHasChecks = 20;   // 1 when it was written with extra checks
    constexpr uint32_t kInBuffer = 24;    // how many bits were taken from or sent to the buffer
    constexpr uint32_t kPosition = 28;    // how many bits were read or written
    constexpr uint32_t kWindow = 32;      // the window: 64 bits
    constexpr uint32_t kUsed = 40;        // how many bits of the window are used
    constexpr uint32_t kPlace = 44;       // where in the buffer the next bytes are

    // Moves a 64-bit number to the left or right. By 64 or more, nothing is left (in C++ that would be undefined)
    uint64_t Left(uint64_t bits, uint32_t by)
    {
        return (by & 0x40) != 0 ? 0 : bits << (by & 0x3F);
    }
    uint64_t Right(uint64_t bits, uint32_t by)
    {
        return (by & 0x40) != 0 ? 0 : bits >> (by & 0x3F);
    }

    struct Window
    {
        uint64_t bits;
        uint32_t count;
    };

    // Gets the next 8 bytes from the buffer to read bits from; the first bit is at the top. Near the end there may be fewer, or none: then the
    // original forgot to set how many there are, and uses what it finds on the stack ("leftover"); so do we
    Window NextWindow(uint32_t stream, uint32_t leftover)
    {
        const uint32_t place = Load32(stream + kPlace), end = Load32(stream + kEnd);
        if (place + 8 <= end)
        {
            const uint64_t bits = Load64(place);
            Store32(stream + kPlace, place + 8);
            return {bits, 64};
        }
        if (place >= end)
            return {0, Load32(leftover)};
        // Fewer than 8 are left: take them one by one. Each new byte pushes the ones before it up
        Window window = {0, 0};
        do
        {
            const uint32_t at = Load32(stream + kPlace);
            window.bits = window.bits << 8 | Load8(at);
            window.count += 8;
            Store32(stream + kPlace, at + 1);
        } while (Load32(stream + kPlace) < Load32(stream + kEnd));
        // Reading starts at the top, so push all of them there
        window.bits = Left(window.bits, 64 - window.count);
        return window;
    }

    // Writes a full window to the buffer. When less than 8 bytes are left there, the rest is lost
    void SendToBuffer(uint32_t stream, uint64_t bits)
    {
        const uint32_t place = Load32(stream + kPlace), end = Load32(stream + kEnd);
        if (place + 8 <= end)
        {
            Store64(place, bits);
            Store32(stream + kPlace, Load32(stream + kPlace) + 8);
            return;
        }
        // Byte by byte, from the top
        for (uint32_t at = place; at < Load32(stream + kEnd); at = Load32(stream + kPlace))
        {
            Store8(at, uint32_t(bits >> 56));
            bits <<= 8;
            Store32(stream + kPlace, Load32(stream + kPlace) + 1);
        }
    }

    // Writes a number with so many bits. When they don't all fit in the window, that is filled up and sent to the buffer, and the number's
    // lowest bits begin the next one
    void Write(uint32_t stream, uint64_t number, uint32_t count, bool fits)
    {
        const uint32_t used = Load32(stream + kUsed), free = 64 - used, rest = count - free;
        const uint64_t window = Load64(stream + kWindow);
        Store32(stream + kPosition, Load32(stream + kPosition) + count);
        if (fits)
        {
            Store32(stream + kUsed, used + count);
            Store64(stream + kWindow, Left(window, count) | number);
            return;
        }
        // The new window begins with the whole number. The bits at its top that are too many are pushed out later, before they are used
        Store32(stream + kUsed, rest);
        Store64(stream + kWindow, number);
        SendToBuffer(stream, Left(window, free) | Right(number, rest));
        Store32(stream + kInBuffer, Load32(stream + kInBuffer) + 64);
    }
}

// Reads a number of a given size from a bitstream.
//   In:  r3 bitstream; r4 how many bits
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(82221768, bitstream_read_bits, {
    const uint32_t stream = ctx.r3.u32, count = ctx.r4.u32;
    const uint32_t used = Load32(stream + kUsed);
    const uint64_t window = Load64(stream + kWindow);
    // Are all the bits that we need still in the window? They are at its top. Then push it up, so that the next unread bit is there
    if (int32_t(count) <= int32_t(64 - used))
    {
        Store32(stream + kPosition, Load32(stream + kPosition) + count);
        Store32(stream + kUsed, used + count);
        Store64(stream + kWindow, Left(window, count));
        return uint32_t(Right(window, 64 - count));
    }
    // No: take what is left, and the rest from the next window. What was read already is 0, so both can be put together
    const Window next = NextWindow(stream, ctx.r1.u32 - 16);
    const uint32_t rest = used + count - 64;
    Store32(stream + kInBuffer, Load32(stream + kInBuffer) + next.count);
    Store32(stream + kPosition, Load32(stream + kPosition) + count);
    Store32(stream + kUsed, rest);
    Store64(stream + kWindow, Left(next.bits, rest));
    return uint32_t(Right(window, 64 - count)) | uint32_t(Right(next.bits, 64 - rest));
})

// Reads a single bit, a yes or no, from a bitstream.
//   In:  r3 bitstream
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82221648, bitstream_read_bool, {
    const uint32_t stream = ctx.r3.u32;
    const uint32_t used = Load32(stream + kUsed);
    const uint64_t window = Load64(stream + kWindow);
    // Is there one left in the window? It is at the top; push the next one there
    if (used < 64)
    {
        Store64(stream + kWindow, window << 1);
        Store32(stream + kUsed, used + 1);
        Store32(stream + kPosition, Load32(stream + kPosition) + 1);
        return uint32_t(window >> 63);
    }
    // No: take it from the next window
    const Window next = NextWindow(stream, ctx.r1.u32 - 16);
    const uint32_t rest = used - 63;
    Store32(stream + kUsed, rest);
    Store32(stream + kInBuffer, Load32(stream + kInBuffer) + next.count);
    Store32(stream + kPosition, Load32(stream + kPosition) + 1);
    Store64(stream + kWindow, Left(next.bits, rest));
    // The original also looks at the top bit of the old window
    return (Right(next.bits, 64 - rest) | window >> 63) != 0;
})

// Writes a number to a bitstream, using only as many bits as it needs.
//   In:  r3 bitstream; r4 the number, which must fit; r5 how many bits
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82221480, bitstream_write_bits, {
    const uint32_t stream = ctx.r3.u32, number = ctx.r4.u32, count = ctx.r5.u32;
    Write(stream, number, count, int32_t(count) <= int32_t(64 - Load32(stream + kUsed)));
    return stream;
})

// Writes a single bit, a yes or no, to a bitstream.
//   In:  r3 bitstream; r4 the answer (its lowest bit)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82221398, bitstream_write_bool, {
    const uint32_t stream = ctx.r3.u32, answer = ctx.r4.u32;
    Write(stream, answer & 1, 1, Load32(stream + kUsed) < 64);
    return stream;
})

// Puts a bitstream back at its start, ready to read or write. A stream that starts with the letters "debg" was written with extra checks.
//   In:  r3 bitstream; r4 mode: 1 writes, 3 and 4 read
//   Out: r3 as it came, or those four letters when they were there
// (name unconfirmed)
H3_REPLACE_INT(822210E8, bitstream_reset, {
    const uint32_t stream = ctx.r3.u32, mode = ctx.r4.u32;
    constexpr uint32_t kWrites = 1, kReads = 3, kAlsoReads = 4, kDebugLetters = 0x64656267;  // "debg"
    GuestFrame frame(ctx, base, 32);
    // Set every counter back to 0, empty the window, and point at the start of the buffer
    Store32(stream + kMode, mode);
    Store8(stream + kHasChecks, 0);
    Store32(stream + kInBuffer, 0);
    Store32(stream + kPosition, 0);
    Store64(stream + kWindow, 0);
    Store32(stream + kUsed, 0);
    Store32(stream + kPlace, Load32(stream));
    FillWords(stream + 48, 0, 2);
    if (mode == kWrites)
    {
        FillWords(stream + 152, 0, 2);
        return stream;
    }
    if (mode != kReads && mode != kAlsoReads)
        return stream;
    // Reading needs a first window
    const Window first = NextWindow(stream, frame.Address(0));
    Store32(stream + kInBuffer, first.count);
    Store64(stream + kWindow, first.bits);
    if (first.bits >> 32 != kDebugLetters)
        return stream;
    // Take the letters out, and remember that this stream has the extra checks
    const uint32_t letters = Call(ctx, base, bitstream_read_bits, stream, 32);
    Store8(stream + kHasChecks, 1);
    return letters;
})

// Ends writing: sends the last bits to the buffer and works out how many bytes were written.
//   In:  r3 bitstream
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820A2DC0, bitstream_write_finish, {
    const uint32_t stream = ctx.r3.u32;
    constexpr uint32_t kIsDone = 2;
    // The buffer gets its bytes from the top of the window, so push the last bits there
    const uint32_t used = Load32(stream + kUsed);
    if (used != 64)
        Store64(stream + kWindow, Left(Load64(stream + kWindow), 64 - used));
    SendToBuffer(stream, Load64(stream + kWindow));
    // Bits to bytes: + 7 makes the division round up
    const uint32_t total = Load32(stream + kInBuffer) + used;
    const int32_t bytes = int32_t(total + 7) / 8, multiple = int32_t(Load32(stream + kMultiple));
    Store64(stream + kWindow, 0);
    Store32(stream + kUsed, 0);
    Store32(stream + kInBuffer, total);
    Store32(stream + kSize, uint32_t(bytes));
    Store32(stream + kEnd, Load32(stream) + uint32_t(bytes));
    Store32(stream + kMode, kIsDone);
    // Is the size a multiple of what it should be? If not, round it up. The console can divide by 0: that gives 0, so everything is left over
    const int32_t over = multiple == 0 ? bytes : bytes % multiple;
    if (over != 0)
        Store32(stream + kSize, uint32_t(bytes - over + multiple));
    return stream;
})
