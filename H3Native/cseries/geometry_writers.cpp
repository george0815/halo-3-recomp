// Geometry helpers that write their results (docs/ROADMAP.md 6.2,
// cseries: math; addresses 8209E-822B7): a segment clipped against an
// axis-aligned box (its pure leaf 8209E400, real_rectangle3d_contains_point
// (an H3_REPLACE_INT native), inlined), a point projected into a
// triangle's barycentric coordinates on its dominant plane, and a value
// moved toward a target under speed / acceleration limits with optional
// wrapping, and a tracked object's squared distance to a point (82133A60,
// inlining 8209A080 object_get_origin and its 820ADE58 transform as that
// native computes them), decompiled as H3_REPLACE_STORES (_FLOAT for
// 822B7C90, whose callers read f1). Float steps follow the listings one single-precision
// rounding at a time (fmadds / fmsubs / fnmsubs as the recompiler writes
// them: computed in double, rounded once), branch senses as recompiled
// (NaN per `fcmpu` + branch). All decline in flush mode
// (ppc::FlushModeOn) and when any input or intermediate is NaN (Batch
// 30's rule: without a NaN every step is plain IEEE arithmetic and the
// result can't depend on host operand order). Frames, red-zone saves and
// spills are recorded. Names are guesses ("name unconfirmed").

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
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0), + 8700 =
    // 0x820221FC (1.0), + 11712 = 0x82022DC0 (0.5), + 16200 = 0x820242D8
    // (2.0, 0x8202251C + 7612), + 18700 = 0x8202490C (1e-4); lis -32140
    // (0x82740000) - 24124 = 0x8273A1C4 (-1e-4 in data: read from memory);
    // lis -32252 (0x82040000) - 21712 = 0x8203AB30 (six s16 triples: the
    // two in-plane axes per dominant axis x 2 + normal sign).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kRealTolerance = 0x8202490C;
    constexpr uint32_t kTriangleEpsilon = 0x8273A1C4;
    constexpr uint32_t kPlaneAxes = 0x8203AB30;

    double Real(const StoreOverlay& memory, uint32_t address)
    {
        uint32_t bits = memory.Load32(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    }

    // Tracks NaN in inputs and intermediates (Batch 30's decline rule).
    struct NanWatch
    {
        bool seen = false;
        double operator()(double value)
        {
            if (std::isnan(value))
                seen = true;
            return value;
        }
    };

    // 8209E400 real_rectangle3d_contains_point(point, bounds (x0, x1, y0,
    // y1, z0, z1)): per axis !(p < lo) && !(p > hi).
    bool BoundsContain(const StoreOverlay& memory, uint32_t point, uint32_t bounds)
    {
        for (uint32_t i = 0; i < 3; i++)
        {
            double p = Real(memory, point + 4 * i);
            if (p < Real(memory, bounds + 8 * i) || p > Real(memory, bounds + 8 * i + 4))
                return false;
        }
        return true;
    }
}

