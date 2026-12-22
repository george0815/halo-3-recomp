// Bitstreams: reading and writing numbers that don't use whole bytes (docs/ROADMAP.md 6.2).
//
// Network messages and saved films have to be small, so a yes or no takes one bit and a number from 0 to 15 takes
// four. The bits go through a "window", a 64-bit number: reading takes bits from its top, writing adds them at its
// bottom, and every 64 bits the next 8 bytes are read from (or written to) the buffer.
//
// A bitstream has: +0 the buffer's start, +4 its end, +8 the size in bytes, +16 the mode, +24 how many bits went
// through the buffer, +28 how many were read or written, +32 the window, +40 how many bits of it are used,
// +44 where in the buffer we are.
//
// Two details from the original matter: moving a 64-bit number by 64 or more gives 0 (Sld and Srd below), and the
// functions read back what they just wrote, so they work through a StoreOverlay, which remembers it.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kEnd = 4;
    constexpr uint32_t kBufferBits = 24;
    constexpr uint32_t kPosition = 28;
    constexpr uint32_t kWindow = 32;
    constexpr uint32_t kWindowUsed = 40;
    constexpr uint32_t kPointer = 44;
    // Longest bytewise refill / flush the replacements walk.
    constexpr uint32_t kMaxBytes = 8;

    uint64_t Sld(uint64_t value, uint64_t count) { return (count & 0x40) ? 0 : value << (count & 0x3F); }
    uint64_t Srd(uint64_t value, uint64_t count) { return (count & 0x40) ? 0 : value >> (count & 0x3F); }

    uint64_t Load64(const StoreOverlay& memory, uint32_t address)
    {
        return uint64_t(memory.Load32(address)) << 32 | memory.Load32(address + 4);
    }
    void Store64(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    void WatchStream(GuestStores& stores, Run run, uint32_t stream)
    {
        // Only for the replay check: also compare the stream's counters and window with what the original leaves there
        if (run == Run::Check && stream >= 0x10000)
            stores.Watch(stream + kBufferBits, 24);
    }

    // Gets the next 8 bytes to read bits from. Near the end there may be fewer, or none; then the original uses a
    // number that it finds on the stack, and so do we
    struct Refill
    {
        uint64_t window;
        uint32_t bits;
    };
    std::optional<Refill> ReadRefill(StoreOverlay& memory, uint32_t stream, uint32_t r1)
    {
        uint32_t pointer = memory.Load32(stream + kPointer);
        uint32_t end = memory.Load32(stream + kEnd);
        // 8 bytes or more left: take them all at once
        if (!(pointer + 8 > end))
        {
            uint64_t window = Load64(memory, pointer);
            memory.Store32(stream + kPointer, pointer + 8);
            return Refill{ window, 64 };
        }
        // Nothing left at all. The original forgot to set the number of bits here and uses whatever is on the stack,
        // so we read that same place
        if (!(pointer < end))
            return Refill{ 0, memory.Load32(r1 - 16) };
        uint64_t window = 0;
        uint32_t bits = 0;
        // Fewer than 8 left: take them one by one. Each new byte pushes the ones before it up by 8 bits
        for (uint32_t n = 0;; n++)
        {
            if (n >= kMaxBytes)
                return std::nullopt;
            uint32_t at = memory.Load32(stream + kPointer);
            window = (window << 8) | memory.Load8(at);
            bits += 8;
            memory.Store32(stream + kPointer, at + 1);
            if (!(at + 1 < memory.Load32(stream + kEnd)))
                break;
        }
        // Push what we have to the top of the window, because reading starts at the top
        return Refill{ Sld(window, uint32_t(64 - bits)), bits };
    }

    // The write flush: the 64-bit word to the buffer when 8 bytes fit, else bytewise (top byte first) up to the end,
    // then the buffer bit count + 64.
    std::optional<uint32_t> WriteFlush(StoreOverlay& memory, uint32_t stream, uint64_t word)
    {
        uint32_t pointer = memory.Load32(stream + kPointer);
        uint32_t end = memory.Load32(stream + kEnd);
        // Room for 8 bytes: write them all at once
        if (!(pointer + 8 > end))
        {
            Store64(memory, pointer, word);
            memory.Store32(stream + kPointer, memory.Load32(stream + kPointer) + 8);
        }
        else if (pointer < end)
        {
            // Less room than that: write bytes one by one, from the top, until the buffer is full. The rest is lost
            for (uint32_t n = 0;; n++)
            {
                if (n >= kMaxBytes)
                    return std::nullopt;
                uint32_t at = memory.Load32(stream + kPointer);
                memory.Store8(at, uint8_t(word >> 56));
                word <<= 8;
                uint32_t next = memory.Load32(stream + kPointer) + 1;
                memory.Store32(stream + kPointer, next);
                if (!(next < memory.Load32(stream + kEnd)))
                    break;
            }
        }
        // Count 64 bits more, even if they didn't all fit
        memory.Store32(stream + kBufferBits, memory.Load32(stream + kBufferBits) + 64);
        return 0;
    }
}

