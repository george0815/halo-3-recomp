// Tables that are used for drawing and for the menus: finding a point again quickly, a list of what has to be drawn, and a
// few numbers.
//
// A hash table finds something without searching: a formula makes a number of 0 to 255 from the thing itself, and there it
// is; if that place is taken, somewhere behind it.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // A table of points, for finding out quickly whether a point is in it already. A formula makes one of 256 places
    // from the point (a "hash"). The table has: how many points, how many for each place, which place each entry
    // belongs to, and the entries. Two functions use such tables, with different sizes
    struct HashTable
    {
        uint32_t countSlots;
        uint32_t keySlots;
        uint32_t entryBytes;
        uint32_t fields;
    };
    constexpr HashTable kPointTable = { 10242, 10498, 80, 72 };
    constexpr HashTable kSmallPointTable = { 4098, 4354, 32, 24 };
    constexpr int32_t kHashCapacity = 256;
    constexpr uint32_t kMaximumProbes = 1u << 16;

    constexpr uint32_t kRecordTables = 0x830F5D70;  // tables for drawing: entries, and how many
    constexpr uint32_t kRecordCount = 0xF000;
    constexpr int32_t kRecordCapacity = 3072;
    constexpr uint32_t kRecordBytes = 20;
    constexpr uint32_t kRecordField = 0x2F000;
    constexpr uint32_t kRecordHalf = 0x47008;

    // Where the count is; before it, room for sixteen entries
    constexpr uint32_t kFoldCount = 6040;
    constexpr uint32_t kFoldEntries = 280;
    constexpr uint32_t kFoldEntryBytes = 360;
    constexpr int32_t kFoldCapacity = 16;

    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // srawi 8 + addze, shifted back and subtracted: x - 256 x trunc(x /
    // 256), as the original computes it.
    int32_t Remainder256(int32_t x)
    {
        // ">>" rounds down, but a division rounds towards 0; so put that right for negative numbers
        int32_t q = x >> 8;
        if (x < 0 && (x & 0xFF) != 0)
            q += 1;
        return int32_t(uint32_t(x) - uint32_t(q) * 256);
    }

    // Puts a point into the table: the formula gives a place; if it is taken, the next free one after it.
    // Returns where it is, or -1 when the table is full. The original leaves a register on the stack; so do we
    std::optional<uint32_t> HashInsert(GuestStores& stores, const PPCContext& ctx, const HashTable& layout)
    {
        uint32_t table = ctx.r3.u32, x = ctx.r4.u32, y = ctx.r5.u32, z = ctx.r6.u32;
        // The original leaves its registers on the stack; so do we
        stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
        StoreOverlay memory(stores);
        // The table is full
        if (!(int32_t(memory.Load32(table + 0)) < kHashCapacity))
            return 0xFFFFFFFFu;
        // The formula. Without the sign, and the rest of dividing by 256
        int32_t hash = int32_t(x * 3307 + z * 337 + y * 3);
        int32_t sign = hash >> 31;
        int32_t bucket = Remainder256(int32_t((uint32_t(hash) ^ uint32_t(sign)) - uint32_t(sign)));
        uint32_t countAt = (uint32_t(bucket) + layout.countSlots) * 2;
        // What is at a place? Behind the last one the first follows
        auto key = [&](int32_t probe) {
            return int32_t(int16_t(memory.Load16(table + (uint32_t(Remainder256(probe)) + layout.keySlots) * 2)));
        };
        int32_t remaining = int32_t(int16_t(memory.Load16(table + countAt)));
        int32_t probe = bucket;
        uint32_t steps = 0;
        // Go past those with the same number...
        while (remaining > 0)
        {
            if (++steps > kMaximumProbes)
                return std::nullopt;
            if (key(probe++) == bucket)
                remaining--;
        }
        // ... to the first free place
        while (key(probe) != -1)
        {
            if (++steps > kMaximumProbes)
                return std::nullopt;
            probe++;
        }
        int32_t slot = Remainder256(probe);
        if (slot != -1)
        {
            // Fill it in
            uint32_t entry = uint32_t(slot) * layout.entryBytes + table + layout.fields;
            memory.Store32(entry + 0, x);
            memory.Store32(entry + 4, y);
            memory.Store32(entry + 8, z);
            memory.Store16(table + (uint32_t(slot) + layout.keySlots) * 2, uint16_t(bucket));
            memory.Store16(table + countAt, uint16_t(memory.Load16(table + countAt) + 1));
        }
        memory.Store32(table + 0, memory.Load32(table + 0) + 1);
        return uint32_t(slot);
    }
}

