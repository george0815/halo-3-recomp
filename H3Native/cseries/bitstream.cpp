// Bitstreams (docs/ROADMAP.md 6.2, data structures: used by networking and
// films), decompiled as H3_REPLACE_STORES (replace.h). Bits go through a
// 64-bit window, most significant bit first, refilled from (or flushed to)
// the buffer 8 bytes at a time (bytewise near the end). Layout (360):
// +4 buffer end, +24 bits moved through the buffer so far, +28 bit
// position, +32 u64 window, +40 bits of the window used, +44 the buffer
// pointer. 64-bit shifts follow sld / srd: a count with bit 6 set gives 0,
// else its low 6 bits count. Every load goes through a StoreOverlay (the
// originals reread the pointer they store). Names are guesses from Halo's
// c_bitstream ("name unconfirmed").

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
        if (run == Run::Check && stream >= 0x10000)
            stores.Watch(stream + kBufferBits, 24);
    }

    // The read refill: the next 8 bytes as the new window (64 bits
    // loaded), or the bytes left (bits = 8 per byte, the window shifted to
    // the top), or nothing when the pointer is at the end (window 0, the
    // bit count the original reads from its uninitialized stack slot at
    // entry r1 - 16). nullopt past kMaxBytes.
    struct Refill
    {
        uint64_t window;
        uint32_t bits;
    };
    std::optional<Refill> ReadRefill(StoreOverlay& memory, uint32_t stream, uint32_t r1)
    {
        uint32_t pointer = memory.Load32(stream + kPointer);
        uint32_t end = memory.Load32(stream + kEnd);
        if (!(pointer + 8 > end))
        {
            uint64_t window = Load64(memory, pointer);
            memory.Store32(stream + kPointer, pointer + 8);
            return Refill{ window, 64 };
        }
        if (!(pointer < end))
            return Refill{ 0, memory.Load32(r1 - 16) };
        uint64_t window = 0;
        uint32_t bits = 0;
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
        return Refill{ Sld(window, uint32_t(64 - bits)), bits };
    }

    // The write flush: the 64-bit word to the buffer when 8 bytes fit,
    // else bytewise (top byte first) up to the end, then the buffer bit
    // count + 64.
    std::optional<uint32_t> WriteFlush(StoreOverlay& memory, uint32_t stream, uint64_t word)
    {
        uint32_t pointer = memory.Load32(stream + kPointer);
        uint32_t end = memory.Load32(stream + kEnd);
        if (!(pointer + 8 > end))
        {
            Store64(memory, pointer, word);
            memory.Store32(stream + kPointer, memory.Load32(stream + kPointer) + 8);
        }
        else if (pointer < end)
        {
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
        memory.Store32(stream + kBufferBits, memory.Load32(stream + kBufferBits) + 64);
        return 0;
    }
}

// bitstream_read_bits(r3 stream, r4 count) -> the next count bits
// (unsigned, low 32 bits), refilling the window when it has fewer than
// count left (name unconfirmed).
H3_REPLACE_STORES(82221768, bitstream_read_bits, {
    uint32_t stream = ctx.r3.u32;
    uint64_t count = ctx.r4.u64;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    uint32_t used = memory.Load32(stream + kWindowUsed);
    if (!(int32_t(ctx.r4.u32) > int32_t(64 - used)))
    {
        uint64_t window = Load64(memory, stream + kWindow);
        memory.Store32(stream + kPosition, uint32_t(count) + memory.Load32(stream + kPosition));
        memory.Store32(stream + kWindowUsed, used + uint32_t(count));
        uint32_t result = uint32_t(Srd(window, uint32_t(64 - count)));
        Store64(memory, stream + kWindow, Sld(window, count));
        return result;
    }
    uint64_t old = Load64(memory, stream + kWindow);
    std::optional<Refill> refill = ReadRefill(memory, stream, ctx.r1.u32);
    if (!refill)
        return std::nullopt;
    uint64_t over = uint64_t(used) + count - 64;  // bits still needed from the new window
    memory.Store32(stream + kBufferBits, memory.Load32(stream + kBufferBits) + refill->bits);
    memory.Store32(stream + kPosition, uint32_t(count) + memory.Load32(stream + kPosition));
    memory.Store32(stream + kWindowUsed, uint32_t(over));
    uint32_t high = uint32_t(Srd(old, uint32_t(64 - count)));
    uint32_t low = uint32_t(Srd(refill->window, uint32_t(64 - over)));
    Store64(memory, stream + kWindow, Sld(refill->window, uint64_t(int64_t(int32_t(uint32_t(over))))));
    return low | high;
})

