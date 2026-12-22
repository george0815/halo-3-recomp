// Four small helpers for tables and bits: a hash table, two sets of bits, and a 3x3 matrix (docs/ROADMAP.md 6.4).
//
// Some also write what the original leaves on the stack. The game sometimes reads old stack contents by mistake, so
// even that has to be the same. H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>
#include <utility>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;
}

// Adds an entry to a hash table that has room for 4096.
//   In:  r3 table; r4 and r5 the two parts of the key; r6 (16 bits) and r7 what to keep
//   Out: r3 = 1, or 0 when the table is full
// The table: +0 the first entry of each bucket (16 bits), +1024 the entries {+0 r7, +4 r6, +6 the next entry of the
// same bucket}, +0x8400 how many, +0x8402 which bits of the hash count.
// (name unconfirmed)
H3_REPLACE_STORES(820B0C90, hash_table_insert, {
    constexpr uint32_t kCount = 0x8400;  // how many there are
    constexpr uint32_t kMask = 0x8402;
    uint32_t table = ctx.r3.u32;
    // The original saves two registers on the stack; the check compares that too
    stores.Store64(ctx.r1.u32 - 16, ctx.r30.u64);
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    // 4096 entries: full
    int32_t count = int16_t(objects::Load16(table + kCount));
    if (count >= 4096)
        return 0;
    // Mix the two parts of the key into one number, and keep only the bits the table uses: that is the bucket.
    // * 2 because each bucket is a 16-bit number
    uint32_t hash = ctx.r4.u32 * 3307 + ctx.r5.u32 * 3;
    uint32_t bucket = uint32_t(int32_t(int16_t(uint16_t(hash & objects::Load16(table + kMask))))) * 2;
    // The entry that was first in this bucket until now, and the place of the new one (the next free one)
    uint16_t head = objects::Load16(table + bucket);
    uint32_t entry = uint32_t(count) * 8 + table;
    // One entry more, and the new one is now first in its bucket
    stores.Store16(table + kCount, uint16_t(count + 1));
    stores.Store16(table + bucket, uint16_t(count));
    // Fill the entry in: what to keep, and which entry comes after it (the old first)
    stores.Store16(entry + 1028, uint16_t(ctx.r6.u32));
    stores.Store32(table + (uint32_t(count) + 128) * 8, ctx.r7.u32);
    stores.Store16(entry + 1030, head);
    return 1;
})

// Joins two sets of 4096 bits: a bit is on when it is on in either.
//   In:  r3 and r4 the sets
//   Out: r5 the result, which may be one of the two; r3 = what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820D5B10, bit_vector_4096_or, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    StoreOverlay memory(stores);
    uint32_t last = 0;
    // 128 words of 32 bits, in groups of 8. Within a group the original goes backwards, and so do we, in case the
    // result goes over one of the inputs
    for (uint32_t group = 0; group < 16; group++)
    {
        uint32_t at = group * 32;
        for (int32_t i = 7; i >= 0; i--)
        {
            uint32_t offset = at + uint32_t(i) * 4;
            uint32_t aw = memory.Load32(a + offset);
            uint32_t bw = memory.Load32(b + offset);
            // | turns on every bit that is on in either
            memory.Store32(out + offset, aw | bw);
            // The last word the original read stays in r3
            if (i == 0)
                last = aw;
        }
    }
    return last;
})

// Transposes a 3x3 matrix (swaps its rows and columns).
//   In:  r3 the matrix
//   Out: r4 the result, which may be the same place; r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(820F2FC0, real_matrix3x3_transpose, {
    uint32_t in = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    // Copying a float through a register changes a few special NaN values, so do that here as well
    auto move = [&](uint32_t to, uint32_t bits) { memory.Store32(to, objects::FloatRegisterBits(bits)); };
    // In place: swap the three pairs across the diagonal
    if (in == out)
    {
        for (auto [i, j] : { std::pair<uint32_t, uint32_t>{ 1, 3 }, { 2, 6 }, { 5, 7 } })
        {
            uint32_t first = memory.Load32(in + 4 * i), second = memory.Load32(in + 4 * j);
            move(out + 4 * i, second);
            move(out + 4 * j, first);
        }
        return out;
    }
    // To another place: number i of the result is number order[i] of the matrix
    const uint32_t order[9] = { 0, 3, 6, 1, 4, 7, 2, 5, 8 };  // out element i = in element order[i]
    for (uint32_t i = 0; i < 9; i++)
        move(out + 4 * i, memory.Load32(in + 4 * order[i]));
    return out;
})

// Finds the next bit that is on, going through 16 sets of bits one after the other.
//   In:  r3 cursor {+0 the 16 sets, +64 how many bits each has, +128 which set, +132 which bit}
//   Out: r3 = 1 with the cursor on that bit, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(8220DD28, bit_set_cursor_next, {
    constexpr uint32_t kRow = 128;
    constexpr uint32_t kBit = 132;
    constexpr uint32_t kCounts = 64;
    constexpr int32_t kRows = 16;
    constexpr uint32_t kMaxSteps = 1u << 22;
    uint32_t cursor = ctx.r3.u32;
    // What the original leaves on the stack; the check compares that too
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 24, ctx.r30.u64);
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store32(ctx.r1.u32 - 112, ctx.r1.u32);
    StoreOverlay memory(stores);
    // Small helpers that read the cursor: which set, which bit, how many bits a set has
    auto row = [&] { return int32_t(memory.Load32(cursor + kRow)); };
    auto bit = [&] { return int32_t(memory.Load32(cursor + kBit)); };
    auto count = [&](int32_t r) { return int32_t(memory.Load32(cursor + kCounts + uint32_t(r) * 4)); };
    // Is the cursor on a bit that exists?
    auto inside = [&] { return row() < kRows && bit() < count(row()); };
    // Is it on a bit that exists and is on? Bits are kept 32 to a word: b >> 5 is the word, b & 31 the bit in it
    auto isSet = [&] {
        int32_t r = row();
        if (!(r < kRows && bit() < count(r)) || count(r) <= 0)
            return 0u;
        int32_t b = bit();
        uint32_t words = memory.Load32(cursor + uint32_t(r) * 4);
        uint32_t word = memory.Load32(words + uint32_t(b >> 5) * 4);
        return (word & (1u << (uint32_t(b) & 31))) != 0 ? 1u : 0u;
    };
    for (uint32_t steps = 0;; steps++)
    {
        // More bits than this can't be right: let the original function handle it
        if (steps > kMaxSteps)
            return std::nullopt;
        // Go to the next bit. After the last set there is nothing more
        memory.Store32(cursor + kBit, uint32_t(bit() + 1));
        if (row() >= kRows)
            return isSet();
        // Past the end of this set: go to the first bit of the next one that has any
        while (!inside())
        {
            memory.Store32(cursor + kBit, 0);
            memory.Store32(cursor + kRow, uint32_t(row() + 1));
            if (!(row() < kRows))
                break;
        }
        // No sets left
        if (!inside())
            return isSet();
        // Found one. Otherwise go on with the next bit
        if (isSet())
            return isSet();  // the original calls 8220DE30 again
    }
})