// segment_clip_to_bounds(r3 bounds (x0, x1, y0, y1, z0, z1), r4 point, r5
// delta, f1 length, r7 enter out, r8 exit out) -> bool: LR, r31 at -16
// and the 112-byte frame recorded. The point and point + delta x f1
// (fmadds, stored at frame +80..+88) both inside -> *enter = 0.0, *exit =
// f1, 1. Else per axis (stopping at the first failure) with enter = 0.0,
// exit = f1: |d| < 1e-4 fails when p < lo or p > hi; else t = (lo - p) x
// single(1 / d), (hi - p) x the same, ordered by d > 0.0 (NaN: as d <=
// 0), enter = max, exit = min (`bge` / `ble` keep), failing when enter >
// exit. *enter, *exit stored either way; r3 = the result (name
// unconfirmed).
H3_REPLACE_STORES(8209E280, segment_clip_to_bounds, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t bounds = ctx.r3.u32, point = ctx.r4.u32, delta = ctx.r5.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    NanWatch watch;
    double f1 = watch(ctx.f1.f64);
    for (uint32_t i = 0; i < 3; i++)
    {
        watch(Real(memory, point + 4 * i));
        watch(Real(memory, delta + 4 * i));
        watch(Real(memory, bounds + 8 * i));
        watch(Real(memory, bounds + 8 * i + 4));
    }
    if (watch.seen)
        return std::nullopt;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, ctx.r31.u32);
    uint32_t frame = sp - 112;
    memory.Store32(frame, sp);
    double zero = Real(memory, kRealZero);
    if (BoundsContain(memory, point, bounds))
    {
        for (uint32_t i = 0; i < 3; i++)
        {
            double end = watch(Single(Real(memory, delta + 4 * i) * f1 + Real(memory, point + 4 * i)));
            memory.Store32(frame + 80 + 4 * i, SingleBits(end));
        }
        if (watch.seen)
            return std::nullopt;
        if (BoundsContain(memory, frame + 80, bounds))
        {
            memory.Store32(ctx.r7.u32, SingleBits(zero));
            memory.Store32(ctx.r8.u32, SingleBits(f1));
            return 1u;
        }
    }
    double tolerance = Real(memory, kRealTolerance), one = Real(memory, kRealOne);
    double enter = zero, exit = f1;
    uint32_t inside = 1;
    for (uint32_t i = 0; i < 3 && inside != 0; i++)
    {
        double d = Real(memory, delta + 4 * i);
        double p = Real(memory, point + 4 * i);
        double lo = Real(memory, bounds + 8 * i), hi = Real(memory, bounds + 8 * i + 4);
        if (ppc::Abs(d) < tolerance)
        {
            if (p < lo || p > hi)
                inside = 0;
            continue;
        }
        double inverse = watch(Single(one / d));
        double tLow = watch(Single(watch(Single(lo - p)) * inverse));
        double tHigh = watch(Single(watch(Single(hi - p)) * inverse));
        double first = d > zero ? tLow : tHigh, second = d > zero ? tHigh : tLow;
        if (enter < first)
            enter = first;
        if (exit > second)
            exit = second;
        if (enter > exit)
            inside = 0;
    }
    if (watch.seen)
        return std::nullopt;
    memory.Store32(ctx.r7.u32, SingleBits(enter));
    memory.Store32(ctx.r8.u32, SingleBits(exit));
    return inside;
})

