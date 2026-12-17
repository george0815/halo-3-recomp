// Object-range writers (docs/ROADMAP.md 6.4; addresses 822B-8235): a
// record's reset with a 52-byte default copy, a record's 52-byte copy
// with its position's rate, and an object's averaged real from its
// active entries, decompiled as H3_REPLACE_STORES (replace.h). The
// memcpy calls (sub_8258E090) go through cseries::Memcpy
// (guest_memcpy.h): its red-zone save of the dest register and the copy
// are recorded; overlapping ranges decline. Frames and red-zone stores
// are recorded. Float natives decline when the host is in flush mode
// (ppc::FlushModeOn) and when any input or intermediate is NaN (host NaN
// bits / operand order, Batch 30's rule), except 822B4FA8's saved point,
// often NONE words: one NaN operand per op is let through (Batch 27's
// rule, OneNaNAtMost). Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/guest_memcpy.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::Memcpy;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kObjects = 168;    // TLS 168: 16-byte headers, the object at +12

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0), - 800 =
    // 0x820221FC (1.0), - 1272 = 0x82022024 (-FLT_MAX), - 3720 = 0x82021694
    // (FLT_MAX). lis -32252 (0x82040000) - 21872 = 0x8203AA90 (0, 0, 0),
    // - 21816 = 0x8203AAC8 (a 52-byte default). lis -32136 (0x82780000) +
    // 13020 = 0x827832DC (a u16 default). lis -31974 (0x831A0000) - 23452
    // = 0x8319A464 (a flag byte). lis -32131 (0x827D0000) - 244 =
    // 0x827CFF0C (the tag table: 8-byte entries, address at +4).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealLowest = 0x82022024;
    constexpr uint32_t kRealHighest = 0x82021694;
    constexpr uint32_t kVectorZero = 0x8203AA90;
    constexpr uint32_t kRecordDefault = 0x8203AAC8;
    constexpr uint32_t kHalfDefault = 0x827832DC;
    constexpr uint32_t kSpreadFlag = 0x8319A464;
    constexpr uint32_t kTagTable = 0x827CFF0C;

    constexpr uint32_t kEntryCapacity = 211;  // 8235E918: 60-byte entries from +1108 up to the count at +13788

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    // Batch 27's rule for an op whose operand may be NaN (stale saved
    // points are NONE words): at most one NaN operand, and no NaN made from
    // non-NaN ones (inf - inf, 0 x inf): the one NaN is propagated
    // (quieted) whatever operand order the host uses, so the bits match.
    bool OneNaNAtMost(double a, double b, double result)
    {
        if (std::isnan(a) && std::isnan(b))
            return false;
        return !std::isnan(result) || std::isnan(a) || std::isnan(b);
    }
    double RealFromBits(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    }
}

// record_reset_with_default(r3 record, r4 byte full) -> r3 as it came, or
// record + 36 (the tail-called memcpy's result): u16 +96 = u16 at
// 0x827832DC, +112 = 0.0, +88 = NONE, byte +99 &= 0xFE (read before the
// +112 / +88 stores); full -> +92 / +28 / +32 = NONE, memcpy(+36,
// 0x8203AAC8, 52) (name unconfirmed).
H3_REPLACE_STORES(822B1998, record_reset_with_default, {
    uint32_t record = ctx.r3.u32;
    bool full = (ctx.r4.u32 & 0xFF) != 0;
    StoreOverlay memory(stores);
    memory.Store16(record + 96, objects::Load16(kHalfDefault));
    uint8_t flags = memory.Load8(record + 99);
    memory.Store32(record + 112, FloatRegisterBits(objects::Load32(kRealZero)));
    memory.Store32(record + 88, 0xFFFFFFFF);
    memory.Store8(record + 99, uint8_t(flags & 0xFE));
    if (!full)
        return record;
    memory.Store32(record + 92, 0xFFFFFFFF);
    memory.Store32(record + 28, 0xFFFFFFFF);
    memory.Store32(record + 32, 0xFFFFFFFF);
    if (!Memcpy(memory, ctx.r1.u32, ctx.r3.u64 + 36, kRecordDefault, 52))
        return std::nullopt;
    return record + 36;
})

