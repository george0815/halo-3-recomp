// Object motion writers (docs/ROADMAP.md 6.4 simulation, objects): a
// three-phase motion profile integrated over a time step, a keyframe
// range interpolation into a pair of reals and a 64-byte record
// initializer fed from stack arguments, decompiled as H3_REPLACE_STORES
// (replace.h). Float steps follow the listings one single-precision
// rounding at a time (fmadds as the recompiler writes it: a * b + c in
// double, then rounded); NaN per `fcmpu` + branch sense. None of them
// calls anything. Names are guesses ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 11712: 0.5; - 2212 more: 0.0.
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealZero = 0x8202251C;
}

// motion_profile_advance(r3 profile, f1 time, f2 distance, f3 speed, r6
// out distance, r8 out speed) -> r3: the profile's byte +0 when nonzero
// (nothing integrated); else 0, or 1 when time is left after all three
// phases. Phases (each skipped when its duration is not above 0, the
// whole thing stopping once the time left is not above 0): +16 seconds at
// acceleration +12 (speed += a t, distance += (a t / 2 + speed) t), +20
// seconds cruising (distance += speed t), +28 seconds at acceleration +24;
// each phase runs for min(time left, its duration). *r6 / *r8 = distance
// / speed rounded to single (name unconfirmed).
H3_REPLACE_STORES(823243D8, motion_profile_advance, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t profile = ctx.r3.u32;
    double f0 = ctx.f1.f64, f10 = ctx.f2.f64, f11 = ctx.f3.f64;
    uint32_t r3 = objects::Load8(profile);
    auto finish = [&](uint32_t result) -> std::optional<uint32_t> {
        stores.Store32(ctx.r6.u32, objects::SingleBits(f10));
        stores.Store32(ctx.r8.u32, objects::SingleBits(f11));
        return result;
    };
    if (r3 != 0)
        return finish(r3);
    double zero = double(objects::LoadFloat(kRealZero));
    if (!(f0 > zero))
        return finish(0);
    double f9 = double(objects::LoadFloat(kRealHalf));
    double f13 = double(objects::LoadFloat(profile + 16));
    if (f13 > zero)
    {
        if (!(f0 > f13))
            f13 = f0;
        double f12 = double(objects::LoadFloat(profile + 12));
        f0 = Single(f0 - f13);
        f12 = Single(f12 * f13);
        f11 = Single(f12 + ctx.f3.f64);
        f12 = Single(f12 * f9 + ctx.f3.f64);
        f10 = Single(f12 * f13 + f10);
    }
    if (!(f0 > zero))
        return finish(0);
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
    f13 = double(objects::LoadFloat(profile + 28));
    if (f13 > zero)
    {
        if (!(f0 > f13))
            f13 = f0;
        double f12 = double(objects::LoadFloat(profile + 24));
        f0 = Single(f0 - f13);
        f12 = Single(f12 * f13);
        f9 = Single(f12 * f9 + f11);
        f11 = Single(f12 + f11);
        f10 = Single(f9 * f13 + f10);
    }
    if (!(f0 > zero))
        return finish(0);
    return finish(1);
})

// keyframe_range_interpolate(r3 owner, r4 id (s16 kind high, s16 index
// low), r5 out, f1 fraction) -> r3 as it came: kind 1 -> the 24-byte
// entry index of the owner's +32 table, kind 2 -> the 32-byte entry of
// its +44 table (other kinds: nothing); out +16 = single(single(+4 - +8)
// x f1 + +8), out +12 = its negation. Stores r4 in the caller's parameter
// area (stw r4,28(r1)) and reads its halves back: recorded (name
// unconfirmed).
H3_REPLACE_STORES(82253C90, keyframe_range_interpolate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t owner = ctx.r3.u32, id = ctx.r4.u32, out = ctx.r5.u32;
    stores.Store32(ctx.r1.u32 + 28, id);
    int32_t kind = int16_t(uint16_t(id >> 16));
    int32_t index = int16_t(uint16_t(id));
    uint32_t entry;
    if (kind == 1)
        entry = objects::Load32(owner + 32) + uint32_t(index) * 24;
    else if (kind == 2)
        entry = objects::Load32(owner + 44) + uint32_t(index) * 32;
    else
        return ctx.r3.u32;
    double low = double(objects::LoadFloat(entry + 8));
    double high = double(objects::LoadFloat(entry + 4));
    double range = Single(high - low);
    double value = Single(range * ctx.f1.f64 + low);
    stores.Store32(out + 16, objects::SingleBits(value));
    stores.Store32(out + 12, objects::SingleBits(ppc::Neg(value)));
    return ctx.r3.u32;
})

// record_64_initialize(r3 record, r4 byte, r5 byte, r6, r7, r8 s16, r9,
// r10, stack: u16 at 86(r1), points at 92(r1) / 100(r1), word at 108(r1),
// pair pointer at 116(r1)) -> r3 as it came: +0 r5, +1 r4, +2 0, +4 r6,
// +8 r7, +12 r8, +16 r9, +20 r10, +24 the u16, +28..+36 / +40..+48 the
// points, +52 the word, +56 / +57 / +58 0, +60 / +62 the pair's two u16s
// or -1 / -1 without one. Reads follow stores, in listing order, through
// an overlay (name unconfirmed).
H3_REPLACE_STORES(82107060, record_64_initialize, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store8(record + 0, uint8_t(ctx.r5.u32));
    memory.Store32(record + 4, ctx.r6.u32);
    memory.Store32(record + 8, ctx.r7.u32);
    memory.Store8(record + 1, uint8_t(ctx.r4.u32));
    uint16_t value86 = memory.Load16(sp + 86);
    memory.Store16(record + 2, 0);
    memory.Store16(record + 12, uint16_t(ctx.r8.u32));
    memory.Store32(record + 20, ctx.r10.u32);
    uint32_t first = memory.Load32(sp + 92);
    memory.Store32(record + 16, ctx.r9.u32);
    memory.Store16(record + 24, value86);
    uint32_t word108 = memory.Load32(sp + 108);
    uint32_t pair = memory.Load32(sp + 116);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(record + 28 + 4 * i, memory.Load32(first + 4 * i));
    uint32_t second = memory.Load32(sp + 100);
    memory.Store32(record + 40, memory.Load32(second + 0));
    memory.Store32(record + 44, memory.Load32(second + 4));
    uint32_t last = memory.Load32(second + 8);
    memory.Store32(record + 52, word108);
    memory.Store8(record + 56, 0);
    memory.Store8(record + 57, 0);
    memory.Store16(record + 58, 0);
    memory.Store32(record + 48, last);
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
