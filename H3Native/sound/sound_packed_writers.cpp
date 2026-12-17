// Sound-range packed-value readers that write (docs/ROADMAP.md 6.4;
// addresses 820FA378, 821F9590): a value of up to 63 bits read from the
// packed table at (0x827E3640) +112 into the frame with memcpy and
// byte-swapped, gated by the current definition's flag, and its caller
// that takes a cached word instead when the flags allow (clearing it on
// request), decompiled as H3_REPLACE_STORES (replace.h). The memcpy
// (sub_8258E090) goes through cseries::Memcpy (its red-zone save of the
// dest register and the copy are recorded); the frame (LR, back chain,
// the zeroed word at +80, in the copy's pieces) is recorded. 821F9590 tail-calls 820FA378 (the
// frame then sits below 821F9590's caller's r1). No float. Names are
// guesses ("name unconfirmed").

#include "cseries/guest_memcpy.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::cseries::Memcpy;
    using h3::native::cseries::StoreOverlay;

    // lis -32130 (0x827E0000) + 13888 = 0x827E3640 (+0 the packed table:
    // +64 12-byte entries, +112 the bits; byte +4 picks the width field).
    // lis -32131 (0x827D0000) - 2556 = 0x827CF604 (+188 count / +192 the
    // current definition, its tag index at +12), - 244 = 0x827CFF0C (the
    // tag table: 8-byte entries, address at +4).
    constexpr uint32_t kPacked = 0x827E3640;
    constexpr uint32_t kCurrent = 0x827CF604;
    constexpr uint32_t kTagTable = 0x827CFF0C;

    constexpr uint32_t kFrame = 96;

    // 820FA378's body for (r3 source, r4 entry) with the caller's stack
    // pointer stack and LR lr: frame (LR at stack - 8, back chain at
    // stack - 96, +80 = 0); the source's definition entry (s8 +2, 152
    // bytes into the current definition's tag +4 block) has u16 +10 bit
    // 0x20 -> 0. Width = entry +8 bits 26..31 (byte +4 of 0x827E3640 set)
    // or bits 20..25; at most 1 -> 0. Else memcpy(frame + 80, (+0) +112
    // + (u16 entry +6 >> 3), (width + 7) >> 3) and the word at +80
    // byte-swapped.
    std::optional<uint32_t> PackedValue(StoreOverlay& memory, GuestStores& stores, uint32_t lr, uint64_t stack, uint32_t source,
        uint32_t entry)
    {
        uint32_t top = uint32_t(stack);
        stores.Store32(top - 8, lr);
        uint64_t sp = stack - kFrame;
        memory.Store32(uint32_t(sp), top);
        uint32_t current = memory.Load32(kCurrent);
        uint32_t definition = memory.Load32(current + 188) != 0 ? memory.Load32(current + 192) : 0;
        uint32_t tagIndex = memory.Load32(definition + 12);
        int32_t index = int8_t(memory.Load8(source + 2));
        uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((tagIndex << 3) & 0x7FFF8) + 4);
        uint32_t element = memory.Load32(tag + 4) + uint32_t(index * 152);
        // The stw of 0 at +80 comes first in the original; it is recorded
        // here, before anything reads +80, in the pieces the copy will
        // overwrite (a word for copies of 4 bytes or more, else bytes):
        // GuestStores::Match pairs stores only at the same address and size.
        uint32_t zero = uint32_t(sp) + 80;
        if (((memory.Load16(element + 10) >> 5) & 1) != 0)
        {
            memory.Store32(zero, 0);
            return 0u;
        }
        uint32_t bits = memory.Load32(entry + 8);
        uint32_t width = memory.Load8(kPacked + 4) != 0 ? (bits >> 26) & 0x3F : (bits >> 20) & 0x3F;
        if (int32_t(width) <= 1)
        {
            memory.Store32(zero, 0);
            return 0u;
        }
        uint32_t size = ((width + 7) >> 3) & 0x1FFFFFFF;
        if (size >= 4)
            memory.Store32(zero, 0);
        else
            for (uint32_t i = 0; i < 4; i++)
                memory.Store8(zero + i, 0);
        uint32_t from = ((uint32_t(memory.Load16(entry + 6)) >> 3) & 0x1FFFFFFF) + memory.Load32(memory.Load32(kPacked) + 112);
        if (!Memcpy(memory, uint32_t(sp), sp + 80, from, size))
            return std::nullopt;
        return __builtin_bswap32(memory.Load32(uint32_t(sp) + 80));
    }
}

// sound_packed_value_get(r3 source, r4 entry) -> the value or 0 (see
// PackedValue) (name unconfirmed).
H3_REPLACE_STORES(820FA378, sound_packed_value_get, {
    StoreOverlay memory(stores);
    return PackedValue(memory, stores, uint32_t(ctx.lr), ctx.r1.u64, ctx.r3.u32, ctx.r4.u32);
})

// sound_record_value_get(r3 source, r4 flags, r5 record, r6 index, r7
// s16 offset, r8 byte clear) -> a word: flags bit 0x20 or 0x10 with
// record +96 not NONE -> record +152 + 36 index (cleared to 0 when clear
// is set); else 820FA378 tail-called with entry = (0x827E3640) +64 + 12
// (s16 source +6 + offset) (name unconfirmed).
H3_REPLACE_STORES(821F9590, sound_record_value_get, {
    uint32_t source = ctx.r3.u32, record = ctx.r5.u32;
    StoreOverlay memory(stores);
    uint32_t flags = memory.Load32(ctx.r4.u32);
    if ((flags & 0x30) != 0 && memory.Load32(record + 96) != 0xFFFFFFFF)
    {
        uint32_t slot = ((ctx.r6.u32 * 9) << 2) + record + 152;
        uint32_t value = memory.Load32(slot);
        if ((ctx.r8.u32 & 0xFF) != 0)
            memory.Store32(slot, 0);
        return value;
    }
    int32_t index = int32_t(int16_t(memory.Load16(source + 6))) + int32_t(int16_t(ctx.r7.u32));
    uint32_t entry = ((uint32_t(index) * 3) << 2) + memory.Load32(memory.Load32(kPacked) + 64);
    return PackedValue(memory, stores, uint32_t(ctx.lr), ctx.r1.u64, source, entry);
})
