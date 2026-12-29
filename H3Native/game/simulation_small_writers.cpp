// Three small functions: a counter for blinking, one that adds up sizes, and one that copies a text.
//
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

    constexpr uint32_t kStringCharacters = 48;  // 82244198: u16 [48], the last forced to 0
}

// Counts on, and switches two flags on and off as it goes, for things that blink or change places regularly.
//   In:  r3 owner {+317 the flags, +318 0 or 1, +319 counter}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82103740, phase_counter_advance, {
    const uint32_t owner = ctx.r3.u32;
    const uint8_t counter = uint8_t(Load8(owner + 319) + 1);
    Store8(owner + 319, counter);
    // At 4 and 12 the first flag changes (^ switches a bit over)
    if (((uint32_t(counter) - 4) & 7) == 0)
        Store8(owner + 317, uint8_t(Load8(owner + 317) ^ 1));
    // At 8 and 16 the second one
    if ((Load8(owner + 319) & 7) == 0)
        Store8(owner + 317, uint8_t(Load8(owner + 317) ^ 2));
    if ((Load8(owner + 319) & 15) != 0)
        return owner;
    // At 16 begin again, and 1 becomes 0 or 0 becomes 1
    const uint8_t phase = Load8(owner + 318);
    Store8(owner + 319, 0);
    Store8(owner + 318, uint8_t(1 - phase));
    return owner;
})

// Adds the sizes of something to a sum, and keeps the largest one.
//   In:  r3 sum {+8 largest, +12, +16, +20}; r4 owner {+40 a record that counts too}; r5 what to add (4 words)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82105FF8, extent_merge, {
    const uint32_t extent = ctx.r3.u32, owner = ctx.r4.u32, source = ctx.r5.u32;
    // Nobody counts
    if (Load32(owner + 40) == 0)
        return extent;
    // The largest of three
    int32_t value = int32_t(Load32(source + 0));
    const int32_t current = int32_t(Load32(extent + 8));
    if (current > value)
        value = current;
    Store32(extent + 8, uint32_t(value));
    // The smallest of the two is kept: together with the step above this holds the value inside the range
    int32_t second = int32_t(Load32(source + 4));
    if (value > second)
        second = value;
    Store32(extent + 8, uint32_t(second));
    // The other three numbers only grow by what the source adds
    const uint32_t add = Load32(source + 4);
    const uint32_t a = Load32(extent + 12), b = Load32(extent + 16), c = Load32(extent + 20);
    Store32(extent + 12, a + add);
    Store32(extent + 16, Load32(source + 8) + b);
    Store32(extent + 20, c + Load32(source + 12));
    // The owner's own record has the same three sums, in 16 bits
    const uint32_t record = Load32(owner + 40);
    const uint32_t dz = Load32(source + 12), dx = Load32(source + 4), dy = Load32(source + 8);
    const uint32_t z = Load16(record + 24) + dz;
    const uint32_t x = Load16(record + 20) + dx;
    const uint32_t y = Load16(record + 22) + dy;
    Store16(record + 24, uint16_t(z));
    Store16(record + 20, uint16_t(x));
    Store16(record + 22, uint16_t(y));
    // And its first sum can be the largest too
    const uint32_t low = Load16(Load32(owner + 40) + 20);
    int32_t merged = int32_t(Load32(extent + 8));
    if (!(merged > int32_t(low)))
        merged = int32_t(low);
    Store32(extent + 8, uint32_t(merged));
    return extent;
})

// Copies a text of at most 47 characters (16 bits each).
//   In:  r3 where to; r4 text
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82244198, wide_string_copy_48, {
    const uint32_t out = ctx.r3.u32, string = ctx.r4.u32;
    for (uint32_t i = 0; i < kStringCharacters; i++)
    {
        const uint16_t character = Load16(string + 2 * i);
        Store16(out + 2 * i, character);
        // 0 is the text's end
        if (character == 0)
            break;
    }
    // The last place is always 0, so that even a text that is too long has an end
    Store16(out + 2 * (kStringCharacters - 1), 0);
    return out;
})
