// Small records of the engine, and a few lookups in tables. For most it isn't known what they belong to.
//
// Two kinds of records are used here:
//   - a latched value: +0 a 16-bit number, +2 a byte or +4 a float, +3 flag 1 "not set", +8 and +9 two numbers that
//     have to be the same
//   - a state of an animation (44 bytes) and its neighbour (36 bytes): they are filled with their start values
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0

    // Whether a value can be read: it was set, and by the one who may do so. (A flag at +3 says "not set"; +8 and +9
    // say who)
    bool LatchedValueReadable(uint32_t record)
    {
        // The value isn't set
        if ((objects::Load8(record + 3) & 1) != 0)
            return false;
        // -1 stands for "always"
        int8_t current = objects::LoadS8(record + 9);
        return current == -1 || current == objects::LoadS8(record + 8);
    }
}

// Gives a latched value as a byte.
//   In:  r3 record
//   Out: r3 = the byte at +2, or 0 when it can't be read now
// (name unconfirmed)
H3_REPLACE_INT(82089438, latched_value_get_byte, {
    uint32_t record = ctx.r3.u32;
    return LatchedValueReadable(record) ? uint32_t(objects::Load8(record + 2)) : 0u;
})

// Gives a latched value as a 16-bit number.
//   In:  r3 record
//   Out: r3 = the number at +0, or 0 when it can't be read now
// (name unconfirmed)
H3_REPLACE_INT(82089490, latched_value_get_word, {
    uint32_t record = ctx.r3.u32;
    return LatchedValueReadable(record) ? uint32_t(objects::Load16(record + 0)) : 0u;
})

// Gives a latched value as a float.
//   In:  r3 record
//   Out: f1 = the float at +4, or 0 when it can't be read now
// (name unconfirmed)
H3_REPLACE_FLOAT(82211CF8, latched_value_get_real, {
    uint32_t record = ctx.r3.u32;
    // Read it the way a float register does: a few special NaN values change
    uint32_t bits = objects::FloatRegisterBits(objects::Load32(LatchedValueReadable(record) ? record + 4 : kRealZero));
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
})

// Fills a record of 36 bytes with its start values: 226 is "any" in the names of animations.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DC250, record36_initialize, {
    uint32_t record = ctx.r3.u32;
    // Only for the tests: say which memory may change
    if (run == Run::Check && record >= 0x10000)
        stores.Watch(record, 36);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    // In the original's order
    stores.Store32(record + 32, 29);
    stores.Store8(record + 8, 0);
    stores.Store32(record + 0, 226);
    stores.Store32(record + 4, 12);
    stores.Store8(record + 9, 0);
    stores.Store32(record + 28, 0);
    // Two entries with a value of 0 and no owner
    for (uint32_t i = 0; i < 2; i++)
    {
        stores.Store32(record + 20 + i * 4, zero);
        stores.Store32(record + 12 + i * 4, 0xFFFFFFFFu);
    }
    return record;
})

// Looks up an element in a table with rows and columns, where rows can be shorter than others and places empty.
//   In:  r3 table {+4 how many rows, +8 rows, +24 elements}; r4 column; r5 row
//   Out: r3 = the element (80 bytes each), or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82447C70, table2d_get_element, {
    uint32_t table = ctx.r3.u32;
    int32_t column = ctx.r4.s32, row = ctx.r5.s32;
    // No such row
    if (!(row < int32_t(objects::Load32(table + 4))))
        return 0;
    // A row has 12 bytes: how many columns it has, and where they are
    uint32_t rowAddress = uint32_t(row) * 12 + objects::Load32(table + 8);
    if (!(column < int32_t(objects::Load32(rowAddress + 0))))
        return 0;
    // A place has two bytes: which element, and whether there is one
    uint32_t entry = objects::Load32(rowAddress + 4) + uint32_t(column) * 2;
    if (objects::Load8(entry + 1) == 0)
        return 0;
    return uint32_t(objects::Load8(entry + 0)) * 80 + objects::Load32(table + 24);
})