// triangle_point_barycentric(r3 point, r4 / r5 / r6 corners a / b / c, r7
// u out, r8 v out) -> f1: r30 / r31 / f31 saved at -16 / -8 / -24 and the
// work vectors in the red zone recorded (w = p - a at -80, e1 = b - a at
// -96, e2 = c - a at -64, normal (e2z e1y - e2y e1z, e1z e2x - e2z e1x,
// e2y e1x - e1y e2x) at -48). The dominant normal axis (z unless |z| < |y|
// or |x|; then x if |y| < |x|, else y) and the sign (> 0.0) pick the two
// in-plane axes (i, j) from 0x8203AB30. det1 = w_j e1_i - e1_j w_i, det2 =
// e2_j w_i - w_j e2_i, D = e2_j e1_i - e2_i e1_j; f1 = the smallest of
// det1, det2, D - (det1 + det2) as compared (`ble`); det1 and det2 above
// the epsilon (0x8273A1C4), D >= eps and > 1e-4 (or below eps), det1 +
// det2 <= D + 1e-4 -> *u = det2 / D, *v = det1 / D (x single(1 / D));
// else both 0.0. r3 is left as it came (the original leaves its red-zone
// address -96; no caller reads it) (name unconfirmed).
H3_REPLACE_STORES_FLOAT(822B7C90, triangle_point_barycentric, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t p = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, sp = ctx.r1.u32;
    stores.Store64(sp - 16, ctx.r30.u64);
    stores.Store64(sp - 8, ctx.r31.u64);
    stores.Store64(sp - 24, ctx.f31.u64);
    StoreOverlay memory(stores);
    NanWatch watch;
    auto in = [&](uint32_t address) { return watch(Real(memory, address)); };
    auto single = [&](double value) { return watch(Single(value)); };
    double ax = in(a + 0), ay = in(a + 4), az = in(a + 8);
    double e1x = single(in(b + 0) - ax), e1y = single(in(b + 4) - ay), e1z = single(in(b + 8) - az);
    double e2x = single(in(c + 0) - ax), e2y = single(in(c + 4) - ay), e2z = single(in(c + 8) - az);
    double wx = single(in(p + 0) - ax), wy = single(in(p + 4) - ay), wz = single(in(p + 8) - az);
    double f2 = single(e2z * e1x), f1 = single(e1y * e2x), f31 = single(e2y * e1z);
    double ny = single(e1z * e2x - f2), nz = single(e2y * e1x - f1), nx = single(e2z * e1y - f31);
    if (watch.seen)
        return std::nullopt;
    auto store = [&](uint32_t at, double value) { memory.Store32(sp - at, SingleBits(value)); };
    store(80, wx);
    store(76, wy);
    store(72, wz);
    store(96, e1x);
    store(92, e1y);
    store(88, e1z);
    store(64, e2x);
    store(60, e2y);
    store(56, e2z);
    store(44, ny);
    store(40, nz);
    store(48, nx);
    double absY = ppc::Abs(ny), absZ = ppc::Abs(nz), absX = ppc::Abs(nx);
    int32_t axis = 2;
    if (absZ < absY || absZ < absX)
        axis = absY < absX ? 0 : 1;
    double zero = Real(memory, kRealZero);
    uint32_t sign = Real(memory, sp - 48 + 4 * uint32_t(axis)) > zero ? 1 : 0;
    uint32_t entry = kPlaneAxes + 6 * (uint32_t(axis) * 2 + sign);
    uint32_t i = uint32_t(int32_t(int16_t(memory.Load16(entry + 0)))) << 2;
    uint32_t j = uint32_t(int32_t(int16_t(memory.Load16(entry + 2)))) << 2;
    double epsilon = in(kTriangleEpsilon);
    double wi = Real(memory, sp - 80 + i), wj = Real(memory, sp - 80 + j);
    double e1i = Real(memory, sp - 96 + i), e1j = Real(memory, sp - 96 + j);
    double e2i = Real(memory, sp - 64 + i), e2j = Real(memory, sp - 64 + j);
    double det1 = single(wj * e1i - single(e1j * wi));
    double result = det1;
    uint32_t zeroBits = FloatRegisterBits(memory.Load32(kRealZero));
    auto fail = [&]() -> std::optional<float> {
        if (watch.seen)
            return std::nullopt;
        memory.Store32(ctx.r7.u32, zeroBits);
        memory.Store32(ctx.r8.u32, zeroBits);
        return float(result);
    };
    if (!(det1 > epsilon))
        return fail();
    double det2 = single(e2j * wi - single(wj * e2i));
    if (det1 > det2)
        result = det2;
    if (!(det2 > epsilon))
        return fail();
    double sum = single(det2 + det1);
    double d = single(e2j * e1i - single(e2i * e1j));
    double rest = single(d - sum);
    if (result > rest)
        result = rest;
    double tolerance = Real(memory, kRealTolerance);
    if (!(d < epsilon) && !(d > tolerance))
        return fail();
    if (sum > single(d + tolerance))
        return fail();
    double inverse = single(Real(memory, kRealOne) / d);
    double u = single(inverse * det2), v = single(inverse * det1);
    if (watch.seen)
        return std::nullopt;
    memory.Store32(ctx.r7.u32, SingleBits(u));
    memory.Store32(ctx.r8.u32, SingleBits(v));
    return float(result);
})

