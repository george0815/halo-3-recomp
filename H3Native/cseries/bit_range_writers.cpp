// Bit-vector marks and range-list offsets that call their leaf helpers
// (docs/ROADMAP.md 6.2, cseries; addresses 8221B-8221D): an entry's
// index list marked into one bit vector and, for indices seen for the
// first time, their own entries into another (inlining 82140D00
// bit_vector_mark_entry_indices, an H3_REPLACE_STORES native), and an
// offset mapped through one of two range lists (inlining 8221BC58
// range_list_map_offset, an H3_REPLACE_STORES native), and a once-only
// mark in front of the first (82140C38, inlining 8221DEB0 with the
// registers at its bl), decompiled as H3_REPLACE_STORES (replace.h). No float. Frames are recorded:
// __savegprlr_N, the back chain, the std of the 64-bit bit-vector
// arguments into the caller's parameter area (the bit vectors are their
// HIGH words, read back with lwz) and 82140D00's std of its r5 into ours.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;

    // 8221DEB0: more bit marks than this (the u16 counts nest) is stale.
    constexpr uint32_t kMaxMarks = 1u << 22;
    // 8221BC58's s32 range count past this is stale (declined).
    constexpr int32_t kMaxRanges = 0x100000;

    // __savegprlr_N: rN .. r31 at -8 x (33 - N) .. -16 from the caller's
    // r1, LR (r12) at -8.
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // The same through a StoreOverlay.
    void SaveGprLr(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
        {
            uint32_t at = ctx.r1.u32 - 8 * uint32_t(33 - n);
            memory.Store32(at, uint32_t(registers[n - 14]->u64 >> 32));
            memory.Store32(at + 4, registers[n - 14]->u32);
        }
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // Sets bit (index & 31) of word (index >> 5) of the vector at bits.
    void SetBit(StoreOverlay& memory, uint32_t bits, uint32_t index)
    {
        uint32_t word = ((index >> 5) << 2) + bits;
        memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
    }

    // 8221BC58 range_list_map_offset(owner, list, offset, out) -> bool:
    // list r4 of the owner (+4: 16-byte lists, +4 s32 count, +8 8-byte
    // ranges {start, length}); for the first range holding the offset
    // (unsigned) *out = offset - start + the lengths before it, true;
    // false when the offset is below a range's start first, or none holds
    // it. nullopt for a count past kMaxRanges.
    std::optional<bool> RangeListMap(StoreOverlay& memory, uint32_t owner, uint32_t index, uint32_t offset, uint32_t out)
    {
        uint32_t list = memory.Load32(owner + 4) + ((index << 4) & 0xFFFFFFF0);
        int32_t count = int32_t(memory.Load32(list + 4));
        if (count <= 0)
            return false;
        if (count > kMaxRanges)
            return std::nullopt;
        uint32_t range = memory.Load32(list + 8);
        uint32_t before = 0;
        for (int32_t i = 0; i < count; i++, range += 8)
        {
            uint32_t start = memory.Load32(range);
            if (offset < start)
                return false;
            uint32_t length = memory.Load32(range + 4);
            if (offset - start < length)
            {
                memory.Store32(out, before - start + offset);
                return true;
            }
            before += length;
        }
        return false;
    }
}

