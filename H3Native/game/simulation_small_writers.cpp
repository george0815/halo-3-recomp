// Three small functions: a counter for blinking, one that adds up sizes, and one that copies a text.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kStringCharacters = 48;  // 82244198: u16 [48], the last forced to 0
}

// Counts on, and switches two flags on and off as it goes, for things that blink or change places regularly.
//   In:  r3 owner {+317 the flags, +318 0 or 1, +319 counter}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82103740, phase_counter_advance, {
    uint32_t owner = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint8_t counter = uint8_t(memory.Load8(owner + 319) + 1);
    memory.Store8(owner + 319, counter);
    // At 4 and 12 the first flag changes (^ switches a bit over)
    if (((uint32_t(counter) - 4) & 7) == 0)
        memory.Store8(owner + 317, uint8_t(memory.Load8(owner + 317) ^ 1));
    // At 8 and 16 the second one
    if ((memory.Load8(owner + 319) & 7) == 0)
        memory.Store8(owner + 317, uint8_t(memory.Load8(owner + 317) ^ 2));
    if ((memory.Load8(owner + 319) & 15) != 0)
        return owner;
    // At 16 begin again, and 1 becomes 0 or 0 becomes 1
    uint8_t phase = memory.Load8(owner + 318);
    memory.Store8(owner + 319, 0);
    memory.Store8(owner + 318, uint8_t(1 - phase));
    return owner;
})

// Adds the sizes of something to a sum, and keeps the largest one.
//   In:  r3 sum {+8 largest, +12, +16, +20}; r4 owner {+40 a record that counts too}; r5 what to add (4 words)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82105FF8, extent_merge, {
    uint32_t extent = ctx.r3.u32, owner = ctx.r4.u32, source = ctx.r5.u32;
    StoreOverlay memory(stores);
    // Nobody counts
    if (memory.Load32(owner + 40) == 0)
        return extent;
    // The largest of three
    int32_t value = int32_t(memory.Load32(source + 0));
    int32_t current = int32_t(memory.Load32(extent + 8));
    if (current > value)
        value = current;
    memory.Store32(extent + 8, uint32_t(value));
    // The smallest of the two is kept: together with the step above this holds the value inside the range
    int32_t second = int32_t(memory.Load32(source + 4));
    if (value > second)
        second = value;
    memory.Store32(extent + 8, uint32_t(second));
    // The other three numbers only grow by what the source adds
    uint32_t add = memory.Load32(source + 4);
    uint32_t a = memory.Load32(extent + 12), b = memory.Load32(extent + 16), c = memory.Load32(extent + 20);
    memory.Store32(extent + 12, a + add);
    memory.Store32(extent + 16, memory.Load32(source + 8) + b);
    memory.Store32(extent + 20, c + memory.Load32(source + 12));
    // The owner's own record has the same three sums, in 16 bits
    uint32_t record = memory.Load32(owner + 40);
    uint32_t dz = memory.Load32(source + 12), dx = memory.Load32(source + 4), dy = memory.Load32(source + 8);
    uint32_t z = memory.Load16(record + 24) + dz;
    uint32_t x = memory.Load16(record + 20) + dx;
    uint32_t y = memory.Load16(record + 22) + dy;
    memory.Store16(record + 24, uint16_t(z));
    memory.Store16(record + 20, uint16_t(x));
    memory.Store16(record + 22, uint16_t(y));
    // And its first sum can be the largest too
    uint32_t low = memory.Load16(memory.Load32(owner + 40) + 20);
    int32_t merged = int32_t(memory.Load32(extent + 8));
    if (!(merged > int32_t(low)))
        merged = int32_t(low);
    memory.Store32(extent + 8, uint32_t(merged));
    return extent;
})

// Copies a text of at most 47 characters (16 bits each).
//   In:  r3 where to; r4 text
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82244198, wide_string_copy_48, {
    uint32_t out = ctx.r3.u32, string = ctx.r4.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < kStringCharacters; i++)
    {
        uint16_t character = memory.Load16(string + 2 * i);
        memory.Store16(out + 2 * i, character);
        // 0 is the text's end
        if (character == 0)
            break;
    }
    // The last place is always 0, so that even a text that is too long has an end
    memory.Store16(out + 2 * (kStringCharacters - 1), 0);
    return out;
})