// value_approach_target(r3 position, r4 velocity, f1 target, f2 time
// step, f3 acceleration, f4 maximum speed, f5 minimum (the range is
// [f5, 1.0]); the byte at the caller's +87 wraps) -> bool: f31 saved at
// -8 (recorded). distance = target - position, wrapped into half the
// range when the byte is set (`ble` / `bge`). Close enough (|velocity x
// f2 - distance| <= min(a f2^2, v f2 x f4)) -> velocity = 0.0, position =
// target clamped to the range, 1. Else speed = sqrt(2 a |distance|) when
// below f4^2 (else f4), signed as the distance; dv = (speed - velocity) /
// f2, limited to +-f3 (the sign through std -16 / fcfid, recorded);
// velocity += dv f2; position += (velocity + dv f2 / 2) f2 (wrapped into
// the range), clamped (`bge` / `ble`); 0 (name unconfirmed).
H3_REPLACE_STORES(8211A078, value_approach_target, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t position = ctx.r3.u32, velocity = ctx.r4.u32, sp = ctx.r1.u32;
    stores.Store64(sp - 8, ctx.f31.u64);
    StoreOverlay memory(stores);
    NanWatch watch;
    auto single = [&](double value) { return watch(Single(value)); };
    double target = watch(ctx.f1.f64), f2 = watch(ctx.f2.f64), f3 = watch(ctx.f3.f64), f4 = watch(ctx.f4.f64), f5 = watch(ctx.f5.f64);
    bool wrap = memory.Load8(sp + 87) != 0;
    double v = watch(Real(memory, velocity)), p = watch(Real(memory, position));
    double two = Real(memory, kRealTwo), one = Real(memory, kRealOne), half = Real(memory, kRealHalf);
    double zero = Real(memory, kRealZero);
    double f9 = single(f4 * f4);
    double distance = single(target - p);
    if (wrap)
    {
        double halfRange = single(single(one - f5) * half);
        if (distance > halfRange)
            distance = single(-(halfRange * two - distance));
        else if (distance < ppc::Neg(halfRange))
            distance = single(halfRange * two + distance);
    }
    double f12 = single(f2 * f2);
    double limit = single(f2 * f4);
    double f31 = single(f12 * f3);
    if (!(f31 > limit))
        limit = single(f12 * f3);
    double miss = ppc::Abs(single(-(v * f2 - distance)));
    if (watch.seen)
        return std::nullopt;
    uint32_t zeroBits = SingleBits(zero);
    if (!(miss > limit))
    {
        double at = target;
        if (target < f5)
            at = f5;
        else if (target > one)
            at = one;
        memory.Store32(velocity, zeroBits);
        memory.Store32(position, SingleBits(at));
        return 1u;
    }
    double speed = f4;
    double square = single(single(ppc::Abs(distance) * f3) * two);
    if (square < f9)
        speed = single(std::sqrt(square));
    if (distance < zero)
        speed = ppc::Neg(speed);
    double dv = single(single(speed - v) / f2);
    if (ppc::Abs(dv) > f3)
    {
        int64_t sign = dv == zero ? 0 : (dv < zero ? -1 : 1);
        memory.Store32(sp - 16, uint32_t(uint64_t(sign) >> 32));
        memory.Store32(sp - 12, uint32_t(uint64_t(sign)));
        dv = single(Single(double(sign)) * f3);
    }
    dv = single(dv * f2);
    double newVelocity = single(dv + v);
    double moved = single(dv * half + newVelocity);
    moved = single(moved * f2 + p);
    if (wrap)
    {
        if (moved < f5)
            moved = single(single(one - f5) + moved);
        else if (moved > one)
            moved = single(moved - single(one - f5));
    }
    if (watch.seen)
        return std::nullopt;
    if (moved < f5)
        moved = f5;
    else if (moved > one)
        moved = one;
    memory.Store32(velocity, SingleBits(newVelocity));
    memory.Store32(position, SingleBits(moved));
    return 0u;
})

// tracked_object_distance_update(r3 table, r4 index, r5 point) -> frame
// +80 (8209A080's out, as the original leaves r3): LR and the 112-byte
// frame recorded, and 8209A080's (LR 0x82133A90, back chain) below it.
// entry = table + 12 index: 8209A080(entry +0 object, frame +80) (data
// +84 copied as words without a parent (+16 NONE), else transformed by
// the parent's node matrix as its native does); entry +4 = single((p.y -
// o.y)^2 + single((p.x - o.x)^2 + single((p.z - o.z)^2))); entry +8
// decremented when above 0 (signed) (name unconfirmed).
H3_REPLACE_STORES(82133A60, tracked_object_distance_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112, point = ctx.r5.u32;
    uint32_t entry = ctx.r3.u32 + ((((ctx.r4.u32 << 1) & 0xFFFFFFFE) + ctx.r4.u32) << 2);
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t object = memory.Load32(entry + 0);
    memory.Store32(frame - 8, 0x82133A90);
    memory.Store32(frame - 96, frame);
    uint32_t out = frame + 80;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t parent = memory.Load32(data + 16);
    uint32_t origin = data + 84;
    NanWatch watch;
    if (parent == 0xFFFFFFFF)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, memory.Load32(origin + i));
    }
    else
    {
        uint32_t parentData = objects::ObjectData(ctx, parent);
        uint32_t m = parentData +
            uint32_t(int32_t(int16_t(memory.Load16(parentData + 316))) + int32_t(int8_t(memory.Load8(data + 20))) * 52);
        double y = Real(memory, origin + 4), z = Real(memory, origin + 8), x = Real(memory, origin + 0);
        double scale = Real(memory, m + 0);
        y = Single(y * scale);
        z = Single(z * scale);
        x = Single(x * scale);
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double v = Single(Real(memory, m + 16 + o) * y);
            v = Single(Real(memory, m + 28 + o) * z + v);
            v = Single(Real(memory, m + 4 + o) * x + v);
            v = watch(Single(v + Real(memory, m + 40 + o)));
            memory.Store32(out + o, SingleBits(v));
        }
    }
    double ox = watch(Real(memory, out + 0)), oy = watch(Real(memory, out + 4)), oz = watch(Real(memory, out + 8));
    double dx = watch(Single(watch(Real(memory, point + 0)) - ox));
    double dz = watch(Single(watch(Real(memory, point + 8)) - oz));
    double dy = watch(Single(watch(Real(memory, point + 4)) - oy));
    double sum = watch(Single(dz * dz));
    sum = watch(Single(dx * dx + sum));
    sum = watch(Single(dy * dy + sum));
    if (watch.seen)
        return std::nullopt;
    int32_t count = int32_t(memory.Load32(entry + 8));
    memory.Store32(entry + 4, SingleBits(sum));
    if (count > 0)
        memory.Store32(entry + 8, uint32_t(count - 1));
    return out;
})