// Reads a number of a given size from a bitstream.
//   In:  r3 bitstream; r4 how many bits
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_STORES(82221768, bitstream_read_bits, {
    uint32_t stream = ctx.r3.u32;
    uint64_t count = ctx.r4.u64;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    // How many of the window's 64 bits were read already
    uint32_t used = memory.Load32(stream + kWindowUsed);
    // Are all the bits we need still in the window?
    if (!(int32_t(ctx.r4.u32) > int32_t(64 - used)))
    {
        uint64_t window = Load64(memory, stream + kWindow);
        // Yes. Count them as read
        memory.Store32(stream + kPosition, uint32_t(count) + memory.Load32(stream + kPosition));
        memory.Store32(stream + kWindowUsed, used + uint32_t(count));
        // The bits to read are always at the top: move them to the bottom to get the number
        uint32_t result = uint32_t(Srd(window, uint32_t(64 - count)));
        // Push the window up, so the next unread bit is at the top
        Store64(memory, stream + kWindow, Sld(window, count));
        return result;
    }
    // No. Keep the bits that are left and get the next 8 bytes
    uint64_t old = Load64(memory, stream + kWindow);
    std::optional<Refill> refill = ReadRefill(memory, stream, ctx.r1.u32);
    if (!refill)
        return std::nullopt;
    // How many bits have to come from the new window
    uint64_t over = uint64_t(used) + count - 64;  // bits still needed from the new window
    memory.Store32(stream + kBufferBits, memory.Load32(stream + kBufferBits) + refill->bits);
    memory.Store32(stream + kPosition, uint32_t(count) + memory.Load32(stream + kPosition));
    memory.Store32(stream + kWindowUsed, uint32_t(over));
    // Put the two parts together: the old window's bits above, the new one's below. The old window already has
    // zeros where the new bits go
    uint32_t high = uint32_t(Srd(old, uint32_t(64 - count)));
    uint32_t low = uint32_t(Srd(refill->window, uint32_t(64 - over)));
    // Push the bits we took out of the new window
    Store64(memory, stream + kWindow, Sld(refill->window, uint64_t(int64_t(int32_t(uint32_t(over))))));
    return low | high;
})

// Reads a single bit, a yes or no, from a bitstream.
//   In:  r3 bitstream
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(82221648, bitstream_read_bool, {
    uint32_t stream = ctx.r3.u32;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    // How many of the window's 64 bits were read already
    uint32_t used = memory.Load32(stream + kWindowUsed);
    if (used < 64)
    {
        uint64_t window = Load64(memory, stream + kWindow);
        // There is one left at least: the top bit is the answer
        uint32_t bit = (window >> 63) != 0;
        uint32_t position = memory.Load32(stream + kPosition);
        // Push the window up by one, and count the bit as read
        Store64(memory, stream + kWindow, window << 1);
        memory.Store32(stream + kWindowUsed, used + 1);
        memory.Store32(stream + kPosition, position + 1);
        return bit;
    }
    // The window is empty: get the next 8 bytes
    uint64_t old = Load64(memory, stream + kWindow);
    std::optional<Refill> refill = ReadRefill(memory, stream, ctx.r1.u32);
    if (!refill)
        return std::nullopt;
    // One bit comes from the new window
    uint32_t over = used - 63;
    uint32_t bufferBits = memory.Load32(stream + kBufferBits);
    uint32_t position = memory.Load32(stream + kPosition);
    memory.Store32(stream + kWindowUsed, over);
    memory.Store32(stream + kBufferBits, bufferBits + refill->bits);
    memory.Store32(stream + kPosition, position + 1);
    // Push that bit out of the new window. The original also looks at the old window's top bit
    uint64_t window = Sld(refill->window, uint64_t(int64_t(int32_t(over))));
    uint64_t bits = Srd(refill->window, uint32_t(64 - over)) | (old >> 63);
    Store64(memory, stream + kWindow, window);
    return bits != 0;
})