namespace
{
    // 8221DEB0 bit_vectors_mark_entry_closure with the registers it's
    // called with (ctx: r1, LR, r3 .. r6, r25 .. r31 as at the bl),
    // through memory. nullopt: decline.
    std::optional<uint32_t> MarkEntryClosure(StoreOverlay& memory, const PPCContext& ctx)
    {
        uint32_t table = ctx.r3.u32, index = ctx.r4.u32, sp = ctx.r1.u32;
        SaveGprLr(memory, ctx, 25);
        uint32_t frame = sp - 144;
        memory.Store32(frame, sp);
        uint32_t count = memory.Load32(table + 24);
        memory.Store32(sp + 32, uint32_t(ctx.r5.u64 >> 32));
        memory.Store32(sp + 36, ctx.r5.u32);
        memory.Store32(sp + 40, uint32_t(ctx.r6.u64 >> 32));
        memory.Store32(sp + 44, ctx.r6.u32);
        if (index >= count)
            return 0u;
        uint32_t entry = ((index << 3) & 0xFFFFFFF8) + memory.Load32(table + 28);
        int32_t first = int16_t(memory.Load16(entry + 2));
        if (first == -1)
            return 0u;
        uint32_t marks = 0;
        uint32_t indices = memory.Load16(entry + 0);
        if (indices != 0)
        {
            uint32_t seen = memory.Load32(sp + 32);
            uint32_t offset = uint32_t(first) << 2;
            for (; indices != 0; indices--, offset += 4)
            {
                uint32_t word = memory.Load32(offset + memory.Load32(table + 20));
                uint32_t low = word & 0xFFFF;
                uint32_t seenWord = (uint32_t(int32_t(low) >> 5) << 2) + seen;
                if ((memory.Load32(seenWord) & (1u << (low & 31))) != 0)
                    continue;
                // 82140D00 (table, word, r6), frameless at our frame.
                uint32_t child = memory.Load32(table + 12) + ((word << 3) & 0x7FFF8);
                memory.Store32(frame + 32, uint32_t(ctx.r6.u64 >> 32));
                memory.Store32(frame + 36, ctx.r6.u32);
                uint32_t childCount = memory.Load16(child + 2);
                uint32_t childOffset = (memory.Load32(child + 4) << 2) & 0xFFFFFFFC;
                if (childCount != 0)
                {
                    uint32_t bits = memory.Load32(frame + 32);
                    for (; childCount != 0; childCount--, childOffset += 4)
                    {
                        if (++marks > kMaxMarks)
                            return std::nullopt;
                        SetBit(memory, bits, memory.Load32(memory.Load32(table + 4) + childOffset) & 0xFFFF);
                    }
                }
                memory.Store32(seenWord, memory.Load32(seenWord) | (1u << (low & 31)));
            }
        }
        uint32_t direct = memory.Load16(entry + 4);
        int32_t start = int16_t(memory.Load16(entry + 6));
        if (direct != 0)
        {
            uint32_t bits = memory.Load32(sp + 40);
            uint32_t offset = uint32_t(start) << 2;
            for (; direct != 0; direct--, offset += 4)
                SetBit(memory, bits, memory.Load32(offset + memory.Load32(table + 4)) & 0xFFFF);
        }
        return 1u;
    }
}

// bit_vectors_mark_entry_closure(r3 table, r4 entry index, r5 seen (bit
// vector in the HIGH word), r6 marks (likewise)) -> bool:
// __savegprlr_25, the 144-byte frame, std r5 / r6 at the caller's +32 /
// +40 (both before the range test) recorded. r4 at or past +24
// (unsigned) or the entry's (+28 + 8 r4) s16 +2 NONE -> 0. Else for its
// u16 +0 indices from word s16 +2 of +20 (reread each step): an index
// (low half) whose bit in seen is clear gets 82140D00(table, the word,
// r6) (its std of r6 at its +32 = our frame +32; then the word's entry
// (+12 + 8 (word & 0xFFFF)) u16 +2 indices from +4's words (+4) set in
// marks) and its seen bit set; then the entry's u16 +4 indices from s16
// +6 of +4 are set in marks; r3 = 1 (name unconfirmed).
H3_REPLACE_STORES(8221DEB0, bit_vectors_mark_entry_closure, {
    StoreOverlay memory(stores);
    return MarkEntryClosure(memory, ctx);
})

