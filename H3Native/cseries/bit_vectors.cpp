// Sets of bits: finding the ones that are on, and counting them (docs/ROADMAP.md 6.2).
//
// The game often keeps a set of yes/no answers as single bits of a number. The searches here work on sets of 16
// that are part of a larger structure. H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    constexpr int32_t kBitCount = 16;

    // The first set bit at or after start in the 16-bit vector at word baseWord of owner, -1 for none. A start far
    // below 0 (the originals would walk ~2^31 bits) makes the original run.
    std::optional<uint32_t> FirstSetBit(uint32_t owner, uint32_t baseWord, int32_t start)
    {
        // A start this far below 0 can't be real: let the original function handle it
        if (start < -0x10000)
            return std::nullopt;
        // Try each bit in turn, from `start` on
        for (int32_t i = start; i < kBitCount; i++)
        {
            // Bits are kept 32 to a word. i >> 5 (divided by 32) is which word the bit is in, and << 2 (times 4) turns
            // that into bytes
            uint32_t word = objects::Load32(owner + ((uint32_t(i >> 5) + baseWord) << 2));
            // i & 31 is the bit's place inside its word. Move it to the bottom and look at it alone
            if ((word >> (uint32_t(i) & 31)) & 1)
                return uint32_t(i);
        }
        // None of them was on: -1
        return 0xFFFFFFFFu;
    }
}

// Finds the first bit that is on in a set of 16 bits.
//   In:  r3 owner {+36 the set}
//   Out: r3 = the bit's number, or -1 when all are off
// (name unconfirmed)
H3_REPLACE_INT(823C9F90, bit_vector16_first_set, {
    // The set is at word 9 (9 * 4 = +36). Start at bit 0
    return FirstSetBit(ctx.r3.u32, 9, 0);
})

// Finds the next bit that is on in a set of 16 bits. Used after bit_vector16_first_set, to go through them all.
//   In:  r3 owner {+36 the set}; r4 the bit found last
//   Out: r3 = the bit's number, or -1 when there are no more
// (name unconfirmed)
H3_REPLACE_INT(823C9FE0, bit_vector16_next_set, {
    // Start one past the bit found last
    return FirstSetBit(ctx.r3.u32, 9, int32_t(ctx.r4.u32 + 1));
})

// The same as bit_vector16_first_set, for a set at +4524.
// (name unconfirmed)
H3_REPLACE_INT(823CAC90, bit_vector16_first_set_4524, {
    // The set is at word 1131 (1131 * 4 = +4524). Start at bit 0
    return FirstSetBit(ctx.r3.u32, 1131, 0);
})

// The same as bit_vector16_next_set, for a set at +4524.
// (name unconfirmed)
H3_REPLACE_INT(823CACE0, bit_vector16_next_set_4524, {
    // Start one past the bit found last
    return FirstSetBit(ctx.r3.u32, 1131, int32_t(ctx.r4.u32 + 1));
})

// Counts how many bits of a number are on.
//   In:  r3 the number
//   Out: r3 = the count, 0 to 32
// (name unconfirmed)
H3_REPLACE_INT(821B6FA8, bit_count, {
    // The original adds the bits up in pairs, then fours, eights and so on. The compiler has this built in
    return uint32_t(__builtin_popcount(ctx.r3.u32));
})
