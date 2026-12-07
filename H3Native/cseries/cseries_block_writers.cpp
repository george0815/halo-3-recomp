// Small cseries block writers (docs/ROADMAP.md 6.4 simulation callers;
// cseries helpers): a 4096-entry hash table insert, a 4096-bit vector OR,
// a 3x3 real matrix transpose and a 16-row bit set cursor, decompiled as
// H3_REPLACE_STORES (replace.h). Stores are recorded in listing order and
// reads that follow a store go through a StoreOverlay (the out pointers
// may alias the inputs). Red-zone saves and 8220DD28's frame are recorded
// (stale-stack fidelity, private/re/port_log.md 2026-12-02). None of them
// calls anything (8220DD28's two callees are pure leaves, inlined). Names
// are guesses ("name unconfirmed").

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

// hash_table_insert(r3 table, r4 key, r5 key, r6 u16, r7 word) -> r3 0
// when the s16 count at +0x8400 is 4096 or more; else 1 after: bucket =
// s16((r4 x 3307 + r5 x 3) & u16 mask +0x8402), entry = count; +0x8400 =
// count + 1, the bucket's u16 head (+2 x bucket) = entry, entry's +1028 +
// 8 x entry = r6 (u16), +1030 = the old head, word +1024 + 8 x entry = r7.
// Saves r30 / r31 in its red zone (recorded) (name unconfirmed).
H3_REPLACE_STORES(820B0C90, hash_table_insert, {
    constexpr uint32_t kCount = 0x8400;  // addis 1 - 31744
    constexpr uint32_t kMask = 0x8402;   // lis 0 | 33794
    uint32_t table = ctx.r3.u32;
    stores.Store64(ctx.r1.u32 - 16, ctx.r30.u64);
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    int32_t count = int16_t(objects::Load16(table + kCount));
    if (count >= 4096)
        return 0;
    uint32_t hash = ctx.r4.u32 * 3307 + ctx.r5.u32 * 3;
    uint32_t bucket = uint32_t(int32_t(int16_t(uint16_t(hash & objects::Load16(table + kMask))))) * 2;
    uint16_t head = objects::Load16(table + bucket);
    uint32_t entry = uint32_t(count) * 8 + table;
    stores.Store16(table + kCount, uint16_t(count + 1));
    stores.Store16(table + bucket, uint16_t(count));
    stores.Store16(entry + 1028, uint16_t(ctx.r6.u32));
    stores.Store32(table + (uint32_t(count) + 128) * 8, ctx.r7.u32);
    stores.Store16(entry + 1030, head);
    return 1;
})

// bit_vector_4096_or(r3 a, r4 b, r5 out) -> r3: out word i = a word i |
// b word i for 128 words, in the listing's order (groups of 8, highest
// first); r3 = the last a word read (a + 480) (name unconfirmed).
H3_REPLACE_STORES(820D5B10, bit_vector_4096_or, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    StoreOverlay memory(stores);
    uint32_t last = 0;
    for (uint32_t group = 0; group < 16; group++)
    {
        uint32_t at = group * 32;
        for (int32_t i = 7; i >= 0; i--)
        {
            uint32_t offset = at + uint32_t(i) * 4;
            uint32_t aw = memory.Load32(a + offset);
            uint32_t bw = memory.Load32(b + offset);
            memory.Store32(out + offset, aw | bw);
            if (i == 0)
                last = aw;
        }
    }
    return last;
})

// real_matrix3x3_transpose(r3 in, r4 out) -> r3 = r4: in place (in == out)
// the three off-diagonal pairs are swapped; else out = the transpose,
// element by element in the listing's order. Reals move through float
// registers (FloatRegisterBits) (name unconfirmed).
H3_REPLACE_STORES(820F2FC0, real_matrix3x3_transpose, {
    uint32_t in = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    auto move = [&](uint32_t to, uint32_t bits) { memory.Store32(to, objects::FloatRegisterBits(bits)); };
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
    const uint32_t order[9] = { 0, 3, 6, 1, 4, 7, 2, 5, 8 };  // out element i = in element order[i]
    for (uint32_t i = 0; i < 9; i++)
        move(out + 4 * i, memory.Load32(in + 4 * order[i]));
    return out;
})

// bit_set_cursor_next(r3 cursor) -> r3 1 when it lands on a set bit, else
// 0. The cursor: +0..+60 16 bit-array pointers, +64..+124 their s32 bit
// counts, +128 s32 row, +132 s32 bit. Steps the bit (+132 += 1), moving
// to the next row (bit 0) while the bit is past the row's count, until a
// row is exhausted (row 16) or the bit is set (row < 16, bit < count,
// count > 0, the bit set in the row's words). Every step is stored. Its
// frame (LR, r30 / r31 at -24 / -16, back chain at -112) is recorded
// (name unconfirmed).
H3_REPLACE_STORES(8220DD28, bit_set_cursor_next, {
    constexpr uint32_t kRow = 128;
    constexpr uint32_t kBit = 132;
    constexpr uint32_t kCounts = 64;
    constexpr int32_t kRows = 16;
    constexpr uint32_t kMaxSteps = 1u << 22;
    uint32_t cursor = ctx.r3.u32;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 24, ctx.r30.u64);
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store32(ctx.r1.u32 - 112, ctx.r1.u32);
    StoreOverlay memory(stores);
    auto row = [&] { return int32_t(memory.Load32(cursor + kRow)); };
    auto bit = [&] { return int32_t(memory.Load32(cursor + kBit)); };
    auto count = [&](int32_t r) { return int32_t(memory.Load32(cursor + kCounts + uint32_t(r) * 4)); };
    // 8220DDF8: the bit is inside the row.
    auto inside = [&] { return row() < kRows && bit() < count(row()); };
    // 8220DE30: ... and set.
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
        if (steps > kMaxSteps)
            return std::nullopt;
        memory.Store32(cursor + kBit, uint32_t(bit() + 1));
        if (row() >= kRows)
            return isSet();
        while (!inside())
        {
            memory.Store32(cursor + kBit, 0);
            memory.Store32(cursor + kRow, uint32_t(row() + 1));
            if (!(row() < kRows))
                break;
        }
        if (!inside())
            return isSet();
        if (isSet())
            return isSet();  // the original calls 8220DE30 again
    }
})
