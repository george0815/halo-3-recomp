// Small records of the engine, and a few lookups in tables. For most it isn't known what they belong to.
//
// Two kinds of records are used here:
//   - a latched value: +0 a 16-bit number, +2 a byte or +4 a float, +3 flag 1 "not set", +8 and +9 two numbers that
//     have to be the same
//   - a state of an animation (44 bytes) and its neighbor (36 bytes): they are filled with their start values
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>
#include <cstring>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS8;

    // Whether a value can be read: it was set, and by the one who may do so. (A flag at +3 says "not set"; +8 and +9
    // say who)
    bool LatchedValueReadable(uint32_t record)
    {
        // The value isn't set
        if ((Load8(record + 3) & 1) != 0)
            return false;
        // -1 stands for "always"
        int8_t current = LoadS8(record + 9);
        return current == -1 || current == LoadS8(record + 8);
    }
}

// Gives a latched value as a byte.
//   In:  r3 record
//   Out: r3 = the byte at +2, or 0 when it can't be read now
// (name unconfirmed)
H3_REPLACE_INT(82089438, latched_value_get_byte, {
    const uint32_t record = ctx.r3.u32;
    return LatchedValueReadable(record) ? uint32_t(Load8(record + 2)) : 0u;
})

// Gives a latched value as a 16-bit number.
//   In:  r3 record
//   Out: r3 = the number at +0, or 0 when it can't be read now
// (name unconfirmed)
H3_REPLACE_INT(82089490, latched_value_get_word, {
    const uint32_t record = ctx.r3.u32;
    return LatchedValueReadable(record) ? uint32_t(Load16(record + 0)) : 0u;
})

// Gives a latched value as a float.
//   In:  r3 record
//   Out: f1 = the float at +4, or 0 when it can't be read now
// (name unconfirmed)
H3_REPLACE_FLOAT(82211CF8, latched_value_get_real, {
    const uint32_t record = ctx.r3.u32;
    // Read it the way a float register does: a few special NaN values change
    uint32_t bits = FloatRegisterBits(Load32(LatchedValueReadable(record) ? record + 4 : kZero));
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
})

// Fills a record of 36 bytes with its start values: 226 (names::kCurrent) means "what the character has or does just now".
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DC250, record36_initialize, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t zero = FloatRegisterBits(Load32(kZero));
    // In the original's order
    Store32(record + 32, 29);
    Store8(record + 8, 0);
    Store32(record + 0, 226);
    Store32(record + 4, 12);
    Store8(record + 9, 0);
    Store32(record + 28, 0);
    // Two entries with a value of 0 and no owner
    for (uint32_t i = 0; i < 2; i++)
    {
        Store32(record + 20 + i * 4, zero);
        Store32(record + 12 + i * 4, 0xFFFFFFFFu);
    }
    return record;
})

// Looks up an element in a table with rows and columns, where rows can be shorter than others and places empty.
//   In:  r3 table {+4 how many rows, +8 rows, +24 elements}; r4 column; r5 row
//   Out: r3 = the element (80 bytes each), or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82447C70, table2d_get_element, {
    const uint32_t table = ctx.r3.u32;
    const int32_t column = ctx.r4.s32, row = ctx.r5.s32;
    // No such row
    if (!(row < int32_t(Load32(table + 4))))
        return 0;
    // A row has 12 bytes: how many columns it has, and where they are
    const uint32_t rowAddress = uint32_t(row) * 12 + Load32(table + 8);
    if (!(column < int32_t(Load32(rowAddress + 0))))
        return 0;
    // A place has two bytes: which element, and whether there is one
    const uint32_t entry = Load32(rowAddress + 4) + uint32_t(column) * 2;
    if (Load8(entry + 1) == 0)
        return 0;
    return uint32_t(Load8(entry + 0)) * 80 + Load32(table + 24);
})

