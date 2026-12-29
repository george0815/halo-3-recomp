// Four small helpers for tables and bits: a hash table, two sets of bits, and a 3x3 matrix (docs/ROADMAP.md 6.4).
//
// Some also write what the original leaves on the stack. The game sometimes reads old stack contents by mistake, so
// even that has to be the same. H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>
#include <utility>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
}

// Adds an entry to a hash table that has room for 4096.
//   In:  r3 table; r4 and r5 the two parts of the key; r6 (16 bits) and r7 what to keep
//   Out: r3 = 1, or 0 when the table is full
// The table: +0 the first entry of each bucket (16 bits), +1024 the entries {+0 r7, +4 r6, +6 the next entry of the
// same bucket}, +0x8400 how many, +0x8402 which bits of the hash count.
// (name unconfirmed)
H3_REPLACE_INT(820B0C90, hash_table_insert, {
    constexpr uint32_t kCount = 0x8400;  // how many there are
    constexpr uint32_t kMask = 0x8402;
    const uint32_t table = ctx.r3.u32;
    // The original saves two registers on the stack
    Store64(ctx.r1.u32 - 16, ctx.r30.u64);
    Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    // 4096 entries: full
    const int32_t count = int16_t(Load16(table + kCount));
    if (count >= 4096)
        return 0;
    // Mix the two parts of the key into one number, and keep only the bits the table uses: that is the bucket.
    // * 2 because each bucket is a 16-bit number
    const uint32_t hash = ctx.r4.u32 * 3307 + ctx.r5.u32 * 3;
    const uint32_t bucket = uint32_t(int32_t(int16_t(uint16_t(hash & Load16(table + kMask))))) * 2;
    // The entry that was first in this bucket until now, and the place of the new one (the next free one)
    const uint16_t head = Load16(table + bucket);
    const uint32_t entry = uint32_t(count) * 8 + table;
    // One entry more, and the new one is now first in its bucket
    Store16(table + kCount, uint16_t(count + 1));
    Store16(table + bucket, uint16_t(count));
    // Fill the entry in: what to keep, and which entry comes after it (the old first)
    Store16(entry + 1028, uint16_t(ctx.r6.u32));
    Store32(table + (uint32_t(count) + 128) * 8, ctx.r7.u32);
    Store16(entry + 1030, head);
    return 1;
})

// Joins two sets of 4096 bits: a bit is on when it is on in either.
//   In:  r3 and r4 the sets
//   Out: r5 the result, which may be one of the two; r3 = what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(820D5B10, bit_vector_4096_or, {
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t last = 0;
    // 128 words of 32 bits, in groups of 8. Within a group the original goes backwards, and so do we, in case the
    // result goes over one of the inputs
    for (uint32_t group = 0; group < 16; group++)
    {
        const uint32_t at = group * 32;
        for (int32_t i = 7; i >= 0; i--)
        {
            const uint32_t offset = at + uint32_t(i) * 4;
            const uint32_t aw = Load32(a + offset);
            const uint32_t bw = Load32(b + offset);
            // | turns on every bit that is on in either
            Store32(out + offset, aw | bw);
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
H3_REPLACE_INT(820F2FC0, real_matrix3x3_transpose, {
    const uint32_t in = ctx.r3.u32, out = ctx.r4.u32;
    // Copying a float through a register changes a few special NaN values, so do that here as well
    auto move = [&](uint32_t to, uint32_t bits) { Store32(to, FloatRegisterBits(bits)); };
    // In place: swap the three pairs across the diagonal
    if (in == out)
    {
        for (auto [i, j] : { std::pair<uint32_t, uint32_t>{ 1, 3 }, { 2, 6 }, { 5, 7 } })
        {
            const uint32_t first = Load32(in + 4 * i), second = Load32(in + 4 * j);
            move(out + 4 * i, second);
            move(out + 4 * j, first);
        }
        return out;
    }
    // To another place: number i of the result is number order[i] of the matrix
    const uint32_t order[9] = { 0, 3, 6, 1, 4, 7, 2, 5, 8 };  // out element i = in element order[i]
    for (uint32_t i = 0; i < 9; i++)
        move(out + 4 * i, Load32(in + 4 * order[i]));
    return out;
})

// Finds the next bit that is on, going through 16 sets of bits one after the other.
//   In:  r3 cursor {+0 the 16 sets, +64 how many bits each has, +128 which set, +132 which bit}
//   Out: r3 = 1 with the cursor on that bit, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8220DD28, bit_set_cursor_next, {
    constexpr uint32_t kRow = 128;
    constexpr uint32_t kBit = 132;
    constexpr uint32_t kCounts = 64;
    constexpr int32_t kRows = 16;
    const uint32_t cursor = ctx.r3.u32;
    // The original leaves this on the stack too
    Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    Store64(ctx.r1.u32 - 24, ctx.r30.u64);
    Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    Store32(ctx.r1.u32 - 112, ctx.r1.u32);
    // Small helpers that read the cursor: which set, which bit, how many bits a set has
    auto row = [&] { return int32_t(Load32(cursor + kRow)); };
    auto bit = [&] { return int32_t(Load32(cursor + kBit)); };
    auto count = [&](int32_t r) { return int32_t(Load32(cursor + kCounts + uint32_t(r) * 4)); };
    // Is the cursor on a bit that exists?
    auto inside = [&] { return row() < kRows && bit() < count(row()); };
    // Is it on a bit that exists and is on? Bits are kept 32 to a word: b >> 5 is the word, b & 31 the bit in it
    auto isSet = [&] {
        const int32_t r = row();
        if (!(r < kRows && bit() < count(r)) || count(r) <= 0)
            return 0u;
        const int32_t b = bit();
        const uint32_t words = Load32(cursor + uint32_t(r) * 4);
        const uint32_t word = Load32(words + uint32_t(b >> 5) * 4);
        return (word & (1u << (uint32_t(b) & 31))) != 0 ? 1u : 0u;
    };
    for (;;)
    {
        // Go to the next bit. After the last set there is nothing more
        Store32(cursor + kBit, uint32_t(bit() + 1));
        if (row() >= kRows)
            return isSet();
        // Past the end of this set: go to the first bit of the next one that has any
        while (!inside())
        {
            Store32(cursor + kBit, 0);
            Store32(cursor + kRow, uint32_t(row() + 1));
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
