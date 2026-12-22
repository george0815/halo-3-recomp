// Two table helpers: finding everything stored under a key, and turning a list of numbers into bits
// (docs/ROADMAP.md 6.2).
//
// They also write what the original leaves on the stack. The game sometimes reads old stack contents by mistake,
// so even that has to be the same.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kDataOffset = 68;     // data array: the elements
    constexpr uint32_t kElementSize = 36;    // data array: the element size
}

// Starts a walk over everything stored under a key.
//   In:  r3 table {+0 data array, +8 the first handle for each key}; r5 the key (16 bits)
//   Out: r3 = the first element's +4 word, or NONE; r7 the address of its value (+12); r4 the next handle
// (name unconfirmed)
H3_REPLACE_STORES(8209C4F0, hashed_lookup_first, {
    uint32_t table = ctx.r3.u32, cursor = ctx.r4.u32, value = ctx.r7.u32;
    StoreOverlay memory(stores);
    // The original puts the key on the stack and reads it back as two bytes. That keeps its sign
    memory.Store16(ctx.r1.u32 + 38, uint16_t(ctx.r5.u32));
    uint32_t words = memory.Load32(table + 8);
    uint32_t array = memory.Load32(table + 0);
    int32_t high = int8_t(memory.Load8(ctx.r1.u32 + 38));
    uint32_t low = memory.Load8(ctx.r1.u32 + 39);
    // Put the key together again, times 4 because every handle in the table is 4 bytes
    uint32_t bucket = (((uint32_t(high) << 8) & 0xFFFFFF00) + low) << 2;
    // The first handle for this key. The caller gets it even when there is none
    uint32_t handle = memory.Load32(bucket + words);
    memory.Store32(cursor, handle);
    if (handle == 0xFFFFFFFF)
        return 0xFFFFFFFF;
    uint32_t size = memory.Load32(array + kElementSize);
    uint32_t data = memory.Load32(array + kDataOffset);
    // The low 16 bits of the handle are the element's place in the data array
    uint32_t element = uint32_t(int32_t(handle & 0xFFFF) * int32_t(size)) + data;
    // Hand out where its value is, its first word, and the handle of the next element with this key
    memory.Store32(value, element + 12);
    uint32_t next = memory.Load32(element + 8);
    uint32_t result = memory.Load32(element + 4);
    memory.Store32(cursor, next);
    return result;
})

// Turns on one bit for each number in an entry's list.
//   In:  r3 table {+4 all the lists, +12 the entries}; r4 which entry {+2 how many, +4 where its list starts}; r5 the
//        address of the bits, in its upper half
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(82140D00, bit_vector_mark_entry_indices, {
    uint32_t table = ctx.r3.u32;
    StoreOverlay memory(stores);
    // Entries are 8 bytes (<< 3 is times 8)
    uint32_t entry = memory.Load32(table + 12) + ((ctx.r4.u32 << 3) & 0x7FFF8);
    // The original puts r5 on the stack and reads its upper half back; the check compares that
    stores.Store64(ctx.r1.u32 + 32, ctx.r5.u64);
    uint32_t count = memory.Load16(entry + 2);
    // Where the entry's list starts (<< 2 is times 4, the size of each number)
    uint32_t offset = (memory.Load32(entry + 4) << 2) & 0xFFFFFFFC;
    if (count == 0)
        return table;
    uint32_t bits = uint32_t(ctx.r5.u64 >> 32);
    for (; count != 0; count--, offset += 4)
    {
        // Only the low 16 bits of each number say which bit to turn on
        uint32_t index = memory.Load32(memory.Load32(table + 4) + offset) & 0xFFFF;
        // Bits are kept 32 to a word: index >> 5 is the word, index & 31 the bit in it
        uint32_t word = ((index >> 5) << 2) + bits;
        memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
    }
    return table;
})
