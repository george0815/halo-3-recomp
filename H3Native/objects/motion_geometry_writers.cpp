// Motion geometry writers (docs/ROADMAP.md 6.4 simulation): the tangent
// directions from a point to a circle, a direction toward a point scaled
// by time and clamped to a speed, and a keyframe position / delta pair,
// decompiled as H3_REPLACE_STORES (replace.h). Float steps follow the
// listings one single-precision rounding at a time (fmadds / fnmsubs as
// the recompiler writes them: the double expression, then rounded); NaN
// per `fcmpu` + branch sense; operand order kept. None of them calls
// anything. Float natives with arithmetic decline when the host is in
// flush mode (ppc::FlushModeOn) and for non-finite inputs (two NaN
// operands propagate in host order). Reads that follow a store go through
// a StoreOverlay. 822FCF70 saves r29-r31 and LR (__savegprlr_29):
// recorded; the others are frameless and stack-free. Names are guesses
// ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 9500: 0.0; + 9200 more: 1e-4; 0x8202251C
    // - 800: 1.0. lis -32256 (0x82000000) + 2684: 0.00390625. lis -32253
    // (0x82030000) + 10552: -1.0. lis -32252 (0x82040000) - 21872: (0, 0,
    // 0).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealMargin = 0x82000A7C;
    constexpr uint32_t kRealMinusOne = 0x82032938;
    constexpr uint32_t kZeroVector = 0x8203AA90;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    bool Finite(std::initializer_list<double> values)
    {
        for (double v : values)
            if (!std::isfinite(v))
                return false;
        return true;
    }

    // At most one NaN and every other value finite with |x| <= 1e4.
    bool Bounded(std::initializer_list<double> values)
    {
        int nans = 0;
        for (double v : values)
        {
            if (std::isnan(v))
                nans++;
            else if (!(ppc::Abs(v) <= 1e4))
                return false;
        }
        return nans <= 1;
    }

    // __savegprlr_N: rN .. r31 at -8 x (33 - N) .. -16 from the caller's
    // r1, LR (r12) at -8.
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }
}

// circle_tangent_directions(r3 circles, r4 index (s16), r5 point, f1
// extra radius, r7 / r8 out 2d directions, r9 out distance) -> r3 as it
// came. Circle = r3 + 20 index + 12 (+8 / +12 center x / y, +16 radius);
// d = center - point (2d), l = single(sqrt(dx^2 + dy^2)). |l| below 1e-4
// (0x8202490C) or l not above 0.0 (NaN included): *r7 = (0, -1), *r8 =
// (0, 1), *r9 = 0.0. Else u = d / l (x single(1 / l)), s = single(single(
// radius + f1) + 0.00390625) / l capped at 1.0 (`ble`: NaN not capped), c
// = sqrt(1 - s^2): *r9 = c l, *r7 = (c ux + s uy, c uy - s ux), *r8 = (c ux
// - s uy, c uy + s ux) as fnmsubs / fmadds (name unconfirmed).
H3_REPLACE_STORES(820D0980, circle_tangent_directions, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t circle = ctx.r3.u32 + uint32_t(int32_t(int16_t(ctx.r4.u32))) * 20 + 12;
    uint32_t point = ctx.r5.u32;
    uint32_t left = ctx.r7.u32, right = ctx.r8.u32, distance = ctx.r9.u32;
    double px = Real(point + 0), py = Real(point + 4);
    double cx = Real(circle + 8), cy = Real(circle + 12), radius = Real(circle + 16);
    if (!Finite({ px, py, cx, cy, radius, ctx.f1.f64 }))
        return std::nullopt;
    double f10 = Single(cy - py);
    double f11 = Single(cx - px);
    double zero = Real(kRealZero);
    double f0 = Single(f10 * f10);
    f0 = Single(f11 * f11 + f0);
    double f12 = Single(std::sqrt(f0));
    double one = Real(kRealOne);
    bool degenerate = ppc::Abs(f12) < Real(kRealEpsilon);
    if (!degenerate)
    {
        f0 = Single(one / f12);
        f11 = Single(f0 * f11);
        f10 = Single(f0 * f10);
        degenerate = !(f12 > zero);
    }
    if (degenerate)
    {
        stores.Store32(left + 0, SingleBits(zero));
        stores.Store32(distance, SingleBits(zero));
        stores.Store32(left + 4, SingleBits(Real(kRealMinusOne)));
        stores.Store32(right + 0, SingleBits(zero));
        stores.Store32(right + 4, SingleBits(one));
        return ctx.r3.u32;
    }
    double f8 = Single(radius + ctx.f1.f64);
    double f9 = Single(f8 + Real(kRealMargin));
    f0 = Single(f9 * f0);
    if (f0 > one)
        f0 = one;
    double f13 = Single(ppc::Fnmsub(f0, f0, one));
    f9 = ppc::Neg(f0);
    f13 = Single(std::sqrt(f13));
    f8 = Single(f13 * f11);
    double f7 = Single(f13 * f10);
    f13 = Single(f13 * f12);
    stores.Store32(distance, SingleBits(f13));
    stores.Store32(left + 0, SingleBits(Single(ppc::Fnmsub(f9, f10, f8))));
    stores.Store32(left + 4, SingleBits(Single(f9 * f11 + f7)));
    stores.Store32(right + 0, SingleBits(Single(ppc::Fnmsub(f0, f10, f8))));
    stores.Store32(right + 4, SingleBits(Single(f0 * f11 + f7)));
    return ctx.r3.u32;
})