// range_pair_map_offset(r3 owner, r4 index, r5 offset, r7 byte out, r8
// word out) -> bool: __savegprlr_26 and the 144-byte frame recorded. The
// owner's +20 16-byte records [r4]: s16 +12 NONE -> *byte = 0, *word =
// offset, 1. Else s16 +14 not NONE and 8221BC58(owner, +14, offset,
// word out) maps it -> *byte = 1, *word += +8, 1; else 8221BC58(owner,
// +12, ...) maps it -> *byte = 0, *word += +4, 1; else 0 (name
// unconfirmed).
H3_REPLACE_STORES(8221BB78, range_pair_map_offset, {
    uint32_t owner = ctx.r3.u32, offset = ctx.r5.u32, byteOut = ctx.r7.u32, wordOut = ctx.r8.u32, sp = ctx.r1.u32;
    SaveGprLr(stores, ctx, 26);
    StoreOverlay memory(stores);
    memory.Store32(sp - 144, sp);
    uint32_t record = ((ctx.r4.u32 << 4) & 0xFFFFFFF0) + memory.Load32(owner + 20);
    int32_t primary = int16_t(memory.Load16(record + 12));
    if (primary == -1)
    {
        memory.Store8(byteOut, 0);
        memory.Store32(wordOut, offset);
        return 1u;
    }
    int32_t secondary = int16_t(memory.Load16(record + 14));
    if (secondary != -1)
    {
        std::optional<bool> mapped = RangeListMap(memory, owner, uint32_t(secondary), offset, wordOut);
        if (!mapped)
            return std::nullopt;
        if (*mapped)
        {
            uint32_t value = memory.Load32(wordOut) + memory.Load32(record + 8);
            memory.Store8(byteOut, 1);
            memory.Store32(wordOut, value);
            return 1u;
        }
    }
    std::optional<bool> mapped = RangeListMap(memory, owner, uint32_t(primary), offset, wordOut);
    if (!mapped)
        return std::nullopt;
    if (!*mapped)
        return 0u;
    uint32_t value = memory.Load32(wordOut) + memory.Load32(record + 4);
    memory.Store8(byteOut, 0);
    memory.Store32(wordOut, value);
    return 1u;
})

// bit_vector_mark_entry_once(r3 owner, r4 index) -> bool: __savegprlr_29
// and the 128-byte frame recorded. The index's (low half) bit in the
// owner's +16400 vector set -> 1. Else frame +80 / +84 = owner + 16 /
// 0xFFFF, +88 / +92 = owner + 8208 / 0xFFFF (two 64-bit bit-vector
// arguments, the vectors in the HIGH words) and, r4 not -1, 8221DEB0
// ((owner +4) +0 word + 0x28004, r4, ld +88, ld +80) (its frame below
// ours); its result set -> the +16400 bit set; r3 = the result (0 for r4
// -1) (name unconfirmed).
H3_REPLACE_STORES(82140C38, bit_vector_mark_entry_once, {
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint32_t index = ctx.r4.u32 & 0xFFFF;
    uint32_t word = owner + 16400 + ((index >> 5) << 2);
    if ((memory.Load32(word) & (1u << (index & 31))) != 0)
        return 1u;
    uint32_t table = memory.Load32(memory.Load32(owner + 4));
    memory.Store32(frame + 80, owner + 16);
    memory.Store32(frame + 88, owner + 8208);
    memory.Store32(frame + 84, 0xFFFF);
    memory.Store32(frame + 92, 0xFFFF);
    if (ctx.r4.u32 == 0xFFFFFFFF)
        return 0u;
    PPCContext call = ctx;
    call.r1.u64 = (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | frame;
    call.lr = 0x82140CCC;
    call.r3.u64 = uint64_t(table) + 0x28004;
    call.r5.u64 = uint64_t(memory.Load32(frame + 88)) << 32 | memory.Load32(frame + 92);
    call.r6.u64 = uint64_t(memory.Load32(frame + 80)) << 32 | memory.Load32(frame + 84);
    call.r29.u64 = 1;
    call.r30.u64 = index;
    call.r31.u64 = ctx.r3.u64;
    std::optional<uint32_t> result = MarkEntryClosure(memory, call);
    if (!result)
        return std::nullopt;
    if (*result != 0)
        memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
    return *result;
})