// Whether a sound that is read from the disc has to wait. Used by sound_stream_may_start.
//   In:  r3 record {+8 held back, +16 source with flags at +2}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82087C20, record_flags_predicate, {
    const uint32_t record = ctx.r3.u32;
    const uint8_t enabled = Load8(record + 8);
    const uint8_t flags = Load8(Load32(record + 16) + 2);
    // Held back: either flag will do (6 is 2 and 4 together)
    if (enabled != 0)
        return (flags & 6) != 0 ? 1u : 0u;
    // Otherwise flag 4 without flag 2
    return (flags & 2) == 0 && (flags & 4) != 0 ? 1u : 0u;
})

// Gives how many pixels a texture format stores together: some formats pack blocks of 4 x 4 pixels into one unit.
//   In:  r3 the GPU's number of the format; r4 and r5 where to put width and height of a block
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82086FF0, format_get_element_sizes, {
    const uint32_t format = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    uint32_t a, b;
    // Two pixels in one unit
    if (format == 11 || format == 12 || format == 40)
        a = 2, b = 1;
    // Four pixels in a row
    else if (format == 39 || format == 44)
        a = 4, b = 1;
    // The compressed formats (DXT and similar): blocks of 4 x 4
    else if ((format >= 18 && format <= 20) || format == 49 || (format >= 51 && format <= 53) || (format >= 58 && format <= 61))
        a = 4, b = 4;
    else
        a = 1, b = 1;
    Store32(first, a);
    Store32(second, b);
    return format;
})

// Gives the second word of a record.
//   In:  r3 record
//   Out: r3 = the word at +4
// (name unconfirmed)
H3_REPLACE_INT(82086CE0, record_get_word_4, {
    return Load32(ctx.r3.u32 + 4);
})

namespace
{
    // record44_initialize's stores (sub_820DC7D8), in the original's order.
    void Record44Initialize(uint32_t record)
    {
        uint32_t zero = FloatRegisterBits(Load32(kZero));
        uint32_t one = FloatRegisterBits(Load32(kOne));
        // "None" in every link, and 0 in every counter
        Store32(record + 0, 0xFFFFFFFFu);
        Store32(record + 4, 0xFFFFFFFFu);
        Store16(record + 8, 0xFFFF);
        Store16(record + 10, 0xFFFF);
        Store16(record + 12, 0);
        Store8(record + 14, 0);
        Store32(record + 20, zero);
        Store32(record + 24, one);
        Store32(record + 16, 0);
        // The record has two pairs, both empty
        for (uint32_t i = 0; i < 2; i++)
        {
            uint32_t pair = record + 28 + i * 4;
            Store16(pair + 0, 0xFFFF);
            Store16(pair + 2, 0xFFFF);
            Store32(pair + 8, zero);
        }
    }
}

// Fills an animation's state (44 bytes) with its start values: no animation, speed 1, and two empty pairs.
// See Record44Initialize above.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DC7D8, record44_initialize, {
    const uint32_t record = ctx.r3.u32;
    Record44Initialize(record);
    return record;
})

// ---------------------------------------------------------------------------

// Empties an animation's state (44 bytes). The original first empties some fields and then all of them.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DCD10, record44_reset, {
    const uint32_t record = ctx.r3.u32;
    // "None" in every link, and 0 in every counter. Some are written two times, just like the original does it
    Store16(record + 8, 0xFFFF);
    Store16(record + 10, 0xFFFF);
    Store16(record + 12, 0);
    Store32(record + 0, 0xFFFFFFFFu);
    Store32(record + 4, 0xFFFFFFFFu);
    Store16(record + 8, 0xFFFF);
    Store16(record + 10, 0xFFFF);
    Store16(record + 12, 0);
    Store8(record + 14, 0);
    Store32(record + 16, 0);
    // Four more links, 2 bytes each
    for (uint32_t offset = 28; offset <= 34; offset += 2)
        Store16(record + offset, 0xFFFF);
    // Now everything, once more
    Record44Initialize(record);
    return record;
})
