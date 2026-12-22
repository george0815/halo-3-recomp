// Marking what is needed in lists of bits, and finding where something is in a file that is stored in pieces.
//
// A "bit vector" is a long row of bits, one for each thing: 1 means yes. ">> 5" picks the word (32 bits in each), & 31 the
// bit in it.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;

    // More than this can't be right: then the original function handles it
    constexpr uint32_t kMaxMarks = 1u << 22;
    // More than this can't be right: then the original function handles it
    constexpr int32_t kMaxRanges = 0x100000;

    // What the original function leaves on the stack: its registers from "first" on, and the return address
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
        // ">> 5" picks the word (32 bits in each), & 31 the bit
        uint32_t word = ((index >> 5) << 2) + bits;
        memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
    }

    // Finds where something is when only pieces of a long row are kept. A list says which pieces: {begins at, how
    // long}. The place is how far into its piece it is, plus the lengths of all pieces before. False when it isn't in
    // any piece
    std::optional<bool> RangeListMap(StoreOverlay& memory, uint32_t owner, uint32_t index, uint32_t offset, uint32_t out)
    {
        // The list is made of pieces: {where one starts, how long it is}
        uint32_t list = memory.Load32(owner + 4) + ((index << 4) & 0xFFFFFFF0);
        int32_t count = int32_t(memory.Load32(list + 4));
        if (count <= 0)
            return false;
        if (count > kMaxRanges)
            return std::nullopt;
        // Go from piece to piece, and count how many entries come before each
        uint32_t range = memory.Load32(list + 8);
        uint32_t before = 0;
        for (int32_t i = 0; i < count; i++, range += 8)
        {
            uint32_t start = memory.Load32(range);
            // In a gap between two pieces
            if (offset < start)
                return false;
            uint32_t length = memory.Load32(range + 4);
            // In this one: how far in, and the length of all before it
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
    // Marks an entry, and all that it needs in turn. (The code of bit_vectors_mark_entry_closure.) No value:
    // let the original function handle it
    std::optional<uint32_t> MarkEntryClosure(StoreOverlay& memory, const PPCContext& ctx)
    {
        uint32_t table = ctx.r3.u32, index = ctx.r4.u32, sp = ctx.r1.u32;
        // What the original function leaves on the stack
        SaveGprLr(memory, ctx, 25);
        uint32_t frame = sp - 144;
        memory.Store32(frame, sp);
        uint32_t count = memory.Load32(table + 24);
        memory.Store32(sp + 32, uint32_t(ctx.r5.u64 >> 32));
        memory.Store32(sp + 36, ctx.r5.u32);
        memory.Store32(sp + 40, uint32_t(ctx.r6.u64 >> 32));
        memory.Store32(sp + 44, ctx.r6.u32);
        // There is no such entry
        if (index >= count)
            return 0u;
        uint32_t entry = ((index << 3) & 0xFFFFFFF8) + memory.Load32(table + 28);
        int32_t first = int16_t(memory.Load16(entry + 2));
        if (first == -1)
            return 0u;
        uint32_t marks = 0;
        // An entry has groups, and things of its own. First the groups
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
                // Done already? Then not once more
                if ((memory.Load32(seenWord) & (1u << (low & 31))) != 0)
                    continue;
                // Mark all things of the group
                uint32_t child = memory.Load32(table + 12) + ((word << 3) & 0x7FFF8);
                memory.Store32(frame + 32, uint32_t(ctx.r6.u64 >> 32));
                memory.Store32(frame + 36, ctx.r6.u32);
                // How many things the group has, and where their numbers begin (4 bytes each)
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
                // And note that this group is done
                memory.Store32(seenWord, memory.Load32(seenWord) | (1u << (low & 31)));
            }
        }
        // Then the entry's own things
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

// Marks everything that an entry needs: its own things and those of its groups.
//   In:  r3 table {+4 numbers of things, +12 groups, +20 numbers of groups, +24 how many entries, +28 entries}; r4
//        entry; r5 bits: groups that are done; r6 bits: things that are needed (both in the upper half of the
//        register)
//   Out: r3 = 1, or 0 when there is no such entry
// (name unconfirmed)
H3_REPLACE_STORES(8221DEB0, bit_vectors_mark_entry_closure, {
    StoreOverlay memory(stores);
    return MarkEntryClosure(memory, ctx);
})

// Finds where a place in some data really is. The data is in two parts, each made of pieces: one that is always
// there, and one that is loaded when it is needed.
//   In:  r3 owner {+4 lists, +20 records}; r4 which record; r5 place; r7 where to put which part (0 or 1); r8 where
//        to put the place in it
//   Out: r3 = 1, or 0 when it is in neither
// (name unconfirmed)
H3_REPLACE_STORES(8221BB78, range_pair_map_offset, {
    uint32_t owner = ctx.r3.u32, offset = ctx.r5.u32, byteOut = ctx.r7.u32, wordOut = ctx.r8.u32, sp = ctx.r1.u32;
    SaveGprLr(stores, ctx, 26);
    StoreOverlay memory(stores);
    memory.Store32(sp - 144, sp);
    uint32_t record = ((ctx.r4.u32 << 4) & 0xFFFFFFF0) + memory.Load32(owner + 20);
    int32_t primary = int16_t(memory.Load16(record + 12));
    // It isn't in pieces: the place stays as it is
    if (primary == -1)
    {
        memory.Store8(byteOut, 0);
        memory.Store32(wordOut, offset);
        return 1u;
    }
    int32_t secondary = int16_t(memory.Load16(record + 14));
    // First try the second part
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
    // Then the first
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

// Marks everything that an entry needs, unless that was done before.
//   In:  r3 owner {+4 table, +16 bits: groups, +8208 bits: things, +16400 bits: entries that are done}; r4 entry
//   Out: r3 = 1, or 0 when there is no such entry
// (name unconfirmed)
H3_REPLACE_STORES(82140C38, bit_vector_mark_entry_once, {
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint32_t index = ctx.r4.u32 & 0xFFFF;
    uint32_t word = owner + 16400 + ((index >> 5) << 2);
    // Done before
    if ((memory.Load32(word) & (1u << (index & 31))) != 0)
        return 1u;
    uint32_t table = memory.Load32(memory.Load32(owner + 4));
    // The two lists of bits, each with how many bits it has, on the stack
    memory.Store32(frame + 80, owner + 16);
    memory.Store32(frame + 88, owner + 8208);
    memory.Store32(frame + 84, 0xFFFF);
    memory.Store32(frame + 92, 0xFFFF);
    if (ctx.r4.u32 == 0xFFFFFFFF)
        return 0u;
    // The function above, with the registers as the original has them at this point: it leaves them on the stack
    PPCContext call = ctx;
    call.r1.u64 = (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | frame;
    call.lr = 0x82140CCC;
    call.r3.u64 = uint64_t(table) + 0x28004;
    // The four words that say which bits, two in each register
    call.r5.u64 = uint64_t(memory.Load32(frame + 88)) << 32 | memory.Load32(frame + 92);
    call.r6.u64 = uint64_t(memory.Load32(frame + 80)) << 32 | memory.Load32(frame + 84);
    call.r29.u64 = 1;
    call.r30.u64 = index;
    call.r31.u64 = ctx.r3.u64;
    std::optional<uint32_t> result = MarkEntryClosure(memory, call);
    if (!result)
        return std::nullopt;
    // Note that this one is done
    if (*result != 0)
        memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
    return *result;
})
