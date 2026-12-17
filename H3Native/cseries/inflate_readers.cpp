// The inflate stream's readers and two bit-mask fills (docs/ROADMAP.md
// 6.2, cseries; addresses 8208-8231): a bit field and a Huffman symbol
// from the compressed stream, a large memset and the first n bits of a
// mask set or cleared, decompiled as H3_REPLACE_STORES
// (replace.h). The stream: +0 64-bit bit buffer, +8 bits left in it, +6148
// the next input byte, +6152 input bytes left. Out of input the originals
// switch fibers to get more (82314990): the natives then decline. Frames
// are recorded (cseries/call_frame.h), nested ones too. Reads that follow
// a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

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

    constexpr uint32_t kBitMasks = 0x8202A5E8;  // lis -32253 (0x82030000) - 23064: (1 << n) - 1
    constexpr uint32_t kMemsetLimit = 0x80000;

    uint64_t Load64(const StoreOverlay& memory, uint32_t address)
    {
        return uint64_t(memory.Load32(address)) << 32 | memory.Load32(address + 4);
    }

    // 82314990 called with the stack pointer sp: r29 .. r31 and LR saved, a
    // 112-byte frame; nullopt when the input runs out.
    std::optional<uint32_t> ByteCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31,
        uint32_t stream)
    {
        Store64(memory, sp - 32, r29);
        Store64(memory, sp - 24, r30);
        Store64(memory, sp - 16, r31);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 112, sp);
        int32_t left = int32_t(memory.Load32(stream + 6152) - 1);
        if (left < 0)
            return std::nullopt;
        memory.Store32(stream + 6152, uint32_t(left));
        uint32_t next = memory.Load32(stream + 6148), value = memory.Load8(next);
        memory.Store32(stream + 6148, next + 1);
        return value;
    }

    // The next 32 bits (little-endian), as 82314BB0 and 82314C98 have it
    // inline: whole while four bytes are left, else by bytes. lrs: the
    // return addresses of the four byte reads; r29, r30: what those
    // registers hold at the first.
    std::optional<uint32_t> WordRead(StoreOverlay& memory, uint32_t frame, const uint32_t lrs[4], uint64_t r29, uint64_t r30,
        uint64_t streamRegister)
    {
        uint32_t stream = uint32_t(streamRegister), left = memory.Load32(stream + 6152);
        memory.Store32(stream + 6152, left - 4);
        if (int32_t(left - 4) >= 0)
        {
            uint32_t next = memory.Load32(stream + 6148);
            memory.Store32(stream + 6148, next + 4);
            return __builtin_bswap32(memory.Load32(next));
        }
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

    // Takes bits off the buffer and refills it when that leaves fewer than
    // none. false: decline.
    bool Consume(StoreOverlay& memory, uint32_t frame, const uint32_t lrs[4], uint64_t streamRegister, uint32_t bits, uint64_t r29,
        uint64_t r30)
    {
        uint32_t stream = uint32_t(streamRegister);
        uint64_t buffer = Load64(memory, stream);
        int32_t left = int32_t(memory.Load32(stream + 8) - bits);
        memory.Store32(stream + 8, uint32_t(left));
        bits &= 127;
        Store64(memory, stream, bits < 64 ? buffer >> bits : 0);
        if (left >= 0)
            return true;
        std::optional<uint32_t> word = WordRead(memory, frame, lrs, r29, r30, streamRegister);
        if (!word)
            return false;
        uint32_t shift = memory.Load32(stream + 8) + 32;
        memory.Store32(stream + 8, shift);
        shift &= 127;
        Store64(memory, stream, (shift < 64 ? uint64_t(*word) << shift : 0) | Load64(memory, stream));
        return true;
    }

    // 820800C8 called with the stack pointer sp: r28 .. r31 and LR saved,
    // no frame.
    bool LargeMemset(StoreOverlay& memory, uint32_t sp, uint32_t lr, const uint64_t saved[4], uint32_t dest, uint8_t value,
        uint32_t size)
    {
        for (uint32_t i = 0; i < 4; i++)
            Store64(memory, sp - 40 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        return cseries::Memset(memory, dest, value, size, kMemsetLimit);
    }

    // 82302FC0 / 82200CF8: the words below the last, then its low bits.
    std::optional<uint32_t> FillBits(StoreOverlay& memory, const PPCContext& ctx, bool set, uint32_t lr)
    {
        uint32_t frame = PushFrame(memory, ctx, 29, 112), bits = ctx.r3.u32, count = ctx.r4.u32;
        if (count == 0)
            return bits;
        if (int32_t(count) < 0)
            return std::nullopt;
        uint32_t last = ((count + 31) >> 5) - 1;
        const uint64_t saved[4] = { ctx.r28.u64, ctx.r4.u64, ctx.r3.u64, last };
        if (last != 0 && !LargeMemset(memory, frame, lr, saved, bits, set ? 0xFF : 0, last * 4))
            return std::nullopt;
        uint32_t rest = count - last * 32, mask = rest == 32 ? 0xFFFFFFFFu : (1u << rest) - 1, word = bits + last * 4;
        memory.Store32(word, set ? memory.Load32(word) | mask : memory.Load32(word) & ~mask);
        return bits;
    }
}

// large_memset(r3 dest, r4 value, r5 bytes) -> dest: with cache line and
// vector stores in the original. Saves r28-r31 and LR without a frame
// (name unconfirmed).
H3_REPLACE_STORES(820800C8, large_memset, {
    StoreOverlay memory(stores);
    const uint64_t saved[4] = { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    if (!LargeMemset(memory, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, uint8_t(ctx.r4.u32), ctx.r5.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// bits_set_first / bits_clear_first(r3 bits, r4 count) -> bits: the first
// count bits (names unconfirmed).
H3_REPLACE_STORES(82302FC0, bits_set_first, {
    StoreOverlay memory(stores);
    return FillBits(memory, ctx, true, 0x82302FFC);
})
H3_REPLACE_STORES(82200CF8, bits_clear_first, {
    StoreOverlay memory(stores);
    return FillBits(memory, ctx, false, 0x82200D34);
})

// inflate_bits_read(r3 stream, r4 count) -> that many bits off the buffer
// (the mask table at 0x8202A5E8), refilled after (name unconfirmed).
H3_REPLACE_STORES(82314BB0, inflate_bits_read, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112);
    const uint32_t lrs[4] = { 0x82314C10, 0x82314C20, 0x82314C34, 0x82314C48 };
    uint32_t value = memory.Load32(kBitMasks + ctx.r4.u32 * 4) & uint32_t(Load64(memory, ctx.r3.u32));
    if (!Consume(memory, frame, lrs, ctx.r3.u64, ctx.r4.u32, value, ctx.r30.u64))
        return std::nullopt;
    return value;
})

// inflate_symbol_read(r3 stream, r4 first-level table (256 s32), r5 tree)
// -> the symbol (low 16 bits of the entry; the high ones its length): a
// negative entry walks the tree by the following bits (name unconfirmed).
H3_REPLACE_STORES(82314C98, inflate_symbol_read, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112);
    const uint32_t lrs[4] = { 0x82314D28, 0x82314D38, 0x82314D4C, 0x82314D60 };
    uint64_t buffer = Load64(memory, ctx.r3.u32);
    uint32_t entry = memory.Load32(ctx.r4.u32 + (uint32_t(buffer) & 0xFF) * 4), code = uint32_t(buffer >> 8);
    for (uint32_t steps = 0; int32_t(entry) < 0; steps++)
    {
        if (steps == 64)
            return std::nullopt;
        entry = memory.Load32(ctx.r5.u32 + ((code & 1) - entry - 1) * 4);
        code >>= 1;
    }
    if (!Consume(memory, frame, lrs, ctx.r3.u64, uint32_t(int32_t(entry) >> 16), entry & 0xFFFF, ctx.r30.u64))
        return std::nullopt;
    return entry & 0xFFFF;
})