// Whether a sound that is read from the disc has to wait. Used by sound_stream_may_start.
//   In:  r3 record {+8 held back, +16 source with flags at +2}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82087C20, record_flags_predicate, {
    uint32_t record = ctx.r3.u32;
    uint8_t enabled = objects::Load8(record + 8);
    uint8_t flags = objects::Load8(objects::Load32(record + 16) + 2);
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
H3_REPLACE_STORES(82086FF0, format_get_element_sizes, {
    uint32_t format = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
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
    // Only for the tests: say which memory may change
    if (run == Run::Check)
    {
        if (first >= 0x10000)
            stores.Watch(first, 4);
        if (second >= 0x10000)
            stores.Watch(second, 4);
    }
    stores.Store32(first, a);
    stores.Store32(second, b);
    return format;
})

// Gives the second word of a record.
//   In:  r3 record
//   Out: r3 = the word at +4
// (name unconfirmed)
H3_REPLACE_INT(82086CE0, record_get_word_4, {
    return objects::Load32(ctx.r3.u32 + 4);
})

namespace
{
    // record44_initialize's stores (sub_820DC7D8), in the original's order.
    void Record44Initialize(GuestStores& stores, uint32_t record)
    {
        constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
        uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
        uint32_t one = objects::FloatRegisterBits(objects::Load32(kRealOne));
        // "None" in every link, and 0 in every counter
        stores.Store32(record + 0, 0xFFFFFFFFu);
        stores.Store32(record + 4, 0xFFFFFFFFu);
        stores.Store16(record + 8, 0xFFFF);
        stores.Store16(record + 10, 0xFFFF);
        stores.Store16(record + 12, 0);
        stores.Store8(record + 14, 0);
        stores.Store32(record + 20, zero);
        stores.Store32(record + 24, one);
        stores.Store32(record + 16, 0);
        // The record has two pairs, both empty
        for (uint32_t i = 0; i < 2; i++)
        {
            uint32_t pair = record + 28 + i * 4;
            stores.Store16(pair + 0, 0xFFFF);
            stores.Store16(pair + 2, 0xFFFF);
            stores.Store32(pair + 8, zero);
        }
    }
}

// Fills an animation's state (44 bytes) with its start values: no animation, speed 1, and two empty pairs.
// See Record44Initialize above.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DC7D8, record44_initialize, {
    uint32_t record = ctx.r3.u32;
    // Only for the tests: say which memory may change
    if (run == Run::Check && record >= 0x10000)
        stores.Watch(record, 44);
    Record44Initialize(stores, record);
    return record;
})

// ---------------------------------------------------------------------------

// Empties an animation's state (44 bytes). The original first empties some fields and then all of them.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DCD10, record44_reset, {
    uint32_t record = ctx.r3.u32;
    // Only for the tests: say which memory may change
    if (run == Run::Check && record >= 0x10000)
        stores.Watch(record, 44);
    // "None" in every link, and 0 in every counter. Some are written two times, just like the original does it
    stores.Store16(record + 8, 0xFFFF);
    stores.Store16(record + 10, 0xFFFF);
    stores.Store16(record + 12, 0);
    stores.Store32(record + 0, 0xFFFFFFFFu);
    stores.Store32(record + 4, 0xFFFFFFFFu);
    stores.Store16(record + 8, 0xFFFF);
    stores.Store16(record + 10, 0xFFFF);
    stores.Store16(record + 12, 0);
    stores.Store8(record + 14, 0);
    stores.Store32(record + 16, 0);
    // Four more links, 2 bytes each
    for (uint32_t offset = 28; offset <= 34; offset += 2)
        stores.Store16(record + offset, 0xFFFF);
    // Now everything, once more
    Record44Initialize(stores, record);
    return record;
})
