// Geometry: lines and boxes, points and triangles, spheres and polygons, and curves through points.
//
// These versions keep what they want to change in "stores", and it is written at the end. When a number is "not a number"
// (a NaN) they let the original function handle it, because there are several kinds of it and ours could be another one.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealTolerance = 0x8202490C;  // 0.0001
    constexpr uint32_t kTriangleEpsilon = 0x8273A1C4;  // -0.0001
    constexpr uint32_t kPlaneAxes = 0x8203AB30;  // which two axes are left when one is dropped, for each axis and side (6 bytes each)

    double Real(const StoreOverlay& memory, uint32_t address)
    {
        uint32_t bits = memory.Load32(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    }

    // Notes whether any number on the way was "not a number" (NaN). The original gets such numbers out of its
    // hardware in a way we can't copy, so then it has to run itself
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

    // Whether a point is in a box: for each direction not below the least and not above the greatest. (The code
    // of real_rectangle3d_contains_point)
    bool BoundsContain(const StoreOverlay& memory, uint32_t point, uint32_t bounds)
    {
        for (uint32_t i = 0; i < 3; i++)
        {
            // Smaller than the smallest or larger than the largest is outside
            double p = Real(memory, point + 4 * i);
            if (p < Real(memory, bounds + 8 * i) || p > Real(memory, bounds + 8 * i + 4))
                return false;
        }
        return true;
    }
}

// Which part of a line is in a box? Gives where the line comes in and where it goes out.
//   In:  r3 box {smallest and largest x, y, z}; r4 where the line begins; r5 direction; f1 length; r7 where to put
//        where it comes in; r8 where it goes out
//   Out: r3 = 1, or 0 when it misses the box
// (name unconfirmed)
H3_REPLACE_STORES(8209E280, segment_clip_to_bounds, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t bounds = ctx.r3.u32, point = ctx.r4.u32, delta = ctx.r5.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    NanWatch watch;
    double f1 = watch(ctx.f1.f64);
    // Look at every number that comes in. If one of them isn't valid, let the original function handle it
    for (uint32_t i = 0; i < 3; i++)
    {
        watch(Real(memory, point + 4 * i));
        watch(Real(memory, delta + 4 * i));
        watch(Real(memory, bounds + 8 * i));
        watch(Real(memory, bounds + 8 * i + 4));
    }
    if (watch.seen)
        return std::nullopt;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, ctx.r31.u32);
    uint32_t frame = sp - 112;
    memory.Store32(frame, sp);
    double zero = Real(memory, kRealZero);
    // The quick way: are both ends inside?
    if (BoundsContain(memory, point, bounds))
    {
        for (uint32_t i = 0; i < 3; i++)
        {
            // The end: the beginning, and all of the way
            double end = watch(Single(Real(memory, delta + 4 * i) * f1 + Real(memory, point + 4 * i)));
            memory.Store32(frame + 80 + 4 * i, SingleBits(end));
        }
        if (watch.seen)
            return std::nullopt;
        if (BoundsContain(memory, frame + 80, bounds))
        {
            // Both are: the whole way is inside, from 0 to 1
            memory.Store32(ctx.r7.u32, SingleBits(zero));
            memory.Store32(ctx.r8.u32, SingleBits(f1));
            return 1u;
        }
    }
    double tolerance = Real(memory, kRealTolerance), one = Real(memory, kRealOne);
    // Else begin with the whole line, and cut it at each pair of walls
    double enter = zero, exit = f1;
    uint32_t inside = 1;
    for (uint32_t i = 0; i < 3 && inside != 0; i++)
    {
        double d = Real(memory, delta + 4 * i);
        double p = Real(memory, point + 4 * i);
        double lo = Real(memory, bounds + 8 * i), hi = Real(memory, bounds + 8 * i + 4);
        // It runs along these walls: either it is between them all the way, or never
        if (ppc::Abs(d) < tolerance)
        {
            if (p < lo || p > hi)
                inside = 0;
            continue;
        }
        // Where does it meet the two walls? The nearer one is where it comes in
        double inverse = watch(Single(one / d));
        double tLow = watch(Single(watch(Single(lo - p)) * inverse));
        double tHigh = watch(Single(watch(Single(hi - p)) * inverse));
        double first = d > zero ? tLow : tHigh, second = d > zero ? tHigh : tLow;
        if (enter < first)
            enter = first;
        if (exit > second)
            exit = second;
        // It is out before it is in: it misses the box
        if (enter > exit)
            inside = 0;
    }
    if (watch.seen)
        return std::nullopt;
    memory.Store32(ctx.r7.u32, SingleBits(enter));
    memory.Store32(ctx.r8.u32, SingleBits(exit));
    return inside;
})

