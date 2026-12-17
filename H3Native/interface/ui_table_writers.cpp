// User-interface-range table writers (docs/ROADMAP.md 6.4; addresses
// 8245-824E): two 256-slot hashed point tables (insert), a 20-byte record
// append to the 0x830F5D70 tables, a duplicate-entry fold over sixteen
// 360-byte entries, a range set from a duration and an eight-real clamp,
// decompiled as H3_REPLACE_STORES (replace.h). None of them calls
// anything; the std r31 saves and 82471900's red-zone conversions are
// recorded. Float natives decline when the host is in flush mode
// (ppc::FlushModeOn) and where two NaN operands could meet (the host picks
// the NaN by operand order). Loops whose counts are read from memory
// decline past their table's capacity. Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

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

    // A hashed point table: word +0 the count (full at 256), s16 bucket
    // counts at u16 index countSlots + bucket, s16 slot keys (bucket or
    // NONE) at keySlots + slot, entries of entryBytes with three words at
    // +fields. 8245C0B0: 10242 / 10498 / 80 / +72; 82468200: 4098 / 4354 /
    // 32 / +24.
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

    // lis -31985 (0x830F0000) + 23920 = 0x830F5D70: the record tables;
    // + 0xF000 (lis 0 | 61440) the count (3072 20-byte records fill up to
    // it), + 0x2F000 (lis 2 | 61440) and + 0x47008 (lis 4 | 28680) words
    // copied into each record.
    constexpr uint32_t kRecordTables = 0x830F5D70;
    constexpr uint32_t kRecordCount = 0xF000;
    constexpr int32_t kRecordCapacity = 3072;
    constexpr uint32_t kRecordBytes = 20;
    constexpr uint32_t kRecordField = 0x2F000;
    constexpr uint32_t kRecordHalf = 0x47008;

    // 824E9C18: count at +6040, sixteen 360-byte entries from +280.
    constexpr uint32_t kFoldCount = 6040;
    constexpr uint32_t kFoldEntries = 280;
    constexpr uint32_t kFoldEntryBytes = 360;
    constexpr int32_t kFoldCapacity = 16;

    // lis -32254 (0x82020000) + 11712 = 0x82022DC0 (0.5); - 2212 from it:
    // 0x8202251C (0.0).
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealZero = 0x8202251C;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // srawi 8 + addze, shifted back and subtracted: x - 256 x trunc(x /
    // 256), as the original computes it.
    int32_t Remainder256(int32_t x)
    {
        int32_t q = x >> 8;
        if (x < 0 && (x & 0xFF) != 0)
            q += 1;
        return int32_t(uint32_t(x) - uint32_t(q) * 256);
    }

    // The insert both tables share (see HashTable): hash = |337 z + 3307 x
    // + 3 y| (abs as xor / subtract: INT_MIN stays), bucket = its
    // remainder by 256. Probes from the bucket past the bucket's count of
    // matching keys, then on to the first NONE key; slot = the probe's
    // remainder: entry fields = (x, y, z), key = bucket, bucket count + 1.
    // Count +1 either way; full (count >= 256, signed) -> -1. std r31 at -8.
    std::optional<uint32_t> HashInsert(GuestStores& stores, const PPCContext& ctx, const HashTable& layout)
    {
        uint32_t table = ctx.r3.u32, x = ctx.r4.u32, y = ctx.r5.u32, z = ctx.r6.u32;
        stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
        StoreOverlay memory(stores);
        if (!(int32_t(memory.Load32(table + 0)) < kHashCapacity))
            return 0xFFFFFFFFu;
        int32_t hash = int32_t(x * 3307 + z * 337 + y * 3);
        int32_t sign = hash >> 31;
        int32_t bucket = Remainder256(int32_t((uint32_t(hash) ^ uint32_t(sign)) - uint32_t(sign)));
        uint32_t countAt = (uint32_t(bucket) + layout.countSlots) * 2;
        auto key = [&](int32_t probe) {
            return int32_t(int16_t(memory.Load16(table + (uint32_t(Remainder256(probe)) + layout.keySlots) * 2)));
        };
        int32_t remaining = int32_t(int16_t(memory.Load16(table + countAt)));
        int32_t probe = bucket;
        uint32_t steps = 0;
        while (remaining > 0)
        {
            if (++steps > kMaximumProbes)
                return std::nullopt;
            if (key(probe++) == bucket)
                remaining--;
        }
        while (key(probe) != -1)
        {
            if (++steps > kMaximumProbes)
                return std::nullopt;
            probe++;
        }
        int32_t slot = Remainder256(probe);
        if (slot != -1)
        {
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

// point_table_insert(r3 table, r4 x, r5 y, r6 z) -> r3 = the slot or -1:
// HashInsert with 80-byte entries (fields +72) (name unconfirmed).
H3_REPLACE_STORES(8245C0B0, point_table_insert, { return HashInsert(stores, ctx, kPointTable); })

// small_point_table_insert(r3 table, r4 x, r5 y, r6 z) -> r3 = the slot
// or -1: HashInsert with 32-byte entries (fields +24) (name unconfirmed).
H3_REPLACE_STORES(82468200, small_point_table_insert, { return HashInsert(stores, ctx, kSmallPointTable); })

// record_table_append(r4 out pointer, r5 (64-bit) pair, r6 kind) -> r3 = 1,
// or 0 when the count (0x830F5D70 + 0xF000, signed) is 3072 or more.
// Record = tables + 20 count -> *r4; +0 / +4 = r5's low / high words; +12
// (each step re-read through *r4): top six bits = r6's low six, bits
// 0x03800000 / 0x00400000 / 0x00200000 cleared, byte +15 = 0, bits
// 0x001FFF00 = (word + 0x2F000) << 8; u16 +18 = 0; u16 +16 = word +
// 0x47008's low half; count + 1 (name unconfirmed).
H3_REPLACE_STORES(824571D8, record_table_append, {
    uint32_t out = ctx.r4.u32;
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(kRecordTables + kRecordCount));
    if (!(count < kRecordCapacity))
        return 0;
    uint32_t record = uint32_t(count) * kRecordBytes + kRecordTables;
    memory.Store32(out, record);
    memory.Store32(record + 0, ctx.r5.u32);
    memory.Store32(memory.Load32(out) + 4, uint32_t(ctx.r5.u64 >> 32));
    auto update = [&](auto change) {
        uint32_t at = memory.Load32(out);
        memory.Store32(at + 12, change(memory.Load32(at + 12)));
    };
    update([&](uint32_t w) { return (w & ~0xFC000000u) | (ppc::Rotl32(ctx.r6.u32, 26) & 0xFC000000u); });
    update([](uint32_t w) { return w & 0xFC7FFFFFu; });
    update([](uint32_t w) { return w & 0xFFBFFFFFu; });
    update([](uint32_t w) { return w & 0xFFDFFFFFu; });
    memory.Store8(memory.Load32(out) + 15, 0);
    uint32_t field = memory.Load32(kRecordTables + kRecordField);
    update([&](uint32_t w) { return (w & ~0x001FFF00u) | (ppc::Rotl32(field, 8) & 0x001FFF00u); });
    memory.Store16(memory.Load32(out) + 18, 0);
    uint32_t at = memory.Load32(out);
    memory.Store16(at + 16, uint16_t(memory.Load32(kRecordTables + kRecordHalf)));
    memory.Store32(kRecordTables + kRecordCount, memory.Load32(kRecordTables + kRecordCount) + 1);
    return 1;
})

// duplicate_entries_fold(r3 owner) -> r3 as it came: +6040 entries of 360
// bytes from +280 (more than 16 declines). Each entry after the current
// head: both +0 words zero and the u64 +320 equal (with byte +345 set,
// also +256 equal) -> folded: +340 = 0, the head's +340 + 1; else it
// becomes the head, +340 = 1. std r31 at -8 recorded (name unconfirmed).
H3_REPLACE_STORES(824E9C18, duplicate_entries_fold, {
    uint32_t owner = ctx.r3.u32;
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
        bool fold = false;
        if (head != 0 && memory.Load32(entry + 0) == 0 && memory.Load32(head + 0) == 0)
        {
            fold = memory.Load32(entry + 320) == memory.Load32(head + 320) && memory.Load32(entry + 324) == memory.Load32(head + 324);
            if (memory.Load8(entry + 345) != 0)
                fold = fold && memory.Load32(entry + 256) == memory.Load32(head + 256);
        }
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

// range_set_from_duration(r3 range, f1 end, f2 duration) -> r3 as it came.
// f2 == 0.0 (0x8202251C; NaN isn't): +0 = +4 = f1, +8 = 0.0. Else ticks =
// fctiwz(single(tps) x f2 + 0.5 (0x82022DC0)) (tps = s16 TLS 188 +4), at
// least 1 (`bgt` keeps); +4 = f1, +8 = single(single(f1 - +0) /
// single(ticks)). std tps / stfiwx ticks / std ticks at -16 recorded; f1
// and +0 both NaN declines (name unconfirmed).
H3_REPLACE_STORES(82471900, range_set_from_duration, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t range = ctx.r3.u32, sp = ctx.r1.u32;
    double end = ctx.f1.f64, duration = ctx.f2.f64;
    StoreOverlay memory(stores);
    double zero = Real(memory, kRealZero);
    if (duration == zero)
    {
        memory.Store32(range + 0, SingleBits(end));
        memory.Store32(range + 8, objects::FloatRegisterBits(memory.Load32(kRealZero)));
        memory.Store32(range + 4, SingleBits(end));
        return range;
    }
    uint32_t time = memory.Load32(memory.Load32(ctx.r13.u32) + tls::kGameTimeGlobals);
    int64_t tps = int64_t(int16_t(memory.Load16(time + 4)));
    stores.Store64(sp - 16, uint64_t(tps));
    double scaled = Single(Single(double(tps)) * duration + Real(memory, kRealHalf));
    int32_t ticks = ppc::Fctiwz(scaled);
    stores.Store32(sp - 16, uint32_t(ticks));
    if (!(ticks > 1))
        ticks = 1;
    double start = Real(memory, range + 0);
    if (std::isnan(start) && std::isnan(end))
        return std::nullopt;
    double difference = Single(end - start);
    memory.Store32(range + 4, SingleBits(end));
    stores.Store64(sp - 16, uint64_t(int64_t(ticks)));
    double step = Single(difference / Single(double(int64_t(ticks))));
    memory.Store32(range + 8, SingleBits(step));
    return range;
})

// bounds_clamp_eight(r3 values, r4 bounds) -> r3 as it came: reals +0 /
// +8 / +16 / +24 clamped to [bounds +0, +4], +4 / +12 / +20 / +28 to
// [+8, +12]: below the low (`blt`) -> low, else above the high (`ble`
// skip) -> high; NaN stays (name unconfirmed).
H3_REPLACE_STORES(824E49E0, bounds_clamp_eight, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t values = ctx.r3.u32, bounds = ctx.r4.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 8; i++)
    {
        uint32_t at = values + 4 * i, limits = bounds + 8 * (i & 1);
        double value = Real(memory, at);
        uint32_t lowBits = memory.Load32(limits + 0);
        double low = Real(memory, limits + 0);
        if (value < low)
        {
            memory.Store32(at, objects::FloatRegisterBits(lowBits));
            continue;
        }
        uint32_t highBits = memory.Load32(limits + 4);
        double high = Real(memory, limits + 4);
        if (value > high)
            memory.Store32(at, objects::FloatRegisterBits(highBits));
    }
    return values;
})