// record_copy_with_rate(r3 record, r5 source, f1 time) -> record + 20
// (memcpy's result): the point at +60..+68 saved to the frame (+80..+88),
// memcpy(+20, source, 52); time == 0.0 -> +72..+80 = (0, 0, 0)
// (0x8203AA90); else (NaN too: `bne`) +72..+80 = single(single(saved -
// new) x single(1 / time)) per axis, through the frame (a NaN saved
// point, a NONE word, propagates: see OneNaNAtMost). LR, r31 at -16,
// f31 at -24 and the 128-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(822B4FA8, record_copy_with_rate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, source = ctx.r5.u32;
    double time = ctx.f1.f64;
    if (std::isnan(time))
        return std::nullopt;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store64(ctx.r1.u32 - 24, ctx.f31.u64);
    uint32_t sp = ctx.r1.u32 - 128;
    stores.Store32(sp, ctx.r1.u32);
    StoreOverlay memory(stores);
    uint32_t saved[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        saved[i] = memory.Load32(record + 60 + 4 * i);
        memory.Store32(sp + 80 + 4 * i, saved[i]);
    }
    if (!Memcpy(memory, sp, ctx.r3.u64 + 20, source, 52))
        return std::nullopt;
    uint32_t out[3];
    if (time == Real(memory, kRealZero))
    {
        for (uint32_t i = 0; i < 3; i++)
            out[i] = memory.Load32(kVectorZero + 4 * i);
    }
    else
    {
        double scale = Single(Real(memory, kRealOne) / time);
        if (std::isnan(scale))
            return std::nullopt;
        for (uint32_t i = 0; i < 3; i++)
        {
            double before = RealFromBits(saved[i]);
            double now = Real(memory, record + 60 + 4 * i);
            double difference = Single(before - now);
            double value = Single(difference * scale);
            if (!OneNaNAtMost(before, now, difference) || !OneNaNAtMost(difference, scale, value))
                return std::nullopt;
            out[i] = SingleBits(value);
            memory.Store32(sp + 80 + 4 * i, out[i]);
        }
    }
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(record + 72 + 4 * i, out[i]);
    return record + 20;
})

// object_spread_average_update(r3 object handle, f1 rate) -> r3 as it
// came: object (TLS 168 via +68) real +92 = r; entries (60 bytes from
// +1108, count s32 +13788) with byte +46 bit 0: sum += single(e - r),
// n + 1, track the highest (`bgt`: NaN replaces) and lowest (`ble`) e.
// Highest != -FLT_MAX (0x82022024) -> sum += highest - r, n + 1; flag
// byte 0x8319A464 set and lowest != FLT_MAX -> sum += r - lowest, n + 1.
// n > 0 -> +92 = single(single(single(single(sum + 1.0) / single(n)) x
// tag real +796) x f1 + r) (the object's tag through 0x827CFF0C; n
// through std -16, recorded) (name unconfirmed).
H3_REPLACE_STORES(8235E918, object_spread_average_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, kObjects) + kDataOffset) + ((ctx.r3.u32 << 4) & 0x000FFFF0);
    uint32_t object = memory.Load32(header + 12);
    double lowest = Real(memory, kRealLowest), highest = Real(memory, kRealHighest);
    double maximum = lowest, minimum = highest, sum = Real(memory, kRealZero);
    double reference = Real(memory, object + 92);
    if (std::isnan(reference) || std::isnan(ctx.f1.f64))
        return std::nullopt;
    int32_t count = int32_t(memory.Load32(object + 13788));
    if (count > int32_t(kEntryCapacity))
        return std::nullopt;
    int64_t n = 0;
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = object + 1108 + uint32_t(i) * 60;
        if ((memory.Load8(entry + 46) & 1) == 0)
            continue;
        double value = Real(memory, entry);
        n++;
        double difference = Single(value - reference);
        sum = Single(difference + sum);
        if (std::isnan(value) || std::isnan(sum))
            return std::nullopt;
        if (!(maximum > value))
            maximum = value;
        if (minimum > value)
            minimum = value;
    }
    if (!(maximum == lowest))
    {
        n++;
        sum = Single(Single(maximum - reference) + sum);
    }
    if (memory.Load8(kSpreadFlag) != 0 && !(minimum == highest))
    {
        n++;
        sum = Single(Single(reference - minimum) + sum);
    }
    if (std::isnan(sum))
        return std::nullopt;
    if (n <= 0)
        return ctx.r3.u32;
    sum = Single(sum + Real(memory, kRealOne));
    uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(object) << 3) & 0x0007FFF8) + 4);
    double scale = Real(memory, tag + 796);
    memory.Store32(ctx.r1.u32 - 16, uint32_t(uint64_t(n) >> 32));
    memory.Store32(ctx.r1.u32 - 12, uint32_t(n));
    double average = Single(sum / Single(double(n)));
    double scaled = Single(average * scale);
    double result = Single(scaled * ctx.f1.f64 + reference);
    if (std::isnan(scale) || std::isnan(average) || std::isnan(scaled) || std::isnan(result))
        return std::nullopt;
    memory.Store32(object + 92, SingleBits(result));
    return ctx.r3.u32;
})