// bitstream_read_bool(r3 stream) -> the next bit (name unconfirmed).
H3_REPLACE_STORES(82221648, bitstream_read_bool, {
    uint32_t stream = ctx.r3.u32;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    uint32_t used = memory.Load32(stream + kWindowUsed);
    if (used < 64)
    {
        uint64_t window = Load64(memory, stream + kWindow);
        uint32_t bit = (window >> 63) != 0;
        uint32_t position = memory.Load32(stream + kPosition);
        Store64(memory, stream + kWindow, window << 1);
        memory.Store32(stream + kWindowUsed, used + 1);
        memory.Store32(stream + kPosition, position + 1);
        return bit;
    }
    uint64_t old = Load64(memory, stream + kWindow);
    std::optional<Refill> refill = ReadRefill(memory, stream, ctx.r1.u32);
    if (!refill)
        return std::nullopt;
    uint32_t over = used - 63;
    uint32_t bufferBits = memory.Load32(stream + kBufferBits);
    uint32_t position = memory.Load32(stream + kPosition);
    memory.Store32(stream + kWindowUsed, over);
    memory.Store32(stream + kBufferBits, bufferBits + refill->bits);
    memory.Store32(stream + kPosition, position + 1);
    uint64_t window = Sld(refill->window, uint64_t(int64_t(int32_t(over))));
    uint64_t bits = Srd(refill->window, uint32_t(64 - over)) | (old >> 63);
    Store64(memory, stream + kWindow, window);
    return bits != 0;
})

// bitstream_write_bits(r3 stream, r4 value, r5 count) -> r3: value (its
// low 32 bits, not masked to count) shifted into the window, flushing it
// to the buffer when count doesn't fit (name unconfirmed).
H3_REPLACE_STORES(82221480, bitstream_write_bits, {
    uint32_t stream = ctx.r3.u32;
    uint64_t value = ctx.r4.u32, count = ctx.r5.u64;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    uint32_t used = memory.Load32(stream + kWindowUsed);
    uint32_t free = 64 - used;
    memory.Store32(stream + kPosition, memory.Load32(stream + kPosition) + uint32_t(count));
    if (!(int32_t(ctx.r5.u32) > int32_t(free)))
    {
        uint64_t window = Load64(memory, stream + kWindow);
        memory.Store32(stream + kWindowUsed, used + uint32_t(count));
        Store64(memory, stream + kWindow, Sld(window, uint64_t(int64_t(ctx.r5.s32))) | value);
        return stream;
    }
    uint32_t left = uint32_t(count) - free;
    uint64_t window = Load64(memory, stream + kWindow);
    memory.Store32(stream + kWindowUsed, left);
    Store64(memory, stream + kWindow, value);
    uint64_t word = Srd(value, uint64_t(int64_t(int32_t(left)))) | Sld(window, uint64_t(int64_t(int32_t(free))));
    if (!WriteFlush(memory, stream, word))
        return std::nullopt;
    return stream;
})

// bitstream_write_bool(r3 stream, r4 bit) -> r3: bit 0 of r4 shifted into
// the window, flushing a full window first (name unconfirmed).
H3_REPLACE_STORES(82221398, bitstream_write_bool, {
    uint32_t stream = ctx.r3.u32;
    uint64_t bit = ctx.r4.u64 & 1;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    uint32_t used = memory.Load32(stream + kWindowUsed);
    if (used < 64)
    {
        uint64_t window = Load64(memory, stream + kWindow);
        uint32_t position = memory.Load32(stream + kPosition);
        memory.Store32(stream + kWindowUsed, used + 1);
        memory.Store32(stream + kPosition, position + 1);
        Store64(memory, stream + kWindow, (window << 1) | bit);
        return stream;
    }
    uint32_t position = memory.Load32(stream + kPosition);
    uint32_t free = 64 - used;
    uint64_t window = Load64(memory, stream + kWindow);
    uint32_t left = 1 - free;
    Store64(memory, stream + kWindow, bit);
    memory.Store32(stream + kPosition, position + 1);
    memory.Store32(stream + kWindowUsed, left);
    uint64_t word = Srd(bit, uint64_t(int64_t(int32_t(left)))) | Sld(window, uint64_t(int64_t(int32_t(free))));
    if (!WriteFlush(memory, stream, word))
        return std::nullopt;
    return stream;
})