// vector_toward_point_clamped(r3 from, r4 to, f1, f2 speed, f3 time, r7
// out) -> r3 = out: out = (to - from) x single(1 / time). When dot(out,
// to) is above 1e-4, speed = single(single(single(dot^2 / |out|^2) /
// |to|^2) x (f1 - speed) + speed). When |out|^2 is above speed^2 (`blelr`:
// NaN leaves it), out x= single(speed / single(sqrt(|out|^2))) (name
// unconfirmed).
H3_REPLACE_STORES(82366700, vector_toward_point_clamped, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r7.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    // Recorded calls pass a NaN from +8; one NaN input meets only finite
    // operands (bounded inputs: no overflow, no 0 / 0), so its bits come
    // out as the original's. Two NaNs or infinities: declined.
    if (!(ppc::Abs(f3) >= 1e-4) || !(ppc::Abs(f3) <= 1e4) || !Bounded({ f1, f2, Real(from + 0), Real(from + 4), Real(from + 8),
                                                                  Real(to + 0), Real(to + 4), Real(to + 8) }))
        return std::nullopt;
    StoreOverlay memory(stores);
    double f12 = Real(memory, from + 0);
    double f13 = Single(Real(kRealOne) / f3);
    for (uint32_t o = 0; o < 12; o += 4)
    {
        if (o != 0)
            f12 = Real(memory, from + o);
        memory.Store32(out + o, SingleBits(Single(Real(memory, to + o) - f12)));
    }
    double f0 = Real(memory, out + 0);
    double f11 = Real(memory, out + 4);
    f12 = Single(f0 * f13);
    double f10 = Real(memory, out + 8);
    f0 = Single(f11 * f13);
    memory.Store32(out + 0, SingleBits(f12));
    f13 = Single(f10 * f13);
    memory.Store32(out + 4, SingleBits(f0));
    memory.Store32(out + 8, SingleBits(f13));
    f11 = Real(memory, to + 0);
    f10 = Real(memory, to + 4);
    double f9 = Real(memory, to + 8);
    double f8 = Single(f12 * f11);
    f10 = Single(f10 * f0 + f8);
    f10 = Single(f9 * f13 + f10);
    if (f10 > Real(kRealEpsilon))
    {
        double f7 = Single(f0 * f0);
        f8 = Real(memory, to + 8);
        f10 = Single(f10 * f10);
        f9 = Real(memory, to + 4);
        double f6 = Single(f1 - f2);
        f7 = Single(f13 * f13 + f7);
        f12 = Single(f12 * f12 + f7);
        f12 = Single(f10 / f12);
        f10 = Single(f8 * f8);
        f10 = Single(f9 * f9 + f10);
        f11 = Single(f11 * f11 + f10);
        f12 = Single(f12 / f11);
        f2 = Single(f12 * f6 + f2);
    }
    f12 = Single(f0 * f0);
    f11 = Real(memory, out + 0);
    f10 = Single(f2 * f2);
    f12 = Single(f13 * f13 + f12);
    f12 = Single(f11 * f11 + f12);
    if (!(f12 > f10))
        return out;
    f12 = Single(std::sqrt(f12));
    f12 = Single(f2 / f12);
    memory.Store32(out + 4, SingleBits(Single(f0 * f12)));
    memory.Store32(out + 0, SingleBits(Single(f11 * f12)));
    memory.Store32(out + 8, SingleBits(Single(f13 * f12)));
    return out;
})

// keyframe_position_and_delta(r3 track, r4 index, r5 out position, r6
// out delta) -> r3 as it came: both outputs = (0, 0, 0) (0x8203AA90).
// Header = track +4; its u16 +4 zero -> done. Else key = track +0 +
// header +12 + s16 +2 + s16 +6 + s8 +1 + s8 +0 + 12 index: position = its
// three words; when index + 1 is below the track's s16 +10, delta = next
// key - key (fsubs each). __savegprlr_29: recorded (name unconfirmed).
H3_REPLACE_STORES(822FCF70, keyframe_position_and_delta, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t track = ctx.r3.u32, position = ctx.r5.u32, delta = ctx.r6.u32;
    int32_t index = ctx.r4.s32;
    SaveGprLr(stores, ctx, 29);
    StoreOverlay memory(stores);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(position + o, memory.Load32(kZeroVector + o));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(delta + o, memory.Load32(kZeroVector + o));
    uint32_t header = memory.Load32(track + 4);
    if (memory.Load16(header + 4) == 0)
        return track;
    uint32_t key = uint32_t(int32_t(int16_t(memory.Load16(header + 6)))) + uint32_t(int32_t(int16_t(memory.Load16(header + 2))));
    key += uint32_t(int32_t(int8_t(memory.Load8(header + 1))));
    key += memory.Load32(header + 12);
    key += uint32_t(int32_t(int8_t(memory.Load8(header + 0))));
    key += memory.Load32(track + 0);
    key += uint32_t(index) * 12;
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(position + o, memory.Load32(key + o));
    if (!(int32_t(uint32_t(index) + 1) < int32_t(int16_t(memory.Load16(track + 10)))))
        return track;
    double values[6];
    for (int i = 0; i < 6; i++)
        values[i] = Real(memory, key + 4 * uint32_t(i));
    if (!Finite({ values[0], values[1], values[2], values[3], values[4], values[5] }))
        return std::nullopt;
    double f13 = Real(memory, key + 0);
    double f0 = Real(memory, key + 12);
    memory.Store32(delta + 0, SingleBits(Single(f0 - f13)));
    f13 = Real(memory, key + 4);
    f0 = Real(memory, key + 16);
    memory.Store32(delta + 4, SingleBits(Single(f0 - f13)));
    f0 = Real(memory, key + 20);
    f13 = Real(memory, key + 8);
    memory.Store32(delta + 8, SingleBits(Single(f0 - f13)));
    return track;
})
