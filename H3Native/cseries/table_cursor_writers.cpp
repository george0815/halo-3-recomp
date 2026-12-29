// Two table helpers: finding everything stored under a key, and turning a list of numbers into bits
// (docs/ROADMAP.md 6.2).
//
// They also write what the original leaves on the stack. The game sometimes reads old stack contents by mistake,
// so even that has to be the same.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    constexpr uint32_t kDataOffset = 68;     // data array: the elements
    constexpr uint32_t kElementSize = 36;    // data array: the element size
}

// Starts a walk over everything stored under a key.
//   In:  r3 table {+0 data array, +8 the first handle for each key}; r5 the key (16 bits)
//   Out: r3 = the first element's +4 word, or NONE; r7 the address of its value (+12); r4 the next handle
// (name unconfirmed)
H3_REPLACE_INT(8209C4F0, hashed_lookup_first, {
    const uint32_t table = ctx.r3.u32, cursor = ctx.r4.u32, value = ctx.r7.u32;
    // The original puts the key on the stack and reads it back as two bytes. That keeps its sign
    Store16(ctx.r1.u32 + 38, uint16_t(ctx.r5.u32));
    const uint32_t words = Load32(table + 8);
    const uint32_t array = Load32(table + 0);
    const int32_t high = int8_t(Load8(ctx.r1.u32 + 38));
    const uint32_t low = Load8(ctx.r1.u32 + 39);
    // Put the key together again, times 4 because every handle in the table is 4 bytes
    const uint32_t bucket = (((uint32_t(high) << 8) & 0xFFFFFF00) + low) << 2;
    // The first handle for this key. The caller gets it even when there is none
    const uint32_t handle = Load32(bucket + words);
    Store32(cursor, handle);
    if (handle == 0xFFFFFFFF)
        return 0xFFFFFFFF;
    const uint32_t size = Load32(array + kElementSize);
    const uint32_t data = Load32(array + kDataOffset);
    // The low 16 bits of the handle are the element's place in the data array
    const uint32_t element = uint32_t(int32_t(handle & 0xFFFF) * int32_t(size)) + data;
    // Hand out where its value is, its first word, and the handle of the next element with this key
    Store32(value, element + 12);
    const uint32_t next = Load32(element + 8);
    const uint32_t result = Load32(element + 4);
    Store32(cursor, next);
    return result;
})

// Turns on one bit for each number in an entry's list.
//   In:  r3 table {+4 all the lists, +12 the entries}; r4 which entry {+2 how many, +4 where its list starts}; r5 the
//        address of the bits, in its upper half
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(82140D00, bit_vector_mark_entry_indices, {
    const uint32_t table = ctx.r3.u32;
    // Entries are 8 bytes (<< 3 is times 8)
    const uint32_t entry = Load32(table + 12) + ((ctx.r4.u32 << 3) & 0x7FFF8);
    // The original puts r5 on the stack and reads its upper half back
    Store64(ctx.r1.u32 + 32, ctx.r5.u64);
    uint32_t count = Load16(entry + 2);
    // Where the entry's list starts (<< 2 is times 4, the size of each number)
    uint32_t offset = (Load32(entry + 4) << 2) & 0xFFFFFFFC;
    if (count == 0)
        return table;
    const uint32_t bits = uint32_t(ctx.r5.u64 >> 32);
    for (; count != 0; count--, offset += 4)
    {
        // Only the low 16 bits of each number say which bit to turn on
        const uint32_t index = Load32(Load32(table + 4) + offset) & 0xFFFF;
        // Bits are kept 32 to a word: index >> 5 is the word, index & 31 the bit in it
        const uint32_t word = ((index >> 5) << 2) + bits;
        Store32(word, Load32(word) | (1u << (index & 31)));
    }
    return table;
})