// Adds a point to a hash table with 80 bytes for each entry.
//   In:  r3 table; r4 x, r5 y, r6 z
//   Out: r3 = place, or -1 when it is full
// (name unconfirmed)
H3_REPLACE_STORES(8245C0B0, point_table_insert, { return HashInsert(stores, ctx, kPointTable); })

// Adds a point to a hash table with 32 bytes for each entry.
//   In:  r3 table; r4 x, r5 y, r6 z
//   Out: r3 = place, or -1 when it is full
// (name unconfirmed)
H3_REPLACE_STORES(82468200, small_point_table_insert, { return HashInsert(stores, ctx, kSmallPointTable); })

// Adds an entry to the list of what has to be drawn in this picture; 3072 at most.
//   In:  r4 where to put its address; r5 what (64 bits: two words); r6 kind, 0 to 63
//   Out: r3 = 1, or 0 when it is full
// (name unconfirmed)
H3_REPLACE_STORES(824571D8, record_table_append, {
    uint32_t out = ctx.r4.u32;
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(kRecordTables + kRecordCount));
    if (!(count < kRecordCapacity))
        return 0;
    uint32_t record = uint32_t(count) * kRecordBytes + kRecordTables;
    memory.Store32(out, record);
    // The two words are written the other way round
    memory.Store32(record + 0, ctx.r5.u32);
    memory.Store32(memory.Load32(out) + 4, uint32_t(ctx.r5.u64 >> 32));
    // Several numbers share one word: change only some of its bits
    auto update = [&](auto change) {
        uint32_t at = memory.Load32(out);
        memory.Store32(at + 12, change(memory.Load32(at + 12)));
    };
    // The upper 6 bits: the kind
    update([&](uint32_t w) { return (w & ~0xFC000000u) | (ppc::Rotl32(ctx.r6.u32, 26) & 0xFC000000u); });
    // Three small numbers and the lowest byte: 0
    update([](uint32_t w) { return w & 0xFC7FFFFFu; });
    update([](uint32_t w) { return w & 0xFFBFFFFFu; });
    update([](uint32_t w) { return w & 0xFFDFFFFFu; });
    memory.Store8(memory.Load32(out) + 15, 0);
    // 13 bits: what is being drawn now
    uint32_t field = memory.Load32(kRecordTables + kRecordField);
    update([&](uint32_t w) { return (w & ~0x001FFF00u) | (ppc::Rotl32(field, 8) & 0x001FFF00u); });
    memory.Store16(memory.Load32(out) + 18, 0);
    uint32_t at = memory.Load32(out);
    memory.Store16(at + 16, uint16_t(memory.Load32(kRecordTables + kRecordHalf)));
    memory.Store32(kRecordTables + kRecordCount, memory.Load32(kRecordTables + kRecordCount) + 1);
    return 1;
})

