// Copying places from one record to another, and the average of what an object's parts do.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealLowest = 0x82022024;  // the lowest number there is
    constexpr uint32_t kRealHighest = 0x82021694;  // the largest number there is
    constexpr uint32_t kVectorZero = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kRecordDefault = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved
    constexpr uint32_t kHalfDefault = 0x827832DC;  // what is taken when there is none
    constexpr uint32_t kSpreadFlag = 0x8319A464;  // whether this is on
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is

    constexpr uint32_t kEntryCapacity = 211;  // 8235E918: 60-byte entries from +1108 up to the count at +13788

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    // Whether at most one of both numbers isn't one (NaN), and the result isn't a new NaN. Then it comes out just as
    // on the console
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

// Sets a record about how something is drawn or held back to the usual.
//   In:  r3 record; r4 1 its place, too
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822B1998, record_reset_with_default, {
    uint32_t record = ctx.r3.u32;
    bool full = (ctx.r4.u32 & 0xFF) != 0;
    StoreOverlay memory(stores);
    // These are always reset
    memory.Store16(record + 96, objects::Load16(kHalfDefault));
    uint8_t flags = memory.Load8(record + 99);
    memory.Store32(record + 112, FloatRegisterBits(objects::Load32(kRealZero)));
    memory.Store32(record + 88, 0xFFFFFFFF);
    memory.Store8(record + 99, uint8_t(flags & 0xFE));
    if (!full)
        return record;
    // And these only when the caller wants everything reset
    memory.Store32(record + 92, 0xFFFFFFFF);
    memory.Store32(record + 28, 0xFFFFFFFF);
    memory.Store32(record + 32, 0xFFFFFFFF);
    // A place: how large, three directions and a point (13 numbers)
    if (!Memcpy(memory, ctx.r1.u32, ctx.r3.u64 + 36, kRecordDefault, 52))
        return std::nullopt;
    return record + 36;
})

// Notes a new place for something, and how fast it moved from the old one.
//   In:  r3 record {+20 place, +60 its point, +72 velocity}; r5 new place (52 bytes); f1 how much time has passed
//   Out: r3 = record + 20
// (name unconfirmed)
H3_REPLACE_STORES(822B4FA8, record_copy_with_rate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, source = ctx.r5.u32;
    double time = ctx.f1.f64;
    if (std::isnan(time))
        return std::nullopt;
    // What the original function leaves on the stack
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store64(ctx.r1.u32 - 24, ctx.f31.u64);
    uint32_t sp = ctx.r1.u32 - 128;
    stores.Store32(sp, ctx.r1.u32);
    StoreOverlay memory(stores);
    uint32_t saved[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        // Keep the old point
        saved[i] = memory.Load32(record + 60 + 4 * i);
        memory.Store32(sp + 80 + 4 * i, saved[i]);
    }
    if (!Memcpy(memory, sp, ctx.r3.u64 + 20, source, 52))
        return std::nullopt;
    uint32_t out[3];
    // No time has passed: it doesn't move
    if (time == Real(memory, kRealZero))
    {
        for (uint32_t i = 0; i < 3; i++)
            out[i] = memory.Load32(kVectorZero + 4 * i);
    }
    else
    {
        // Way divided by time. (The original has it the other way round: old minus new)
        double scale = Single(Real(memory, kRealOne) / time);
        if (std::isnan(scale))
            return std::nullopt;
        // For x, y and z: the difference, times 1 / time. The result also stays on the stack, as in the original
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
    // Store the speed
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(record + 72 + 4 * i, out[i]);
    return record + 20;
})

// Brings a value of an object nearer to the average of its parts. The highest one counts twice, and in some cases the
// lowest as well.
//   In:  r3 object {+92 value, +1108 parts of 60 bytes, +13788 how many}; f1 how fast
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8235E918, object_spread_average_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    // Find the object, by the number in the lower half of its handle
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, kObjects) + kDataOffset) + ((ctx.r3.u32 << 4) & 0x000FFFF0);
    uint32_t object = memory.Load32(header + 12);
    // Begin with the extremes the wrong way round, so that the first number replaces both
    double lowest = Real(memory, kRealLowest), highest = Real(memory, kRealHighest);
    double maximum = lowest, minimum = highest, sum = Real(memory, kRealZero);
    double reference = Real(memory, object + 92);
    if (std::isnan(reference) || std::isnan(ctx.f1.f64))
        return std::nullopt;
    int32_t count = int32_t(memory.Load32(object + 13788));
    if (count > int32_t(kEntryCapacity))
        return std::nullopt;
    int64_t n = 0;
    // Go over all entries (60 bytes each)
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = object + 1108 + uint32_t(i) * 60;
        // This one doesn't count
        if ((memory.Load8(entry + 46) & 1) == 0)
            continue;
        double value = Real(memory, entry);
        n++;
        // Add up how far each is from the value, and note the highest and lowest
        double difference = Single(value - reference);
        sum = Single(difference + sum);
        if (std::isnan(value) || std::isnan(sum))
            return std::nullopt;
        if (!(maximum > value))
            maximum = value;
        if (minimum > value)
            minimum = value;
    }
    // Once more the highest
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
    // There were none
    if (n <= 0)
        return ctx.r3.u32;
    sum = Single(sum + Real(memory, kRealOne));
    uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(object) << 3) & 0x0007FFF8) + 4);
    double scale = Real(memory, tag + 796);
    // The original leaves its numbers on the stack; so do we
    memory.Store32(ctx.r1.u32 - 16, uint32_t(uint64_t(n) >> 32));
    memory.Store32(ctx.r1.u32 - 12, uint32_t(n));
    // The average, times how strong it is by definition and by the caller
    double average = Single(sum / Single(double(n)));
    double scaled = Single(average * scale);
    double result = Single(scaled * ctx.f1.f64 + reference);
    if (std::isnan(scale) || std::isnan(average) || std::isnan(scaled) || std::isnan(result))
        return std::nullopt;
    memory.Store32(object + 92, SingleBits(result));
    return ctx.r3.u32;
})