// Is a point in a triangle? And where: gives how far it is towards the second and third corner, 0 to 1 each. With
// that anything known at the corners (such as light) can be worked out for the point.
//   In:  r3 point; r4, r5, r6 corners; r7 and r8 where to put the two numbers (0 when it is outside)
//   Out: f1 = how far it is inside, less than 0 outside
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(822B7C90, triangle_point_barycentric, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t p = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, sp = ctx.r1.u32;
    // What the original function leaves on the stack
    stores.Store64(sp - 16, ctx.r30.u64);
    stores.Store64(sp - 8, ctx.r31.u64);
    stores.Store64(sp - 24, ctx.f31.u64);
    StoreOverlay memory(stores);
    NanWatch watch;
    auto in = [&](uint32_t address) { return watch(Real(memory, address)); };
    auto single = [&](double value) { return watch(Single(value)); };
    double ax = in(a + 0), ay = in(a + 4), az = in(a + 8);
    // Two edges, and the way from the first corner to the point
    double e1x = single(in(b + 0) - ax), e1y = single(in(b + 4) - ay), e1z = single(in(b + 8) - az);
    double e2x = single(in(c + 0) - ax), e2y = single(in(c + 4) - ay), e2z = single(in(c + 8) - az);
    double wx = single(in(p + 0) - ax), wy = single(in(p + 4) - ay), wz = single(in(p + 8) - az);
    double f2 = single(e2z * e1x), f1 = single(e1y * e2x), f31 = single(e2y * e1z);
    // The cross product of the edges: straight up from the triangle
    double ny = single(e1z * e2x - f2), nz = single(e2y * e1x - f1), nx = single(e2z * e1y - f31);
    if (watch.seen)
        return std::nullopt;
    // Leave all of them on the stack, in the same places as the original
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
    // Now make it flat: look at it from the side from which it seems largest, and forget that direction
    double absY = ppc::Abs(ny), absZ = ppc::Abs(nz), absX = ppc::Abs(nx);
    int32_t axis = 2;
    if (absZ < absY || absZ < absX)
        axis = absY < absX ? 0 : 1;
    double zero = Real(memory, kRealZero);
    uint32_t sign = Real(memory, sp - 48 + 4 * uint32_t(axis)) > zero ? 1 : 0;
    // Which two directions stay? The table also says in which order, so that the corners go round the right way
    uint32_t entry = kPlaneAxes + 6 * (uint32_t(axis) * 2 + sign);
    uint32_t i = uint32_t(int32_t(int16_t(memory.Load16(entry + 0)))) << 2;
    uint32_t j = uint32_t(int32_t(int16_t(memory.Load16(entry + 2)))) << 2;
    double epsilon = in(kTriangleEpsilon);
    double wi = Real(memory, sp - 80 + i), wj = Real(memory, sp - 80 + j);
    double e1i = Real(memory, sp - 96 + i), e1j = Real(memory, sp - 96 + j);
    double e2i = Real(memory, sp - 64 + i), e2j = Real(memory, sp - 64 + j);
    // On which side of the first edge is the point?
    double det1 = single(wj * e1i - single(e1j * wi));
    double result = det1;
    uint32_t zeroBits = FloatRegisterBits(memory.Load32(kRealZero));
    // It misses: hand out 0 for both
    auto fail = [&]() -> std::optional<float> {
        if (watch.seen)
            return std::nullopt;
        memory.Store32(ctx.r7.u32, zeroBits);
        memory.Store32(ctx.r8.u32, zeroBits);
        return float(result);
    };
    if (!(det1 > epsilon))
        return fail();
    // And of the second
    double det2 = single(e2j * wi - single(wj * e2i));
    if (det1 > det2)
        result = det2;
    if (!(det2 > epsilon))
        return fail();
    // And of the third: both numbers together may not be more than 1
    double sum = single(det2 + det1);
    double d = single(e2j * e1i - single(e2i * e1j));
    double rest = single(d - sum);
    if (result > rest)
        result = rest;
    double tolerance = Real(memory, kRealTolerance);
    // The triangle is nearly a line
    if (!(d < epsilon) && !(d > tolerance))
        return fail();
    if (sum > single(d + tolerance))
        return fail();
    // Divide by the triangle's size, so that it is 0 to 1
    double inverse = single(Real(memory, kRealOne) / d);
    double u = single(inverse * det2), v = single(inverse * det1);
    if (watch.seen)
        return std::nullopt;
    memory.Store32(ctx.r7.u32, SingleBits(u));
    memory.Store32(ctx.r8.u32, SingleBits(v));
    return float(result);
})

