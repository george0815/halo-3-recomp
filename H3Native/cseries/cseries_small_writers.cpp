// Three small helpers: positions in a list of pieces, bits of a set one by one, and float to whole number
// (docs/ROADMAP.md 6.2 and 6.4).
//
// They also write what the original leaves on the stack. The game sometimes reads old stack contents by mistake,
// so even that has to be the same.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    // More words than this can't be right: then the original function handles it
    constexpr uint32_t kMaxWords = 4096;
}

// Turns a position in something large into a position in a smaller copy that only has some of its pieces.
//   In:  r3 owner {+4 lists of 16 bytes}; r4 which list {+4 how many pieces, +8 the pieces {start, length}}; r5 the
//        position
//   Out: r3 = 1 with the new position in *r7, or 0 when it isn't in any piece
// (name unconfirmed)
H3_REPLACE_STORES(8221BC58, range_list_map_offset, {
    // Each list is 16 bytes
    uint32_t list = Load32(ctx.r3.u32 + 4) + ctx.r4.u32 * 16;
    uint32_t offset = ctx.r5.u32;
    int32_t count = int32_t(Load32(list + 4));
    if (count <= 0)
        return 0u;
    uint32_t range = Load32(list + 8);
    // The pieces are kept one after the other, so `before` counts how much comes before the current one
    uint32_t before = 0;
    for (int32_t i = 0; i < count; i++, range += 8)
    {
        uint32_t start = Load32(range);
        // The pieces are in order: if this one starts later, the position falls in a gap
        if (offset < start)
            return 0u;
        uint32_t length = Load32(range + 4);
        // It is in this piece: the distance from its start, plus everything before it
        if (offset - start < length)
        {
            stores.Store32(ctx.r7.u32, before - start + offset);
            return 1u;
        }
        before += length;
    }
    return 0u;
})

// Takes the lowest bit that is on out of a 32-bit set.
//   In:  r3 iterator {+0 which word, +4 the word}
//   Out: r3 = the bit's number, now off, or -1 when none is left
// (name unconfirmed)
H3_REPLACE_STORES(820D5E80, bit_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    StoreOverlay memory(stores);
    // There is only one word (number 0), and it is used up
    if (int32_t(memory.Load32(iterator)) >= 1)
        return 0xFFFFFFFFu;
    for (uint32_t words = 0;; words++)
    {
        // More words than this can't be right: let the original function handle it
        if (words > kMaxWords)
            return std::nullopt;
        int32_t index = int32_t(memory.Load32(iterator));
        uint32_t at = iterator + uint32_t(index + 1) * 4;
        // The current word. `word & -word` is a trick that keeps only the lowest bit that is on
        uint32_t word = memory.Load32(at);
        uint32_t lowest = word & (0u - word);
        if (lowest != 0)
        {
            // Counting the zeros above it gives its number. Turn it off and hand it out
            uint32_t bit = 31 - uint32_t(__builtin_clz(lowest));
            memory.Store32(at, word & ~(1u << bit));
            return bit;
        }
        // Nothing left in this word: go to the next one, which is always the end
        memory.Store32(iterator, uint32_t(index + 1));
        if (!(index + 1 < 1))
            return 0xFFFFFFFFu;
    }
})

// Turns a float, given as its raw bits, into a whole number by dropping what comes after the point.
//   In:  r3 the bits
//   Out: r3 = the number; the largest or smallest there is when it doesn't fit
// (name unconfirmed)
H3_REPLACE_STORES(8224DF50, real_bits_truncate_to_int, {
    uint32_t bits = ctx.r3.u32;
    // The original puts the bits on the stack to look at them as a float; the check compares that
    stores.Store32(ctx.r1.u32 + 20, bits);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    // Drop what comes after the point
    uint32_t result = uint32_t(objects::TruncateToInt32(double(value)));
    stores.Store32(ctx.r1.u32 - 16, result);
    return result;
})
