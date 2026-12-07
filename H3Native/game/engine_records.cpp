// Small records the engine passes around whose owners aren't identified
// yet (docs/ROADMAP.md 6.2, engine core): a latched value with a "set"
// flag and two s8 indexes, and a 36-byte record's initializer. Decompiled
// as H3_REPLACE_INT / FLOAT / STORES (replace.h); every name is a guess
// ("name unconfirmed").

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

    // lis -32254 + 9500: 0.0.
    constexpr uint32_t kRealZero = 0x8202251C;

    // The latched value: u16 +0 / u8 +2 / real +4 the value (by width),
    // u8 +3 bit 0 "unset", s8 +8 / +9 two indexes. It is readable when
    // bit 0 of +3 is clear and +9 is -1 or equals +8.
    bool LatchedValueReadable(uint32_t record)
    {
        if ((objects::Load8(record + 3) & 1) != 0)
            return false;
        int8_t current = objects::LoadS8(record + 9);
        return current == -1 || current == objects::LoadS8(record + 8);
    }
}

// latched_value_get_byte(r3 record) -> its +2 byte when readable, else 0
// (name unconfirmed).
H3_REPLACE_INT(82089438, latched_value_get_byte, {
    uint32_t record = ctx.r3.u32;
    return LatchedValueReadable(record) ? uint32_t(objects::Load8(record + 2)) : 0u;
})

// latched_value_get_word(r3 record) -> its +0 u16 when readable, else 0
// (name unconfirmed).
H3_REPLACE_INT(82089490, latched_value_get_word, {
    uint32_t record = ctx.r3.u32;
    return LatchedValueReadable(record) ? uint32_t(objects::Load16(record + 0)) : 0u;
})

// latched_value_get_real(r3 record) -> f1 its +4 real when readable, else
// 0.0 (name unconfirmed).
H3_REPLACE_FLOAT(82211CF8, latched_value_get_real, {
    uint32_t record = ctx.r3.u32;
    // lfs into f1: a signaling NaN comes back quiet.
    uint32_t bits = objects::FloatRegisterBits(objects::Load32(LatchedValueReadable(record) ? record + 4 : kRealZero));
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
})

// record36_initialize(r3 record) -> r3: +0 226, +4 12, +8 / +9 bytes 0,
// +12 / +16 -1, +20 / +24 0.0, +28 0, +32 29 (stores in the original's
// order) (name unconfirmed).
H3_REPLACE_STORES(820DC250, record36_initialize, {
    uint32_t record = ctx.r3.u32;
    if (run == Run::Check && record >= 0x10000)
        stores.Watch(record, 36);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    stores.Store32(record + 32, 29);
    stores.Store8(record + 8, 0);
    stores.Store32(record + 0, 226);
    stores.Store32(record + 4, 12);
    stores.Store8(record + 9, 0);
    stores.Store32(record + 28, 0);
    for (uint32_t i = 0; i < 2; i++)
    {
        stores.Store32(record + 20 + i * 4, zero);
        stores.Store32(record + 12 + i * 4, 0xFFFFFFFFu);
    }
    return record;
})

// ---------------------------------------------------------------------------
// Batch 16: a 2D table lookup, a flag predicate, a format -> sizes table
// and a second-word getter.

// table2d_get_element(r3 table, r4 column, r5 row) -> the element (80
// bytes each from +24) named by row (< +4 count, signed; 12-byte rows
// from +8: s32 count, entries) and column (< the row's count): 2-byte
// entries (u8 index, u8 present); 0 when out of range or absent (name
// unconfirmed).
H3_REPLACE_INT(82447C70, table2d_get_element, {
    uint32_t table = ctx.r3.u32;
    int32_t column = ctx.r4.s32, row = ctx.r5.s32;
    if (!(row < int32_t(objects::Load32(table + 4))))
        return 0;
    uint32_t rowAddress = uint32_t(row) * 12 + objects::Load32(table + 8);
    if (!(column < int32_t(objects::Load32(rowAddress + 0))))
        return 0;
    uint32_t entry = objects::Load32(rowAddress + 4) + uint32_t(column) * 2;
    if (objects::Load8(entry + 1) == 0)
        return 0;
    return uint32_t(objects::Load8(entry + 0)) * 80 + objects::Load32(table + 24);
})