// bitstream_reset(r3 stream, r4 mode) -> r3 (or the 32 bits read, see
// below): clears the counters (+24 / +28 / +40 / +48 / +52, the window
// +32, the +20 flag), stores the mode (+16) and points +44 at the buffer
// start (+0). Mode 1 (writing) also clears +152 / +156. Modes 3 and 4
// (reading) load the first window as the read refill does (the bit count
// from the uninitialized stack word at entry r1 - 32 when the buffer is
// empty); a window starting "debg" has those 32 bits read
// (bitstream_read_bits inlined) and sets the +20 flag (name unconfirmed).
H3_REPLACE_STORES(822210E8, bitstream_reset, {
    constexpr uint32_t kMode = 16;
    constexpr uint32_t kDebugFlag = 20;
    constexpr uint32_t kBuffer = 0;
    constexpr uint32_t kDebugMarker = 0x64656267;  // lis 25701 / ori 25191: "debg"
    uint32_t stream = ctx.r3.u32;
    int32_t mode = ctx.r4.s32;
    if (run == Run::Check && stream >= 0x10000)
    {
        stores.Watch(stream + kMode, 40);
        if (mode == 1)
            stores.Watch(stream + 152, 8);
    }
    StoreOverlay memory(stores);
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
    if (mode == 1)
    {
        memory.Store32(stream + 152, 0);
        memory.Store32(stream + 156, 0);
        return stream;
    }
    if (mode != 3 && mode != 4)
        return stream;
    uint32_t end = memory.Load32(stream + kEnd);
    uint64_t window = 0;
    uint32_t bits;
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
            uint32_t at = memory.Load32(stream + kPointer);
            window = (window << 8) | memory.Load8(at);
            bits += 8;
            memory.Store32(stream + kPointer, at + 1);
            if (!(at + 1 < memory.Load32(stream + kEnd)))
                break;
        }
        window = Sld(window, uint32_t(64 - bits));
    }
    else
        bits = memory.Load32(ctx.r1.u32 - 32);
    memory.Store32(stream + kBufferBits, bits);
    Store64(memory, stream + kWindow, window);
    if (uint32_t(window >> 32) != kDebugMarker)
        return stream;
    // bitstream_read_bits(stream, 32) with nothing used yet: the fast path.
    memory.Store32(stream + kPosition, 32 + memory.Load32(stream + kPosition));
    memory.Store32(stream + kWindowUsed, memory.Load32(stream + kWindowUsed) + 32);
    uint32_t result = uint32_t(Srd(window, 32));
    Store64(memory, stream + kWindow, Sld(window, 32));
    memory.Store8(stream + kDebugFlag, 1);
    return result;
})

// bitstream_write_finish(r3 stream) -> r3 as it came: the window (used
// bits u = +40) shifted to the top when u isn't 64 and flushed as the
// write flush does (8 bytes, or bytewise up to the end; the buffer bit
// count is not touched there); then +24 = +24 + u, the window and u = 0,
// +8 = bytes = (+24 + 7) / 8 (srawi / addze: toward zero), +4 = buffer
// start (+0) + bytes, +16 = 2, and +8 rounded up to a multiple of +12
// (divw: 0 for a zero divisor) when it isn't one (name unconfirmed).
H3_REPLACE_STORES(820A2DC0, bitstream_write_finish, {
    constexpr uint32_t kBuffer = 0;
    constexpr uint32_t kSize = 8;
    constexpr uint32_t kAlignment = 12;
    constexpr uint32_t kMode = 16;
    uint32_t stream = ctx.r3.u32;
    WatchStream(stores, run, stream);
    StoreOverlay memory(stores);
    uint32_t used = memory.Load32(stream + kWindowUsed);
    if (used != 64)
        Store64(memory, stream + kWindow, Sld(Load64(memory, stream + kWindow), uint32_t(64 - used)));
    uint32_t pointer = memory.Load32(stream + kPointer);
    uint32_t end = memory.Load32(stream + kEnd);
    uint64_t window = Load64(memory, stream + kWindow);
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
            uint32_t at = memory.Load32(stream + kPointer);
            memory.Store8(at, uint8_t(window >> 56));
            window <<= 8;
            uint32_t next = memory.Load32(stream + kPointer) + 1;
            memory.Store32(stream + kPointer, next);
            if (!(next < memory.Load32(stream + kEnd)))
                break;
        }
    }
    uint32_t total = memory.Load32(stream + kBufferBits) + used;
    int32_t alignment = int32_t(memory.Load32(stream + kAlignment));
    uint32_t start = memory.Load32(stream + kBuffer);
    Store64(memory, stream + kWindow, 0);
    int32_t bytes = int32_t(total + 7) / 8;
    memory.Store32(stream + kWindowUsed, 0);
    memory.Store32(stream + kBufferBits, total);
    int32_t quotient = (alignment == 0 || (bytes == INT32_MIN && alignment == -1)) ? 0 : bytes / alignment;
    memory.Store32(stream + kSize, uint32_t(bytes));
    memory.Store32(stream + kEnd, uint32_t(bytes) + start);
    uint32_t remainder = uint32_t(bytes) - uint32_t(quotient) * uint32_t(alignment);
    memory.Store32(stream + kMode, 2);
    if (remainder != 0)
        memory.Store32(stream + kSize, uint32_t(bytes) - remainder + uint32_t(alignment));
    return stream;
})
