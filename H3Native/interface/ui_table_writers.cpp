// Tables that are used for drawing and for the menus: finding a point again quickly, a list of what has to be drawn, and a
// few numbers.
//
// A hash table finds something without searching: a formula makes a number of 0 to 255 from the thing itself, and there it
// is; if that place is taken, somewhere behind it.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <algorithm>
#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    // Puts a point into a table that finds out quickly whether a point is in it already. A formula gives each point one of 256 places (a "hash");
    // if the place is taken, the next free one after it is used.
    //   table: {+0 how many points, +4 256 entries, then 256 half words: for how many points the formula gave this place, then 256 half words: which
    //          place the formula gave for the point that is here, -1 it is free}
    //   entryBytes: how large an entry is; pointAt: where in the entry the point is
    // Returns the place, or NONE when the table is full
    uint32_t PointInsert(uint32_t table, uint32_t entryBytes, uint32_t pointAt, uint32_t x, uint32_t y, uint32_t z)
    {
        constexpr uint32_t kPlaces = 256;
        const uint32_t entries = table + 4, counts = entries + kPlaces * entryBytes, owners = counts + kPlaces * 2;
        if (int32_t(Load32(table)) >= int32_t(kPlaces))
            return kNone;
        // The formula: it gives points that are next to each other quite different numbers. Without the sign, and what remains after dividing by 256
        const uint32_t hash = x * 3307 + y * 3 + z * 337, first = (int32_t(hash) < 0 ? 0 - hash : hash) % kPlaces;
        // Go past all points for which the formula gave the same...
        uint32_t place = first;
        for (int32_t left = Short(counts + first * 2); left > 0; place = (place + 1) % kPlaces)
            if (SignedShort(owners + place * 2) == first)
                left--;
        // ... to the next free place
        while (SignedShort(owners + place * 2) != kNone)
            place = (place + 1) % kPlaces;
        const uint32_t point = entries + place * entryBytes + pointAt;
        Store32(point, x);
        Store32(point + 4, y);
        Store32(point + 8, z);
        Store16(owners + place * 2, first);
        Store16(counts + first * 2, Load16(counts + first * 2) + 1);
        Store32(table, Load32(table) + 1);
        return place;
    }
}

// Adds a point to a table with 80 bytes for each entry (see PointInsert).
//   In:  r3 table; r4 x, r5 y, r6 z
//   Out: r3 = its place, or NONE when the table is full
// (name unconfirmed)
H3_REPLACE_INT(8245C0B0, point_table_insert, {
    const uint32_t table = ctx.r3.u32, x = ctx.r4.u32, y = ctx.r5.u32, z = ctx.r6.u32;
    return PointInsert(table, 80, 68, x, y, z);
})

// Adds a point to a table with 32 bytes for each entry (see PointInsert).
//   In:  r3 table; r4 x, r5 y, r6 z
//   Out: r3 = its place, or NONE when the table is full
// (name unconfirmed)
H3_REPLACE_INT(82468200, small_point_table_insert, {
    const uint32_t table = ctx.r3.u32, x = ctx.r4.u32, y = ctx.r5.u32, z = ctx.r6.u32;
    return PointInsert(table, 32, 20, x, y, z);
})

// Adds an entry to the list of what the shaders (programs for the graphics chip) have to draw in this picture; 3072 at most.
//   In:  r4 where to put its address; r5 what (64 bits: two words); r6 its kind, 0 to 63
//   Out: r3 = 1, or 0 when the list is full
// (name unconfirmed)
H3_REPLACE_INT(824571D8, record_table_append, {
    const uint32_t out = ctx.r4.u32, kind = ctx.r6.u32;
    // The list: the entries, how many, and at +0x2F000 and +0x47008 two numbers that every entry takes over (what they mean isn't known)
    constexpr uint32_t kEntryBytes = 20, kEntries = 3072, kCount = kEntries * kEntryBytes;
    const uint32_t count = Load32(kShaderRecords + kCount), entry = kShaderRecords + count * kEntryBytes;
    if (int32_t(count) >= int32_t(kEntries))
        return 0;
    Store32(out, entry);
    // The two words, the other way round
    Store32(entry, uint32_t(ctx.r5.u64));
    Store32(entry + 4, uint32_t(ctx.r5.u64 >> 32));
    // The kind is in the upper 6 bits, the first of the two numbers in 13 bits further down. The other 13 bits are 0
    Store32(entry + 12, kind << 26 | (Load32(kShaderRecords + 0x2F000) & 0x1FFF) << 8);
    Store16(entry + 16, Load32(kShaderRecords + 0x47008));
    Store16(entry + 18, 0);
    Store32(kShaderRecords + kCount, count + 1);
    return 1;
})

// Puts equal entries that follow each other together, so that the menu shows them only once, with how many there are.
//   In:  r3 owner {+280 entries of 360 bytes, +6040 how many}. An entry has {+0 only 0 is put together, +256 a number, +320 who (two words),
//          +340 how many, +345 the number counts, too}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824E9C18, duplicate_entries_fold, {
    const uint32_t owner = ctx.r3.u32;
    uint32_t shown = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(owner + 6040)); i++)
    {
        const uint32_t entry = owner + 280 + i * 360;
        // Is it the same as the last one that is shown?
        const bool isSame = shown != 0 && Load32(entry) == 0 && Load32(shown) == 0 && Load64(entry + 320) == Load64(shown + 320)
            && (Load8(entry + 345) == 0 || Load32(entry + 256) == Load32(shown + 256));
        // Then don't show it, and count one more there
        if (isSame)
            Store32(shown + 340, Load32(shown + 340) + 1);
        else
            shown = entry;
        Store32(entry + 340, isSame ? 0 : 1);
    }
    return owner;
})

// Lets a number go evenly to a goal in some seconds.
//   In:  r3 record {+0 now, +4 goal, +8 how much in each tick}; f1 goal; f2 how many seconds
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82471900, range_set_from_duration, {
    const uint32_t record = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double goal = ctx.f1.f64, seconds = ctx.f2.f64;
    // At once
    if (seconds == Real(kZero))
    {
        StoreFloat(record, goal);
        StoreFloat(record + 4, goal);
        StoreFloat(record + 8, Real(kZero));
        return record;
    }
    // Seconds times ticks per second, plus a half to round to the nearest; at least one tick
    const double perSecond = double(Short(TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    const int32_t ticks = std::max(int32_t(ToWhole(Single(perSecond * seconds + Real(kHalf)))), 1);
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticks)));  // the original leaves it on the stack; so do we
    // How far it is, divided by how many ticks
    StoreFloat(record + 8, Single(Single(goal - Real(record)) / Single(double(ticks))));
    StoreFloat(record + 4, goal);
    return record;
})

// Keeps four points inside a rectangle.
//   In:  r3 four times {x, y}; r4 {least x, most x, least y, most y}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824E49E0, bounds_clamp_eight, {
    const uint32_t points = ctx.r3.u32, rectangle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 8; i++)
    {
        // Even ones are x, odd ones y
        const uint32_t number = points + i * 4, limits = rectangle + i % 2 * 8;
        if (Real(number) < Real(limits))
            StoreFloat(number, Real(limits));
        else if (Real(number) > Real(limits + 4))
            StoreFloat(number, Real(limits + 4));
    }
    return points;
})