// Writes a number to a bitstream, using only as many bits as it needs.
//   In:  r3 bitstream; r4 the number, which must fit; r5 how many bits
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(82221480, bitstream_write_bits, {
    uint32_t stream = ctx.r3.u32;
    uint64_t value = ctx.r4.u32, count = ctx.r5.u64;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    // How many bits of the window are taken, and how many are free
    uint32_t used = memory.Load32(stream + kWindowUsed);
    uint32_t free = 64 - used;
    memory.Store32(stream + kPosition, memory.Load32(stream + kPosition) + uint32_t(count));
    // Does the number fit in the free part?
    if (!(int32_t(ctx.r5.u32) > int32_t(free)))
    {
        // Yes. Push the window up to make room, and put the number at the bottom
        uint64_t window = Load64(memory, stream + kWindow);
        memory.Store32(stream + kWindowUsed, used + uint32_t(count));
        Store64(memory, stream + kWindow, Sld(window, uint64_t(int64_t(ctx.r5.s32))) | value);
        return stream;
    }
    // No. `left` is how many of its bits have to wait for the next window
    uint32_t left = uint32_t(count) - free;
    // The new window starts with the whole number. Its extra top bits are pushed out later, before they are used
    uint64_t window = Load64(memory, stream + kWindow);
    memory.Store32(stream + kWindowUsed, left);
    Store64(memory, stream + kWindow, value);
    // Fill the old window up with the number's top bits, and send it to the buffer
    uint64_t word = Srd(value, uint64_t(int64_t(int32_t(left)))) | Sld(window, uint64_t(int64_t(int32_t(free))));
    if (!WriteFlush(memory, stream, word))
        return std::nullopt;
    return stream;
})

// Writes a single bit, a yes or no, to a bitstream.
//   In:  r3 bitstream; r4 the answer (its lowest bit)
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(82221398, bitstream_write_bool, {
    uint32_t stream = ctx.r3.u32;
    // Only the lowest bit counts
    uint64_t bit = ctx.r4.u64 & 1;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    uint32_t used = memory.Load32(stream + kWindowUsed);
    // There is room: push the window up by one and put the bit at the bottom
    if (used < 64)
    {
        uint64_t window = Load64(memory, stream + kWindow);
        // Take the counters again for the other case: the window is full
        uint32_t position = memory.Load32(stream + kPosition);
        memory.Store32(stream + kWindowUsed, used + 1);
        memory.Store32(stream + kPosition, position + 1);
        Store64(memory, stream + kWindow, (window << 1) | bit);
        return stream;
    }
    uint32_t position = memory.Load32(stream + kPosition);
    uint32_t free = 64 - used;
    uint64_t window = Load64(memory, stream + kWindow);
    // The bit has to wait for the next window, which starts with it
    uint32_t left = 1 - free;
    Store64(memory, stream + kWindow, bit);
    memory.Store32(stream + kPosition, position + 1);
    memory.Store32(stream + kWindowUsed, left);
    // Send the full window to the buffer
    uint64_t word = Srd(bit, uint64_t(int64_t(int32_t(left)))) | Sld(window, uint64_t(int64_t(int32_t(free))));
    if (!WriteFlush(memory, stream, word))
        return std::nullopt;
    return stream;
})

// Puts a bitstream back at its start, ready to read or write.
// A stream that starts with the letters "debg" was written with extra checks; that is noted at +20.
//   In:  r3 bitstream; r4 mode: 1 writes, 3 and 4 read
//   Out: r3 unchanged, or those four letters when they were there
// (name unconfirmed)
H3_REPLACE_STORES(822210E8, bitstream_reset, {
    constexpr uint32_t kMode = 16;
    constexpr uint32_t kDebugFlag = 20;
    constexpr uint32_t kBuffer = 0;
    constexpr uint32_t kDebugMarker = 0x64656267;  // "debg"
    uint32_t stream = ctx.r3.u32;
    int32_t mode = ctx.r4.s32;
    // Only for the replay check: also compare these fields with what the original leaves there
    if (run == Run::Check && stream >= 0x10000)
    {
        stores.Watch(stream + kMode, 40);
        if (mode == 1)
            stores.Watch(stream + 152, 8);
    }
    StoreOverlay memory(stores);
    // Set every counter back to 0, empty the window, and point at the start of the buffer
    uint32_t start = memory.Load32(stream + kBuffer);
    memory.Store32(stream + kMode, ctx.r4.u32);
    memory.Store32(stream + kBufferBits, 0);
    memory.Store32(stream + kPosition, 0);
    memory.Store32(stream + 52, 0);
    memory.Store8(stream + kDebugFlag, 0);
    memory.Store32(stream + 48, 0);
    Store64(memory, stream + kWindow, 0);
    memory.Store32(stream + kWindowUsed, 0);
    memory.Store32(stream + kPointer, start);
    // Writing: two more counters, and that is all
    if (mode == 1)
    {
        memory.Store32(stream + 152, 0);
        memory.Store32(stream + 156, 0);
        return stream;
    }
    // Only the reading modes need a first window
    if (mode != 3 && mode != 4)
        return stream;
    // Get the first 8 bytes, the same way ReadRefill above does
    uint32_t end = memory.Load32(stream + kEnd);
    uint64_t window = 0;
    uint32_t bits;
    // There are 8 bytes or more: take them all at once. With fewer, take them one by one
    if (!(start + 8 > end))
    {
        window = Load64(memory, start);
        bits = 64;
        memory.Store32(stream + kPointer, start + 8);
    }
    else if (start < end)
    {
        bits = 0;
        for (uint32_t n = 0;; n++)
        {
            if (n >= kMaxBytes)
                return std::nullopt;
            // One byte more at the end of what we have
            uint32_t at = memory.Load32(stream + kPointer);
            window = (window << 8) | memory.Load8(at);
            bits += 8;
            memory.Store32(stream + kPointer, at + 1);
            if (!(at + 1 < memory.Load32(stream + kEnd)))
                break;
        }
        // Fewer than 8 bytes: push them to the top, because reading starts there
        window = Sld(window, uint32_t(64 - bits));
    }
    else
        // Nothing at all. The original forgot to set the number of bits here and uses whatever is on the stack, so we
        // read that same place
        bits = memory.Load32(ctx.r1.u32 - 32);
    memory.Store32(stream + kBufferBits, bits);
    Store64(memory, stream + kWindow, window);
    // Do the first 4 bytes say "debg"? If not, we're ready
    if (uint32_t(window >> 32) != kDebugMarker)
        return stream;
    // bitstream_read_bits(stream, 32) with nothing used yet: the fast path.
    memory.Store32(stream + kPosition, 32 + memory.Load32(stream + kPosition));
    memory.Store32(stream + kWindowUsed, memory.Load32(stream + kWindowUsed) + 32);
    // They do: take them out of the window, and remember that this stream has the extra checks
    uint32_t result = uint32_t(Srd(window, 32));
    Store64(memory, stream + kWindow, Sld(window, 32));
    memory.Store8(stream + kDebugFlag, 1);
    return result;
})