// Moves a number towards a goal like a real thing: it speeds up, and brakes in time. For something that repeats (an
// angle) it takes the shorter way.
//   In:  r3 number; r4 its speed; f1 goal; f2 seconds; f3 how fast it can speed up; f4 how fast it can be; f5 the
//        smallest value (the largest is 1); on the stack: 1 when it repeats
//   Out: r3 = 1 when it is there, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8211A078, value_approach_target, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t position = ctx.r3.u32, velocity = ctx.r4.u32, sp = ctx.r1.u32;
    stores.Store64(sp - 8, ctx.f31.u64);
    StoreOverlay memory(stores);
    NanWatch watch;
    auto single = [&](double value) { return watch(Single(value)); };
    double target = watch(ctx.f1.f64), f2 = watch(ctx.f2.f64), f3 = watch(ctx.f3.f64), f4 = watch(ctx.f4.f64), f5 = watch(ctx.f5.f64);
    // The ninth value and those after it don't fit in the registers: the caller put this one on the stack
    bool wrap = memory.Load8(sp + 87) != 0;
    double v = watch(Real(memory, velocity)), p = watch(Real(memory, position));
    double two = Real(memory, kRealTwo), one = Real(memory, kRealOne), half = Real(memory, kRealHalf);
    double zero = Real(memory, kRealZero);
    double f9 = single(f4 * f4);
    // How far is it still?
    double distance = single(target - p);
    // More than half way round: the other way is shorter
    if (wrap)
    {
        double halfRange = single(single(one - f5) * half);
        if (distance > halfRange)
            distance = single(-(halfRange * two - distance));
        else if (distance < ppc::Neg(halfRange))
            distance = single(halfRange * two + distance);
    }
    // How far can it be off to be "there"? As much as one step can change
    double f12 = single(f2 * f2);
    double limit = single(f2 * f4);
    double f31 = single(f12 * f3);
    if (!(f31 > limit))
        limit = single(f12 * f3);
    double miss = ppc::Abs(single(-(v * f2 - distance)));
    if (watch.seen)
        return std::nullopt;
    uint32_t zeroBits = SingleBits(zero);
    // It is there: stop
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
    // How fast can it be so that it can still brake in time? That is the root of 2 times braking times distance
    double speed = f4;
    double square = single(single(ppc::Abs(distance) * f3) * two);
    if (square < f9)
        speed = single(std::sqrt(square));
    if (distance < zero)
        speed = ppc::Neg(speed);
    // How much faster or slower? Not more than it can
    double dv = single(single(speed - v) / f2);
    if (ppc::Abs(dv) > f3)
    {
        int64_t sign = dv == zero ? 0 : (dv < zero ? -1 : 1);
        memory.Store32(sp - 16, uint32_t(uint64_t(sign) >> 32));
        memory.Store32(sp - 12, uint32_t(uint64_t(sign)));
        dv = single(Single(double(sign)) * f3);
    }
    dv = single(dv * f2);
    // New speed, and where it is then
    double newVelocity = single(dv + v);
    // The way in this step: the mean of the old and the new speed, times the time
    double moved = single(dv * half + newVelocity);
    moved = single(moved * f2 + p);
    // Things that go around in a circle: past one end it goes on from the other
    if (wrap)
    {
        if (moved < f5)
            moved = single(single(one - f5) + moved);
        else if (moved > one)
            moved = single(moved - single(one - f5));
    }
    // A number wasn't valid: let the original function handle it
    if (watch.seen)
        return std::nullopt;
    // Not past the ends
    if (moved < f5)
        moved = f5;
    else if (moved > one)
        moved = one;
    memory.Store32(velocity, SingleBits(newVelocity));
    memory.Store32(position, SingleBits(moved));
    return 0u;
})

