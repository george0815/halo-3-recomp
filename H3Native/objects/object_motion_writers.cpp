// Movements in three phases, a value between two others, and filling in a record.
//
// These versions keep what they want to change in "stores", and it is written at the end. They round after each step like
// the original, so that the results are the same to the last bit.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
}

// Works out how far something is and how fast it goes after some time. It has three phases: getting faster, going
// evenly, getting slower.
//   In:  r3 movement {+0 done, +12 and +16 how fast it gets faster and for how long, +20 how long evenly, +24 and
//        +28 how fast it gets slower and for how long}; f1 time; f2 how far already; f3 speed at first; r6 and r8
//        where to put how far and how fast
//   Out: r3 = 1 when it is at the end, else 0
// (name unconfirmed)
H3_REPLACE_STORES(823243D8, motion_profile_advance, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t profile = ctx.r3.u32;
    double f0 = ctx.f1.f64, f10 = ctx.f2.f64, f11 = ctx.f3.f64;
    uint32_t r3 = objects::Load8(profile);
    // Hand out both
    auto finish = [&](uint32_t result) -> std::optional<uint32_t> {
        stores.Store32(ctx.r6.u32, objects::SingleBits(f10));
        stores.Store32(ctx.r8.u32, objects::SingleBits(f11));
        return result;
    };
    if (r3 != 0)
        return finish(r3);
    double zero = double(objects::LoadFloat(kRealZero));
    // There is no time left
    if (!(f0 > zero))
        return finish(0);
    double f9 = double(objects::LoadFloat(kRealHalf));
    double f13 = double(objects::LoadFloat(profile + 16));
    // First phase, for as long as there is time. As in the textbook: way = speed * t + a * t^2 / 2
    if (f13 > zero)
    {
        // At most until the end of this phase
        if (!(f0 > f13))
            f13 = f0;
        double f12 = double(objects::LoadFloat(profile + 12));
        // The time that is left after it
        f0 = Single(f0 - f13);
        f12 = Single(f12 * f13);
        f11 = Single(f12 + ctx.f3.f64);
        f12 = Single(f12 * f9 + ctx.f3.f64);
        f10 = Single(f12 * f13 + f10);
    }
    if (!(f0 > zero))
        return finish(0);
    // Second phase: way = speed * t
    f13 = double(objects::LoadFloat(profile + 20));
    if (f13 > zero)
    {
        if (!(f0 > f13))
            f13 = f0;
        f0 = Single(f0 - f13);
        f10 = Single(f13 * f11 + f10);
    }
    if (!(f0 > zero))
        return finish(0);
    // Third phase: like the first
    f13 = double(objects::LoadFloat(profile + 28));
    // If this phase takes any time at all: go on for that long, or for as much time as is left
    if (f13 > zero)
    {
        if (!(f0 > f13))
            f13 = f0;
        double f12 = double(objects::LoadFloat(profile + 24));
        // That much time is used up. Speed = speed + acceleration * time, and the way grows by the average speed *
        // time
        f0 = Single(f0 - f13);
        f12 = Single(f12 * f13);
        f9 = Single(f12 * f9 + f11);
        f11 = Single(f12 + f11);
        f10 = Single(f9 * f13 + f10);
    }
    // No time is left: it is still on its way. Else it has arrived
    if (!(f0 > zero))
        return finish(0);
    return finish(1);
})

// Gives a value between the least and the greatest of a setting.
//   In:  r3 owner {+32 and +44 two lists}; r4 which list (upper half) and which entry (lower half); r5 where to put
//        it {+12 with the other sign, +16}; f1 0 the least, 1 the greatest
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82253C90, keyframe_range_interpolate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t owner = ctx.r3.u32, id = ctx.r4.u32, out = ctx.r5.u32;
    // The original leaves this on the stack; so do we
    stores.Store32(ctx.r1.u32 + 28, id);
    int32_t kind = int16_t(uint16_t(id >> 16));
    int32_t index = int16_t(uint16_t(id));
    uint32_t entry;
    // The upper half says in which list, the lower half where in it
    if (kind == 1)
        entry = objects::Load32(owner + 32) + uint32_t(index) * 24;
    else if (kind == 2)
        entry = objects::Load32(owner + 44) + uint32_t(index) * 32;
    else
        return ctx.r3.u32;
    // That part of the way from one to the other
    double low = double(objects::LoadFloat(entry + 8));
    double high = double(objects::LoadFloat(entry + 4));
    double range = Single(high - low);
    double value = Single(range * ctx.f1.f64 + low);
    stores.Store32(out + 16, objects::SingleBits(value));
    stores.Store32(out + 12, objects::SingleBits(ppc::Neg(value)));
    return ctx.r3.u32;
})

// Fills in a record about something that is to be done to an object.
//   In:  r3 record (64 bytes); r4 to r10 and five more over the stack: what goes in
//   Out: r3 as it came
// (name unconfirmed: what it is for isn't known)
H3_REPLACE_STORES(82107060, record_64_initialize, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store8(record + 0, uint8_t(ctx.r5.u32));
    memory.Store32(record + 4, ctx.r6.u32);
    memory.Store32(record + 8, ctx.r7.u32);
    memory.Store8(record + 1, uint8_t(ctx.r4.u32));
    // The function has more arguments than registers; the rest go over the stack
    uint16_t value86 = memory.Load16(sp + 86);
    memory.Store16(record + 2, 0);
    memory.Store16(record + 12, uint16_t(ctx.r8.u32));
    memory.Store32(record + 20, ctx.r10.u32);
    // Two points (three numbers each)
    uint32_t first = memory.Load32(sp + 92);
    memory.Store32(record + 16, ctx.r9.u32);
    memory.Store16(record + 24, value86);
    uint32_t word108 = memory.Load32(sp + 108);
    uint32_t pair = memory.Load32(sp + 116);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(record + 28 + 4 * i, memory.Load32(first + 4 * i));
    // The second one, in the same way
    uint32_t second = memory.Load32(sp + 100);
    memory.Store32(record + 40, memory.Load32(second + 0));
    memory.Store32(record + 44, memory.Load32(second + 4));
    uint32_t last = memory.Load32(second + 8);
    memory.Store32(record + 52, word108);
    // And the rest begins at 0
    memory.Store8(record + 56, 0);
    memory.Store8(record + 57, 0);
    memory.Store16(record + 58, 0);
    memory.Store32(record + 48, last);
    // Where in the level it is, if somebody knows
    if (pair == 0)
    {
        memory.Store16(record + 60, 0xFFFF);
        memory.Store16(record + 62, 0xFFFF);
        return ctx.r3.u32;
    }
    memory.Store16(record + 60, memory.Load16(pair + 0));
    memory.Store16(record + 62, memory.Load16(pair + 2));
    return ctx.r3.u32;
})