// Ends writing: sends the last bits to the buffer and works out how many bytes were written.
//   In:  r3 bitstream
//   Out: +8 = the size in bytes, rounded up to a multiple of +12; +16 = 2 (finished); r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(820A2DC0, bitstream_write_finish, {
    constexpr uint32_t kBuffer = 0;
    constexpr uint32_t kSize = 8;
    constexpr uint32_t kAlignment = 12;
    constexpr uint32_t kMode = 16;
    uint32_t stream = ctx.r3.u32;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    // The bits that are still in the window
    uint32_t used = memory.Load32(stream + kWindowUsed);
    // Push them to the top, because the buffer gets its bytes from there
    if (used != 64)
        Store64(memory, stream + kWindow, Sld(Load64(memory, stream + kWindow), uint32_t(64 - used)));
    // Send them to the buffer: all 8 bytes when there is room, else as many as fit
    uint32_t pointer = memory.Load32(stream + kPointer);
    uint32_t end = memory.Load32(stream + kEnd);
    uint64_t window = Load64(memory, stream + kWindow);
    // Is there room for all 8 bytes?
    if (!(pointer + 8 > end))
    {
        Store64(memory, pointer, window);
        memory.Store32(stream + kPointer, memory.Load32(stream + kPointer) + 8);
    }
    else if (pointer < end)
    {
        for (uint32_t n = 0;; n++)
        {
            if (n >= kMaxBytes)
                return std::nullopt;
            // Not enough room: one byte after the other, the highest first, until the buffer is full
            uint32_t at = memory.Load32(stream + kPointer);
            memory.Store8(at, uint8_t(window >> 56));
            window <<= 8;
            uint32_t next = memory.Load32(stream + kPointer) + 1;
            memory.Store32(stream + kPointer, next);
            if (!(next < memory.Load32(stream + kEnd)))
                break;
        }
    }
    // The number of bits written to the whole stream
    uint32_t total = memory.Load32(stream + kBufferBits) + used;
    int32_t alignment = int32_t(memory.Load32(stream + kAlignment));
    uint32_t start = memory.Load32(stream + kBuffer);
    Store64(memory, stream + kWindow, 0);
    // Bits to bytes: + 7 makes the division round up
    int32_t bytes = int32_t(total + 7) / 8;
    memory.Store32(stream + kWindowUsed, 0);
    memory.Store32(stream + kBufferBits, total);
    // How many whole blocks (of the size at +12) that is. Dividing by 0 gives 0 here, as on the console
    int32_t quotient = (alignment == 0 || (bytes == INT32_MIN && alignment == -1)) ? 0 : bytes / alignment;
    // The size, and the end of what was written
    memory.Store32(stream + kSize, uint32_t(bytes));
    memory.Store32(stream + kEnd, uint32_t(bytes) + start);
    // What is left over after the whole blocks. If there is anything, round the size up to a whole block
    uint32_t remainder = uint32_t(bytes) - uint32_t(quotient) * uint32_t(alignment);
    memory.Store32(stream + kMode, 2);
    if (remainder != 0)
        memory.Store32(stream + kSize, uint32_t(bytes) - remainder + uint32_t(alignment));
    return stream;
})
