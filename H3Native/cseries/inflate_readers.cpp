// Unpacking compressed data ("inflate", the same as in zip files), and setting many bits at once.
//
// Packed data is read bit by bit. The next bits wait in a buffer of 64 bits; when it runs low, the next 4 bytes are added.
// Common things have short codes and rare ones long codes (Huffman): a table gives the thing for a code of up to 8 bits,
// for longer ones a tree goes on from there.
//
// When the data runs out, the original waits until more is loaded; here it handles that itself.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/guest_memset.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace cseries = h3::native::cseries;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;

    constexpr uint32_t kBitMasks = 0x8202A5E8;  // masks: as many of the lowest bits set as the number of the entry
    constexpr uint32_t kMemsetLimit = 0x80000;

    uint64_t Load64(const StoreOverlay& memory, uint32_t address)
    {
        return uint64_t(memory.Load32(address)) << 32 | memory.Load32(address + 4);
    }

    // Reads one byte. The original calls a function for this, which leaves some registers on the stack; so do we. No
    // value at the end of the input
    std::optional<uint32_t> ByteCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31,
        uint32_t stream)
    {
        // What the original function leaves on the stack
        Store64(memory, sp - 32, r29);
        Store64(memory, sp - 24, r30);
        Store64(memory, sp - 16, r31);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 112, sp);
        int32_t left = int32_t(memory.Load32(stream + 6152) - 1);
        // Nothing left: let the original function handle it
        if (left < 0)
            return std::nullopt;
        memory.Store32(stream + 6152, uint32_t(left));
        // Take the next byte
        uint32_t next = memory.Load32(stream + 6148), value = memory.Load8(next);
        memory.Store32(stream + 6148, next + 1);
        return value;
    }

    // Reads the next 32 bits, the lowest byte first: in one go while there are four bytes left, or else byte by
    // byte. "lrs" is where the original goes on after each byte: it leaves that on the stack
    std::optional<uint32_t> WordRead(StoreOverlay& memory, uint32_t frame, const uint32_t lrs[4], uint64_t r29, uint64_t r30,
        uint64_t streamRegister)
    {
        uint32_t stream = uint32_t(streamRegister), left = memory.Load32(stream + 6152);
        memory.Store32(stream + 6152, left - 4);
        // There are 4 more: take them at once. They are stored with the lowest byte first
        if (int32_t(left - 4) >= 0)
        {
            uint32_t next = memory.Load32(stream + 6148);
            memory.Store32(stream + 6148, next + 4);
            return __builtin_bswap32(memory.Load32(next));
        }
        // Less than 4: one after the other
        memory.Store32(stream + 6152, left);
        uint32_t value = 0;
        for (uint32_t i = 0; i < 4; i++)
        {
            std::optional<uint32_t> byte = ByteCall(memory, frame, lrs[i], r29, i == 0 ? r30 : uint64_t(value), streamRegister, stream);
            if (!byte)
                return std::nullopt;
            value |= *byte << (8 * i);
        }
        return value;
    }

    // Takes bits off the buffer, and fills it up again when there aren't enough left. False: let the original
    // function handle it
    bool Consume(StoreOverlay& memory, uint32_t frame, const uint32_t lrs[4], uint64_t streamRegister, uint32_t bits, uint64_t r29,
        uint64_t r30)
    {
        uint32_t stream = uint32_t(streamRegister);
        // Throw away the bits that are used
        uint64_t buffer = Load64(memory, stream);
        int32_t left = int32_t(memory.Load32(stream + 8) - bits);
        memory.Store32(stream + 8, uint32_t(left));
        bits &= 127;
        Store64(memory, stream, bits < 64 ? buffer >> bits : 0);
        // There are enough left
        if (left >= 0)
            return true;
        // 32 more, put above those that are left
        std::optional<uint32_t> word = WordRead(memory, frame, lrs, r29, r30, streamRegister);
        if (!word)
            return false;
        uint32_t shift = memory.Load32(stream + 8) + 32;
        memory.Store32(stream + 8, shift);
        shift &= 127;
        Store64(memory, stream, (shift < 64 ? uint64_t(*word) << shift : 0) | Load64(memory, stream));
        return true;
    }

    // Fills a large piece of memory. The original calls a function for this, which leaves some registers on the
    // stack; so do we
    bool LargeMemset(StoreOverlay& memory, uint32_t sp, uint32_t lr, const uint64_t saved[4], uint32_t dest, uint8_t value,
        uint32_t size)
    {
        for (uint32_t i = 0; i < 4; i++)
            Store64(memory, sp - 40 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        return cseries::Memset(memory, dest, value, size, kMemsetLimit);
    }

    // Sets or clears many bits: whole words first, then the rest in the last one
    std::optional<uint32_t> FillBits(StoreOverlay& memory, const PPCContext& ctx, bool set, uint32_t lr)
    {
        uint32_t frame = PushFrame(memory, ctx, 29, 112), bits = ctx.r3.u32, count = ctx.r4.u32;
        if (count == 0)
            return bits;
        if (int32_t(count) < 0)
            return std::nullopt;
        // All whole words but the last one at once
        uint32_t last = ((count + 31) >> 5) - 1;
        const uint64_t saved[4] = { ctx.r28.u64, ctx.r4.u64, ctx.r3.u64, last };
        if (last != 0 && !LargeMemset(memory, frame, lr, saved, bits, set ? 0xFF : 0, last * 4))
            return std::nullopt;
        // And in the last one only some of the bits
        uint32_t rest = count - last * 32, mask = rest == 32 ? 0xFFFFFFFFu : (1u << rest) - 1, word = bits + last * 4;
        memory.Store32(word, set ? memory.Load32(word) | mask : memory.Load32(word) & ~mask);
        return bits;
    }
}