// record_flags_predicate(r3 record) -> with the +8 byte set, whether bit
// 1 or 2 of the +16 pointer's +2 byte is set; without, whether bit 2 is
// set and bit 1 clear (name unconfirmed).
H3_REPLACE_INT(82087C20, record_flags_predicate, {
    uint32_t record = ctx.r3.u32;
    uint8_t enabled = objects::Load8(record + 8);
    uint8_t flags = objects::Load8(objects::Load32(record + 16) + 2);
    if (enabled != 0)
        return (flags & 6) != 0 ? 1u : 0u;
    return (flags & 2) == 0 && (flags & 4) != 0 ? 1u : 0u;
})

// format_get_element_sizes(r3 format, r4 out, r5 out) -> r3: two sizes
// per format code (1/1, 2/1, 4/1 or 4/4) stored to *r4 / *r5 (name
// unconfirmed).
H3_REPLACE_STORES(82086FF0, format_get_element_sizes, {
    uint32_t format = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    uint32_t a, b;
    if (format == 11 || format == 12 || format == 40)
        a = 2, b = 1;
    else if (format == 39 || format == 44)
        a = 4, b = 1;
    else if ((format >= 18 && format <= 20) || format == 49 || (format >= 51 && format <= 53) || (format >= 58 && format <= 61))
        a = 4, b = 4;
    else
        a = 1, b = 1;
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

// record_get_word_4(r3 record) -> its +4 word (name unconfirmed).
H3_REPLACE_INT(82086CE0, record_get_word_4, {
    return objects::Load32(ctx.r3.u32 + 4);
})

namespace
{
    // record44_initialize's stores (sub_820DC7D8), in the original's order.
    void Record44Initialize(GuestStores& stores, uint32_t record)
    {
        // lis -32254 + 8700: 1.0.
        constexpr uint32_t kRealOne = 0x820221FC;
        uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
        uint32_t one = objects::FloatRegisterBits(objects::Load32(kRealOne));
        stores.Store32(record + 0, 0xFFFFFFFFu);
        stores.Store32(record + 4, 0xFFFFFFFFu);
        stores.Store16(record + 8, 0xFFFF);
        stores.Store16(record + 10, 0xFFFF);
        stores.Store16(record + 12, 0);
        stores.Store8(record + 14, 0);
        stores.Store32(record + 20, zero);
        stores.Store32(record + 24, one);
        stores.Store32(record + 16, 0);
        for (uint32_t i = 0; i < 2; i++)
        {
            uint32_t pair = record + 28 + i * 4;
            stores.Store16(pair + 0, 0xFFFF);
            stores.Store16(pair + 2, 0xFFFF);
            stores.Store32(pair + 8, zero);
        }
    }
}

// record44_initialize(r3 record) -> r3: +0 / +4 -1, +8 / +10 s16 -1, +12
// s16 0, +14 byte 0, +16 0, +20 0.0, +24 1.0, then two (s16 -1, s16 -1)
// pairs at +28 / +32 with 0.0 at +36 / +40 (stores in the original's
// order; the neighbour of record36_initialize) (name unconfirmed).
H3_REPLACE_STORES(820DC7D8, record44_initialize, {
    uint32_t record = ctx.r3.u32;
    if (run == Run::Check && record >= 0x10000)
        stores.Watch(record, 44);
    Record44Initialize(stores, record);
    return record;
})

// ---------------------------------------------------------------------------
// Batch 17: record44_initialize's caller.

// record44_reset(r3 record) -> r3: stores -1 / 0 into the record's handle
// and index fields (+0 .. +16, +28 .. +34), then record44_initialize
// (which stores all of them again) (name unconfirmed).
H3_REPLACE_STORES(820DCD10, record44_reset, {
    uint32_t record = ctx.r3.u32;
    if (run == Run::Check && record >= 0x10000)
        stores.Watch(record, 44);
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
    for (uint32_t offset = 28; offset <= 34; offset += 2)
        stores.Store16(record + offset, 0xFFFF);
    Record44Initialize(stores, record);
    return record;
})