// Puts equal entries that follow each other together, so that the menu shows them only once, with how many there
// are.
//   In:  r3 owner {+280 entries of 360 bytes, +6040 how many}; an entry has {+320 who, +340 how many, +345 a flag}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824E9C18, duplicate_entries_fold, {
    uint32_t owner = ctx.r3.u32;
    // The original leaves its registers on the stack; so do we
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(owner + kFoldCount));
    if (count > kFoldCapacity)
        return std::nullopt;
    uint32_t head = 0;
    for (int32_t i = 0; i < int32_t(memory.Load32(owner + kFoldCount)); i++)
    {
        if (i >= kFoldCapacity)
            return std::nullopt;
        uint32_t entry = owner + kFoldEntries + kFoldEntryBytes * uint32_t(i);
        // Is it the same as the last one that is shown?
        bool fold = false;
        if (head != 0 && memory.Load32(entry + 0) == 0 && memory.Load32(head + 0) == 0)
        {
            fold = memory.Load32(entry + 320) == memory.Load32(head + 320) && memory.Load32(entry + 324) == memory.Load32(head + 324);
            if (memory.Load8(entry + 345) != 0)
                fold = fold && memory.Load32(entry + 256) == memory.Load32(head + 256);
        }
        // Then don't show it, and count one more there
        if (fold)
        {
            memory.Store32(entry + 340, 0);
            memory.Store32(head + 340, memory.Load32(head + 340) + 1);
        }
        else
        {
            head = entry;
            memory.Store32(entry + 340, 1);
        }
    }
    return owner;
})

// Lets a number go evenly to a goal in some seconds.
//   In:  r3 record {+0 now, +4 goal, +8 how much in each tick}; f1 goal; f2 how many seconds
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82471900, range_set_from_duration, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t range = ctx.r3.u32, sp = ctx.r1.u32;
    double end = ctx.f1.f64, duration = ctx.f2.f64;
    StoreOverlay memory(stores);
    double zero = Real(memory, kRealZero);
    // At once
    if (duration == zero)
    {
        memory.Store32(range + 0, SingleBits(end));
        memory.Store32(range + 8, objects::FloatRegisterBits(memory.Load32(kRealZero)));
        memory.Store32(range + 4, SingleBits(end));
        return range;
    }
    uint32_t time = memory.Load32(memory.Load32(ctx.r13.u32) + tls::kGameTimeGlobals);
    // Seconds times ticks per second, plus a half to round to the nearest; at least one
    int64_t tps = int64_t(int16_t(memory.Load16(time + 4)));
    // The original leaves its numbers on the stack; so do we
    stores.Store64(sp - 16, uint64_t(tps));
    double scaled = Single(Single(double(tps)) * duration + Real(memory, kRealHalf));
    int32_t ticks = ppc::Fctiwz(scaled);
    stores.Store32(sp - 16, uint32_t(ticks));
    if (!(ticks > 1))
        ticks = 1;
    double start = Real(memory, range + 0);
    if (std::isnan(start) && std::isnan(end))
        return std::nullopt;
    // How far, divided by how many ticks
    double difference = Single(end - start);
    memory.Store32(range + 4, SingleBits(end));
    stores.Store64(sp - 16, uint64_t(int64_t(ticks)));
    double step = Single(difference / Single(double(int64_t(ticks))));
    memory.Store32(range + 8, SingleBits(step));
    return range;
})

// Keeps four points inside a rectangle.
//   In:  r3 four times {x, y}; r4 {least x, most x, least y, most y}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824E49E0, bounds_clamp_eight, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t values = ctx.r3.u32, bounds = ctx.r4.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 8; i++)
    {
        // Even ones are x, odd ones y
        uint32_t at = values + 4 * i, limits = bounds + 8 * (i & 1);
        double value = Real(memory, at);
        uint32_t lowBits = memory.Load32(limits + 0);
        double low = Real(memory, limits + 0);
        // Below the lower border: take the border
        if (value < low)
        {
            memory.Store32(at, objects::FloatRegisterBits(lowBits));
            continue;
        }
        // Above the upper border: take that one
        uint32_t highBits = memory.Load32(limits + 4);
        double high = Real(memory, limits + 4);
        if (value > high)
            memory.Store32(at, objects::FloatRegisterBits(highBits));
    }
    return values;
})