// sphere_touches_polygon(r3 polygon (+4 plane index, +8 .. +16 center, +20
// radius, s32 +28 count, +32 points of 12 bytes), r4 planes owner (+16
// 16-byte planes), r5 point, f1 radius) -> 1 when the sphere touches it:
// d = n . p - plane +12 (n.y p.y, + n.x p.x, + n.z p.z) with |d| below f1
// (`bge`: NaN fails) and |center - p|^2 below (+20 + f1)^2; dominant axis
// (|z| >= |y| and |x| -> 2, else |y| >= |x| -> 1, else 0; NaN as the
// recompiled compares) and its sign (> 0.0) pick the two in-plane axes
// (0x8203AB30 s16 triples); frame +16 = p - n d (fmadds); the projected
// point and each polygon point's two axes (frame +32 + 8 i, lfs / stfs)
// in 2D; r^2 = (sqrt(f1^2 - d^2))^2; any edge with a nonzero length whose
// cross (q - a) x (b - a) is positive and whose square exceeds len^2 r^2
// -> 0. std r31 and the 1072-byte frame recorded; counts above 130 (past
// the frame) decline, as does a NaN projected point (name unconfirmed).
H3_REPLACE_STORES(82229758, sphere_touches_polygon, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t polygon = ctx.r3.u32, point = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 1072;
    double radius = ctx.f1.f64;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 4, uint32_t(ctx.r31.u64));
    memory.Store32(frame, sp);
    double py = Real(memory, point + 4), px = Real(memory, point + 0), pz = Real(memory, point + 8);
    uint32_t plane = memory.Load32(ctx.r4.u32 + 16) + (memory.Load32(polygon + 4) << 4);
    double ny = Real(memory, plane + 4), nx = Real(memory, plane + 0), nz = Real(memory, plane + 8);
    double dot = Single(py * ny);
    dot = Single(px * nx + dot);
    dot = Single(pz * nz + dot);
    double d = Single(dot - Real(memory, plane + 12));
    if (!(std::fabs(d) < radius))
        return 0u;
    double dy = Single(Real(memory, polygon + 12) - py);
    double dz = Single(Real(memory, polygon + 16) - pz);
    double reach = Single(Real(memory, polygon + 20) + radius);
    double dx = Single(Real(memory, polygon + 8) - px);
    double squared = Single(dy * dy);
    reach = Single(reach * reach);
    squared = Single(dz * dz + squared);
    squared = Single(dx * dx + squared);
    if (!(squared < reach))
        return 0u;
    double ay = std::fabs(ny), az = std::fabs(nz), ax = std::fabs(nx);
    int32_t axis;
    if (!(az < ay) && !(az < ax))
        axis = 2;
    else
        axis = (ay < ax) ? 0 : 1;
    double zero = double(objects::LoadFloat(kRealZero));
    int32_t positive = Real(memory, plane + 4 * uint32_t(axis)) > zero ? 1 : 0;
    double negative = -d;
    double qx = Single(nx * negative + px), qy = Single(ny * negative + py), qz = Single(nz * negative + pz);
    if (std::isnan(qx) || std::isnan(qy) || std::isnan(qz))
        return std::nullopt;
    memory.Store32(frame + 16, SingleBits(qx));
    memory.Store32(frame + 20, SingleBits(qy));
    memory.Store32(frame + 24, SingleBits(qz));
    uint32_t triple = uint32_t(axis * 2 + positive) * 6;
    uint32_t first = uint32_t(int32_t(int16_t(memory.Load16(kPlaneAxes + triple)))) << 2;
    uint32_t second = uint32_t(int32_t(int16_t(memory.Load16(kPlaneAxes + triple + 2)))) << 2;
    double qa = Real(memory, frame + 16 + first), qb = Real(memory, frame + 16 + second);
    int32_t count = int32_t(memory.Load32(polygon + 28));
    if (count > 130)
        return std::nullopt;
    if (count > 0)
    {
        uint32_t points = memory.Load32(polygon + 32);
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t at = points + uint32_t(i) * 12;
            uint32_t a = FloatRegisterBits(memory.Load32(at + first)), b = FloatRegisterBits(memory.Load32(at + second));
            memory.Store32(frame + 32 + 8 * uint32_t(i), a);
            memory.Store32(frame + 36 + 8 * uint32_t(i), b);
        }
    }
    double limit = Single(Single(radius * radius - Single(d * d)));
    limit = Single(std::sqrt(limit));
    limit = Single(limit * limit);
    int32_t points = int32_t(int16_t(uint16_t(count)));
    for (int32_t i = 0; i < points; i++)
    {
        int32_t j = i + 1 < points ? i + 1 : 0;
        uint32_t p = frame + 32 + 8 * uint32_t(i), q = frame + 32 + 8 * uint32_t(j);
        double pa = Real(memory, p + 0), pb = Real(memory, p + 4);
        double toB = Single(qb - pb), toA = Single(qa - pa);
        double eb = Single(Real(memory, q + 4) - pb), ea = Single(Real(memory, q + 0) - pa);
        double length = Single(eb * eb);
        length = Single(ea * ea + length);
        if (length == zero)
            continue;
        double cross = Single(toB * ea);
        cross = Single(toA * eb - cross);
        if (!(cross > zero))
            continue;
        if (Single(cross * cross) > Single(length * limit))
            return 0u;
    }
    return 1u;
})

