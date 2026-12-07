// Small cseries-style helpers that store (docs/ROADMAP.md 6.2 cseries,
// picked up with the 6.4 simulation batches): a range list offset
// mapper, a one-word bit iterator and a real-bits-to-int truncation that
// goes through the stack, decompiled as H3_REPLACE_STORES (replace.h).
// Every store is recorded, the stack ones included (stale-stack fidelity,
// private/re/port_log.md 2026-12-02). None of them calls anything. Names
// are guesses ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;
    using objects::Load32;

    // Most words 820D5E80 walks before the original runs instead (a stale
    // negative index).
    constexpr uint32_t kMaxWords = 4096;
}

// range_list_map_offset(r3 owner, r4 list index, r5 offset, r7 out) ->
// bool: list r4 of the owner (+4: 16-byte lists, +4 s32 count, +8
// 8-byte ranges {start, length}); for the first range holding r5
// (unsigned: start <= r5 < start + length) *r7 = r5 - start + the lengths
// of the ranges before it, true; false when r5 is below a range's start
// before one holds it, or none does (name unconfirmed).
H3_REPLACE_STORES(8221BC58, range_list_map_offset, {
    uint32_t list = Load32(ctx.r3.u32 + 4) + ctx.r4.u32 * 16;
    uint32_t offset = ctx.r5.u32;
    int32_t count = int32_t(Load32(list + 4));
    if (count <= 0)
        return 0u;
    uint32_t range = Load32(list + 8);
    uint32_t before = 0;
    for (int32_t i = 0; i < count; i++, range += 8)
    {
        uint32_t start = Load32(range);
        if (offset < start)
            return 0u;
        uint32_t length = Load32(range + 4);
        if (offset - start < length)
        {
            stores.Store32(ctx.r7.u32, before - start + offset);
            return 1u;
        }
        before += length;
    }
    return 0u;
})

// bit_iterator_next(r3 iterator) -> the lowest set bit of the current
// word, cleared, or -1: the iterator is +0 s32 word index and its words
// from +4; only index 0 is walked (index >= 1: -1 at once; an empty word
// moves the index on) (name unconfirmed).
H3_REPLACE_STORES(820D5E80, bit_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    StoreOverlay memory(stores);
    if (int32_t(memory.Load32(iterator)) >= 1)
        return 0xFFFFFFFFu;
    for (uint32_t words = 0;; words++)
    {
        if (words > kMaxWords)
            return std::nullopt;
        int32_t index = int32_t(memory.Load32(iterator));
        uint32_t at = iterator + uint32_t(index + 1) * 4;
        uint32_t word = memory.Load32(at);
        uint32_t lowest = word & (0u - word);
        if (lowest != 0)
        {
            uint32_t bit = 31 - uint32_t(__builtin_clz(lowest));
            memory.Store32(at, word & ~(1u << bit));
            return bit;
        }
        memory.Store32(iterator, uint32_t(index + 1));
        if (!(index + 1 < 1))
            return 0xFFFFFFFFu;
    }
})

// real_bits_truncate_to_int(r3 real bits) -> r3: the real truncated
// toward zero (fctiwz: INT_MAX above the range, INT_MIN below it and for
// NaN). The bits go through the caller's parameter area (stw r3,20(r1))
// and the result through the red zone (stfiwx -16(r1)): both recorded
// (name unconfirmed).
H3_REPLACE_STORES(8224DF50, real_bits_truncate_to_int, {
    uint32_t bits = ctx.r3.u32;
    stores.Store32(ctx.r1.u32 + 20, bits);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    uint32_t result = uint32_t(objects::TruncateToInt32(double(value)));
    stores.Store32(ctx.r1.u32 - 16, result);
    return result;
})
