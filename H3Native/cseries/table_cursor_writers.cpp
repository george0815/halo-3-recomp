// Table cursors and bit marks (docs/ROADMAP.md 6.2, cseries; addresses
// 8209C-82140): a hashed data-array lookup that returns the first match
// and leaves the chain's next handle, and a bit vector marked from an
// entry's index list, decompiled as H3_REPLACE_STORES (replace.h). No
// float, no calls; both originals are frameless. Stores into the caller's frame (parameter area) are
// recorded. Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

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

// hashed_lookup_first(r3 table, r4 cursor out, r5 key, r7 value out) ->
// the element's +4 word, or -1: sth r5 to the caller's frame +38
// (recorded) and its bytes read back: bucket = (s8 high << 8) + low (the
// s16 key) x 4 into the word array at +8; *cursor = the bucket's handle;
// NONE -> -1. Else element = (+0 data) +68 + (handle & 0xFFFF) x element
// size (+36); *value = element + 12, *cursor = element +8 (the next
// handle; its dcbt is a no-op) (name unconfirmed).
H3_REPLACE_STORES(8209C4F0, hashed_lookup_first, {
    uint32_t table = ctx.r3.u32, cursor = ctx.r4.u32, value = ctx.r7.u32;
    StoreOverlay memory(stores);
    memory.Store16(ctx.r1.u32 + 38, uint16_t(ctx.r5.u32));
    uint32_t words = memory.Load32(table + 8);
    uint32_t array = memory.Load32(table + 0);
    int32_t high = int8_t(memory.Load8(ctx.r1.u32 + 38));
    uint32_t low = memory.Load8(ctx.r1.u32 + 39);
    uint32_t bucket = (((uint32_t(high) << 8) & 0xFFFFFF00) + low) << 2;
    uint32_t handle = memory.Load32(bucket + words);
    memory.Store32(cursor, handle);
    if (handle == 0xFFFFFFFF)
        return 0xFFFFFFFF;
    uint32_t size = memory.Load32(array + kElementSize);
    uint32_t data = memory.Load32(array + kDataOffset);
    uint32_t element = uint32_t(int32_t(handle & 0xFFFF) * int32_t(size)) + data;
    memory.Store32(value, element + 12);
    uint32_t next = memory.Load32(element + 8);
    uint32_t result = memory.Load32(element + 4);
    memory.Store32(cursor, next);
    return result;
})

// bit_vector_mark_entry_indices(r3 table, r4 entry index, r5 bits (the
// HIGH word of the register)) -> r3 as it came: std r5 to the caller's
// frame +32 (recorded) and its first word read back as the bit vector;
// entry = +12 + ((r4 << 3) & 0x7FFF8): u16 +2 count, word +4 start; for
// each of count words from (+4) + 4 start: bit (word & 0xFFFF) set
// (name unconfirmed).
H3_REPLACE_STORES(82140D00, bit_vector_mark_entry_indices, {
    uint32_t table = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t entry = memory.Load32(table + 12) + ((ctx.r4.u32 << 3) & 0x7FFF8);
    stores.Store64(ctx.r1.u32 + 32, ctx.r5.u64);
    uint32_t count = memory.Load16(entry + 2);
    uint32_t offset = (memory.Load32(entry + 4) << 2) & 0xFFFFFFFC;
    if (count == 0)
        return table;
    uint32_t bits = uint32_t(ctx.r5.u64 >> 32);
    for (; count != 0; count--, offset += 4)
    {
        uint32_t index = memory.Load32(memory.Load32(table + 4) + offset) & 0xFFFF;
        uint32_t word = ((index >> 5) << 2) + bits;
        memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
    }
    return table;
})
