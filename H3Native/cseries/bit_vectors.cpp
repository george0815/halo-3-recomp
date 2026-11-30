// Bit vectors and bit counting (docs/ROADMAP.md 6.2, cseries: bit
// vectors), decompiled as H3_REPLACE_INT (replace.h). The searches walk a
// 16-bit vector embedded in a structure (word (i >> 5) + base, bit i & 31,
// as the originals index it). Names are guesses ("name unconfirmed").

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    constexpr int32_t kBitCount = 16;

    // The first set bit at or after start in the 16-bit vector at word
    // baseWord of owner, -1 for none. A start far below 0 (the originals
    // would walk ~2^31 bits) makes the original run.
    std::optional<uint32_t> FirstSetBit(uint32_t owner, uint32_t baseWord, int32_t start)
    {
        if (start < -0x10000)
            return std::nullopt;
        for (int32_t i = start; i < kBitCount; i++)
        {
            uint32_t word = objects::Load32(owner + ((uint32_t(i >> 5) + baseWord) << 2));
            if ((word >> (uint32_t(i) & 31)) & 1)
                return uint32_t(i);
        }
        return 0xFFFFFFFFu;
    }
}

// bit_vector16_first_set(r3 owner) -> the first set bit of the 16-bit
// vector at owner +36, -1 for none (name unconfirmed).
H3_REPLACE_INT(823C9F90, bit_vector16_first_set, {
    return FirstSetBit(ctx.r3.u32, 9, 0);
})

// bit_vector16_next_set(r3 owner, r4 bit) -> the next set bit after r4 of
// the vector at owner +36, -1 for none (name unconfirmed).
H3_REPLACE_INT(823C9FE0, bit_vector16_next_set, {
    return FirstSetBit(ctx.r3.u32, 9, int32_t(ctx.r4.u32 + 1));
})

// bit_vector16_first_set_4524(r3 owner) -> the first set bit of the
// 16-bit vector at owner +4524 (word 1131), -1 for none (name
// unconfirmed).
H3_REPLACE_INT(823CAC90, bit_vector16_first_set_4524, {
    return FirstSetBit(ctx.r3.u32, 1131, 0);
})

// bit_vector16_next_set_4524(r3 owner, r4 bit) -> the next set bit after
// r4 of the vector at owner +4524, -1 for none (name unconfirmed).
H3_REPLACE_INT(823CACE0, bit_vector16_next_set_4524, {
    return FirstSetBit(ctx.r3.u32, 1131, int32_t(ctx.r4.u32 + 1));
})

// bit_count(r3 value) -> the number of set bits in its low 32 bits (the
// SWAR popcount: pairs, nibbles, bytes, halves) (name unconfirmed).
H3_REPLACE_INT(821B6FA8, bit_count, {
    return uint32_t(__builtin_popcount(ctx.r3.u32));
})