// One entry of a motion tracker's list: works out how far the object is from the player, and counts its time down.
//   In:  r3 list (12 bytes each: object, distance squared, ticks left); r4 which one; r5 point
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82133A60, motion_tracker_update_object, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112, point = ctx.r5.u32;
    uint32_t entry = ctx.r3.u32 + ((((ctx.r4.u32 << 1) & 0xFFFFFFFE) + ctx.r4.u32) << 2);
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // The object that the entry is about, and what that is attached to
    uint32_t object = memory.Load32(entry + 0);
    memory.Store32(frame - 8, 0x82133A90);
    memory.Store32(frame - 96, frame);
    uint32_t out = frame + 80;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t parent = memory.Load32(data + 16);
    uint32_t origin = data + 84;
    NanWatch watch;
    // It isn't attached to anything
    if (parent == 0xFFFFFFFF)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, memory.Load32(origin + i));
    }
    else
    {
        // It is attached: its place is seen from one of its parent's nodes. Multiply it with that node's matrix
        uint32_t parentData = objects::ObjectData(ctx, parent);
        uint32_t m = parentData +
            uint32_t(int32_t(int16_t(memory.Load16(parentData + 316))) + int32_t(int8_t(memory.Load8(data + 20))) * 52);
        double y = Real(memory, origin + 4), z = Real(memory, origin + 8), x = Real(memory, origin + 0);
        // The matrix is {+0 scale, +4 forward, +16 left, +28 up, +40 position}: first the scale...
        double scale = Real(memory, m + 0);
        y = Single(y * scale);
        z = Single(z * scale);
        x = Single(x * scale);
        // ...then turn it, and add the node's position
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double v = Single(Real(memory, m + 16 + o) * y);
            v = Single(Real(memory, m + 28 + o) * z + v);
            v = Single(Real(memory, m + 4 + o) * x + v);
            v = watch(Single(v + Real(memory, m + 40 + o)));
            memory.Store32(out + o, SingleBits(v));
        }
    }
    // From there to the point
    double ox = watch(Real(memory, out + 0)), oy = watch(Real(memory, out + 4)), oz = watch(Real(memory, out + 8));
    double dx = watch(Single(watch(Real(memory, point + 0)) - ox));
    double dz = watch(Single(watch(Real(memory, point + 8)) - oz));
    double dy = watch(Single(watch(Real(memory, point + 4)) - oy));
    // By Pythagoras, but without the root
    double sum = watch(Single(dz * dz));
    sum = watch(Single(dx * dx + sum));
    sum = watch(Single(dy * dy + sum));
    if (watch.seen)
        return std::nullopt;
    // Count down for how long the distance needn't be worked out again
    int32_t count = int32_t(memory.Load32(entry + 8));
    memory.Store32(entry + 4, SingleBits(sum));
    if (count > 0)
        memory.Store32(entry + 8, uint32_t(count - 1));
    return out;
})

// Whether a sphere touches a flat surface with several corners, for footprints and other decals.
//   In:  r3 surface {+4 plane, +8 middle, +20 radius around it, +28 how many corners, +32 corners}; r4 {+16 planes};
//        r5 the sphere's middle; f1 its radius
//   Out: r3 = 1 or 0
// (name unconfirmed)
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
    // The plane in which the polygon lies (16 bytes each)
    uint32_t plane = memory.Load32(ctx.r4.u32 + 16) + (memory.Load32(polygon + 4) << 4);
    double ny = Real(memory, plane + 4), nx = Real(memory, plane + 0), nz = Real(memory, plane + 8);
    // How far is it from the surface's plane?
    double dot = Single(py * ny);
    dot = Single(px * nx + dot);
    dot = Single(pz * nz + dot);
    double d = Single(dot - Real(memory, plane + 12));
    if (!(std::fabs(d) < radius))
        return 0u;
    // And is it near enough to the surface at all? Compare the squares: that saves a square root
    double dy = Single(Real(memory, polygon + 12) - py);
    double dz = Single(Real(memory, polygon + 16) - pz);
    // Near enough means: the two radii together
    double reach = Single(Real(memory, polygon + 20) + radius);
    double dx = Single(Real(memory, polygon + 8) - px);
    double squared = Single(dy * dy);
    reach = Single(reach * reach);
    squared = Single(dz * dz + squared);
    squared = Single(dx * dx + squared);
    // Too far away
    if (!(squared < reach))
        return 0u;
    // Now make it flat: look at it from the side from which it seems largest, and forget that direction
    double ay = std::fabs(ny), az = std::fabs(nz), ax = std::fabs(nx);
    int32_t axis;
    if (!(az < ay) && !(az < ax))
        axis = 2;
    else
        axis = (ay < ax) ? 0 : 1;
    double zero = double(objects::LoadFloat(kRealZero));
    int32_t positive = Real(memory, plane + 4 * uint32_t(axis)) > zero ? 1 : 0;
    double negative = -d;
    // The point of the plane that is nearest to the sphere
    double qx = Single(nx * negative + px), qy = Single(ny * negative + py), qz = Single(nz * negative + pz);
    if (std::isnan(qx) || std::isnan(qy) || std::isnan(qz))
        return std::nullopt;
    // Look at it from the side where the surface is largest, so that two numbers for each point are enough
    memory.Store32(frame + 16, SingleBits(qx));
    memory.Store32(frame + 20, SingleBits(qy));
    memory.Store32(frame + 24, SingleBits(qz));
    uint32_t triple = uint32_t(axis * 2 + positive) * 6;
    uint32_t first = uint32_t(int32_t(int16_t(memory.Load16(kPlaneAxes + triple)))) << 2;
    uint32_t second = uint32_t(int32_t(int16_t(memory.Load16(kPlaneAxes + triple + 2)))) << 2;
    double qa = Real(memory, frame + 16 + first), qb = Real(memory, frame + 16 + second);
    int32_t count = int32_t(memory.Load32(polygon + 28));
    // There isn't room for more on the stack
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
    // The sphere cuts the plane in a circle. How large is it? By Pythagoras
    double limit = Single(Single(radius * radius - Single(d * d)));
    limit = Single(std::sqrt(limit));
    limit = Single(limit * limit);
    int32_t points = int32_t(int16_t(uint16_t(count)));
    // For each edge: is the circle completely on its outer side?
    for (int32_t i = 0; i < points; i++)
    {
        // The edge goes from this point to the next one; after the last comes the first
        int32_t j = i + 1 < points ? i + 1 : 0;
        uint32_t p = frame + 32 + 8 * uint32_t(i), q = frame + 32 + 8 * uint32_t(j);
        double pa = Real(memory, p + 0), pb = Real(memory, p + 4);
        double toB = Single(qb - pb), toA = Single(qa - pa);
        double eb = Single(Real(memory, q + 4) - pb), ea = Single(Real(memory, q + 0) - pa);
        double length = Single(eb * eb);
        length = Single(ea * ea + length);
        if (length == zero)
            continue;
        // On which side of the edge is the middle? Above 0 is outside
        double cross = Single(toB * ea);
        cross = Single(toA * eb - cross);
        if (!(cross > zero))
            continue;
        if (Single(cross * cross) > Single(length * limit))
            return 0u;
    }
    return 1u;
})