// Fills much memory with a value.
//   In:  r3 where; r4 value; r5 how many bytes
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820800C8, large_memset, {
    StoreOverlay memory(stores);
    const uint64_t saved[4] = { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    if (!LargeMemset(memory, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, uint8_t(ctx.r4.u32), ctx.r5.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// Sets the first bits of a list of bits.
//   In:  r3 list; r4 how many
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82302FC0, bits_set_first, {
    StoreOverlay memory(stores);
    return FillBits(memory, ctx, true, 0x82302FFC);
})

// Clears the first bits of a list of bits.
//   In:  r3 list; r4 how many
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82200CF8, bits_clear_first, {
    StoreOverlay memory(stores);
    return FillBits(memory, ctx, false, 0x82200D34);
})

// Takes some bits from the packed data.
//   In:  r3 stream {+0 buffer, +8 how many bits are in it, +6148 next byte, +6152 how many bytes are left}; r4 how
//        many
//   Out: r3 = the bits
// (name unconfirmed)
H3_REPLACE_STORES(82314BB0, inflate_bits_read, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112);
    const uint32_t lrs[4] = { 0x82314C10, 0x82314C20, 0x82314C34, 0x82314C48 };
    // The lowest bits of the buffer; a table has the masks
    uint32_t value = memory.Load32(kBitMasks + ctx.r4.u32 * 4) & uint32_t(Load64(memory, ctx.r3.u32));
    if (!Consume(memory, frame, lrs, ctx.r3.u64, ctx.r4.u32, value, ctx.r30.u64))
        return std::nullopt;
    return value;
})

// Takes the next thing (a letter, or "copy something from before") from the packed data.
//   In:  r3 stream; r4 table for the first 8 bits; r5 tree for longer codes
//   Out: r3 = its number
// (name unconfirmed)
H3_REPLACE_STORES(82314C98, inflate_symbol_read, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112);
    const uint32_t lrs[4] = { 0x82314D28, 0x82314D38, 0x82314D4C, 0x82314D60 };
    uint64_t buffer = Load64(memory, ctx.r3.u32);
    // Look up the next 8 bits
    uint32_t entry = memory.Load32(ctx.r4.u32 + (uint32_t(buffer) & 0xFF) * 4), code = uint32_t(buffer >> 8);
    // Below 0: the code is longer. Each further bit says left or right in the tree
    for (uint32_t steps = 0; int32_t(entry) < 0; steps++)
    {
        if (steps == 64)
            return std::nullopt;
        entry = memory.Load32(ctx.r5.u32 + ((code & 1) - entry - 1) * 4);
        code >>= 1;
    }
    // The upper half of the entry says how long the code was
    if (!Consume(memory, frame, lrs, ctx.r3.u64, uint32_t(int32_t(entry) >> 16), entry & 0xFFFF, ctx.r30.u64))
        return std::nullopt;
    return entry & 0xFFFF;
})