// points_interpolate_cubic(r3 out, r4 .. r7 points p0 .. p3, f1 t0, f2
// step h, f3 t) -> r3: Newton's divided differences over four evenly
// spaced points, per component (x, y, z, each read after the previous
// store): d1 / d2 / d3 = p1 - p0 / p2 - p1 / p3 - p2, e1 = d2 - d1, e =
// (d3 - d2) - e1; out = (((t - (t0 + 2h)) e / 3h + e1) (t - (t0 + h)) /
// 2h + d1) x (1 / h) (fmuls) x (t - t0) + p0 (fmadds); 2.0 / 3.0 at
// 0x820242D8 / D4. stfd f31 at -8 recorded; any NaN declines (name
// unconfirmed).
H3_REPLACE_STORES(822962D0, points_interpolate_cubic, {
    // 0x820221FC (1.0) + 8412 = 0x820242D8 (2.0), + 8408 = 0x820242D4 (3.0).
    constexpr uint32_t kRealThree = 0x820242D4;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, p0 = ctx.r4.u32, p1 = ctx.r5.u32, p2 = ctx.r6.u32, p3 = ctx.r7.u32;
    double t0 = ctx.f1.f64, h = ctx.f2.f64, t = ctx.f3.f64;
    StoreOverlay memory(stores);
    memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.f31.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 4, uint32_t(ctx.f31.u64));
    bool nan = std::isnan(t0) || std::isnan(h) || std::isnan(t);
    auto s = [&](double value) {
        value = Single(value);
        if (std::isnan(value))
            nan = true;
        return value;
    };
    double twoH = s(h * Real(memory, kRealTwo)), threeH = s(h * Real(memory, kRealThree));
    double inverse = s(Real(memory, kRealOne) / h);
    double c = s(t - t0);
    double a = s(t - s(t0 + h));
    double b = s(t - s(twoH + t0));
    for (uint32_t o = 0; o < 12; o += 4)
    {
        double q2 = Real(memory, p2 + o), q3 = Real(memory, p3 + o), q1 = Real(memory, p1 + o), q0 = Real(memory, p0 + o);
        double d3 = s(q3 - q2), d2 = s(q2 - q1), d1 = s(q1 - q0);
        double e2 = s(d3 - d2), e1 = s(d2 - d1);
        double v = s(b * s(e2 - e1));
        v = s(v / threeH);
        v = s(v + e1);
        v = s(v * a);
        v = s(v / twoH);
        v = s(v + d1);
        v = s(v * inverse);
        v = s(v * c + q0);
        if (nan || std::isnan(q0) || std::isnan(q1) || std::isnan(q2) || std::isnan(q3))
            return std::nullopt;
        memory.Store32(out + o, SingleBits(v));
    }
    return out;
})