// Gives a point on a smooth curve through four points, for a moment between them.
//   In:  r3 where to put it; r4 to r7 the points; f1 time of the first; f2 time between two; f3 moment
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822962D0, points_interpolate_cubic, {
    // 0x820221FC (1.0) + 8412 = 0x820242D8 (2.0), + 8408 = 0x820242D4 (3.0).
    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, p0 = ctx.r4.u32, p1 = ctx.r5.u32, p2 = ctx.r6.u32, p3 = ctx.r7.u32;
    double t0 = ctx.f1.f64, h = ctx.f2.f64, t = ctx.f3.f64;
    StoreOverlay memory(stores);
    memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.f31.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 4, uint32_t(ctx.f31.u64));
    bool nan = std::isnan(t0) || std::isnan(h) || std::isnan(t);
    // Make a number a single, and note if it isn't valid
    auto s = [&](double value) {
        value = Single(value);
        if (std::isnan(value))
            nan = true;
        return value;
    };
    // Newton's way: from the differences between points, the differences between these, and so on
    double twoH = s(h * Real(memory, kRealTwo)), threeH = s(h * Real(memory, kRealThree));
    double inverse = s(Real(memory, kRealOne) / h);
    double c = s(t - t0);
    double a = s(t - s(t0 + h));
    double b = s(t - s(twoH + t0));
    for (uint32_t o = 0; o < 12; o += 4)
    {
        // Each of x, y and z on its own. The four values this number goes through
        double q2 = Real(memory, p2 + o), q3 = Real(memory, p3 + o), q1 = Real(memory, p1 + o), q0 = Real(memory, p0 + o);
        // How much it changes from one to the next, and then how much that change itself changes
        double d3 = s(q3 - q2), d2 = s(q2 - q1), d1 = s(q1 - q0);
        double e2 = s(d3 - d2), e1 = s(d2 - d1);
        // Put them together into one smooth curve. This is a well-known formula (divided differences)
        double v = s(b * s(e2 - e1));
        v = s(v / threeH);
        v = s(v + e1);
        v = s(v * a);
        v = s(v / twoH);
        v = s(v + d1);
        v = s(v * inverse);
        v = s(v * c + q0);
        // A number that isn't valid is left to the original function
        if (nan || std::isnan(q0) || std::isnan(q1) || std::isnan(q2) || std::isnan(q3))
            return std::nullopt;
        memory.Store32(out + o, SingleBits(v));
    }
    return out;
})
