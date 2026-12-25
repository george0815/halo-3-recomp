// Geometry math: vectors, bounds and lighting weights (docs/ROADMAP.md 6.4).
//
// Pure math the game calls from many places: slerp, closest points, 2D bounds, packed normals and
// spherical-harmonic weights.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <climits>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(sub_82081358);
PPC_EXTERN_FUNC(sub_82081428);
PPC_EXTERN_FUNC(sub_82098C90);  // pow
PPC_EXTERN_FUNC(sub_8209B148);  // acos

namespace
{
    using namespace h3::native::helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
}

// Works out how much light from one direction adds to each of the nine numbers of a light probe.
// (They are spherical harmonics: a compact way to store light coming from every side.)
//   In:  r5 the direction, one unit long
//   Out: r3 nine floats
// (name unconfirmed)
H3_REPLACE_INT(82162240, sh_basis_weights, {
    uint32_t out = ctx.r3.u32, direction = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Square root of a number in the game's data
    auto Sqrt = [](uint32_t address) { return Single(std::sqrt(ppc::LoadDouble(address))); };
    double x = Real(direction), z = Real(direction + 8), y = Real(direction + 4);
    // Each of the nine is a constant times 1, x, y, z, or a product of two of them. The constants are built from
    // square roots. The order of the steps matters: every step rounds
    double xx = Single(x * x), zz = Single(z * z), s0 = Sqrt(0x82000C78), s1 = Sqrt(0x82000DC8), yy = Single(y * y);
    double one = Real(kOne), three = Real(0x820242D4);  // 3.0
    double inverse = Single(one / s0), s2 = Sqrt(0x82000C68);
    double a = Single(s1 * inverse), difference = Single(xx - yy), c = Single(zz * three - one);
    double s3 = Sqrt(0x82000DB0);
    double b = Single(s2 * inverse), xy = Single(y * x), az = Single(a * z), zx = Single(z * x);
    double d = Single(difference * s1), e = Single(s3 * c), by = Single(b * y), bz = Single(b * z);
    double half = Real(kHalf);  // 0.5
    double bx = Single(b * x), xya = Single(xy * a), azy = Single(az * y), zxa = Single(zx * a);
    // The first is the same for all directions
    StoreFloat(out, Single(inverse * half));
    double d2 = Single(d * inverse), minusHalf = Real(0x820254E4);  // -0.5
    double e2 = Single(e * inverse);
    // The next three depend on y, z and x
    StoreFloat(out + 4, Single(by * minusHalf));
    StoreFloat(out + 8, Single(bz * half));
    StoreFloat(out + 12, Single(bx * minusHalf));
    // And the last five on products
    StoreFloat(out + 16, Single(xya * half));
    StoreFloat(out + 20, Single(azy * minusHalf));
    StoreFloat(out + 28, Single(zxa * minusHalf));
    double quarter = Real(0x82033BC0);  // 0.25
    StoreFloat(out + 32, Single(d2 * quarter));
    StoreFloat(out + 24, Single(e2 * quarter));
    return out;
})

// Unpacks a direction stored in four bytes, with a scale that can be very large or very small.
//   In:  r3 the four bytes: the exponent first, then x, y and z (-127 to 127 each)
//   Out: r4 the vector: x, y and z times 2 to the power of (exponent / 4)
// (name unconfirmed)
H3_REPLACE_INT(8215F6E8, normal_decode_scaled, {
    uint32_t packed = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    double x, y, z;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // Work out the constants. (The original does it in this roundabout way)
        double two = Real(0x820242D8), power = Real(kOne);  // 2.0
        two = Single(two * two);
        power = Single(power * two);
        double ratio = Single(Real(0x82000A40) / power);  // 127.0
        double scale = Real(0x82000D68);  // + 3432
        // Take the four bytes apart, each with its sign
        double top = Single(double(int8_t(packed >> 24))), second = Single(double(int8_t(packed >> 16)));
        double lowest = Single(double(int8_t(packed))), first = Single(double(int8_t(packed >> 8)));
        // And turn each into -1 to 1
        z = Single(lowest * scale);
        double exponent = Single(top * scale);
        x = Single(second * scale);
        y = Single(first * scale);
        ctx.f2.f64 = Single(ratio * exponent);
    }
    // 2 to the power of that
    ctx.f1.f64 = ppc::LoadDouble(0x82001258);  // 2.0
    Call(ctx, base, sub_82098C90);
    ppc::FlushModeOff flushModeOff(ctx);
    // Then make the vector that much longer
    double factor = Single(ctx.f1.f64);
    // The original builds it on the stack first
    uint32_t staged = frame.Address(36);
    StoreFloat(staged, Single(x * factor));
    StoreFloat(staged + 4, Single(y * factor));
    StoreFloat(staged + 8, Single(z * factor));
    Copy(out, staged, 12);
    return out;
})

// Finds a direction part of the way between two directions, turning at an even speed.
//   In:  r4 {+32 from, +44 to}; f1 how far, 0 to 1
//   Out: r3 the direction
// (name unconfirmed)
H3_REPLACE_INT(82143E98, vector_slerp, {
    uint32_t out = ctx.r3.u32, pair = ctx.r4.u32;
    double t = ctx.f1.f64, one, sine;
    GuestFrame frame(ctx, base, 48);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        double a0 = Real(pair + 32), a1 = Real(pair + 36), a2 = Real(pair + 40);
        double b0 = Real(pair + 44), b1 = Real(pair + 48), b2 = Real(pair + 52);
        // The lengths of both, squared
        double la = Single(a2 * a2 + Single(a0 * a0 + Single(a1 * a1)));
        double lb = Single(b2 * b2 + Single(b0 * b0 + Single(b1 * b1)));
        // Multiply the lengths. If one is 0, use 1, so that we don't divide by 0
        double lengths = Single(Single(std::sqrt(la)) * Single(std::sqrt(lb)));
        one = Real(kOne);
        if (lengths == Real(kZero))  // + 800
            lengths = one;
        // The dot product, divided by the lengths, is the cosine of the angle between them
        double dot = Single(a0 * b0 + Single(a2 * b2 + Single(a1 * b1)));
        double cosine = Single(dot / lengths), limit = Real(0x82000910);  // 0.9999
        // Almost the same direction: make the angle a little larger, or we would divide by almost 0 below
        if (!(cosine < limit))
            // The sine from the cosine, with Pythagoras
            cosine = Single(cosine * limit);
        sine = Single(std::sqrt(Single(-(cosine * cosine - one))));
        ctx.f1.f64 = cosine;
    }
    Call(ctx, base, sub_8209B148);
    // How much of each direction to take: sin((1 - t) * angle) / sin(angle) of the first...
    double angle = Single(ctx.f1.f64);
    ctx.f1.f64 = (ppc::LoadDouble(0x82000C88) - t) * angle;  // 1.0
    Call(ctx, base, sub_82081358);
    double first;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        first = Single(ctx.f1.f64 / sine);
        // ... and sin(t * angle) / sin(angle) of the second
        ctx.f1.f64 = Single(angle * t);
    }
    Call(ctx, base, sub_82081358);
    ppc::FlushModeOff flushModeOff(ctx);
    double a0 = Real(pair + 32), a1 = Real(pair + 36), a2 = Real(pair + 40);
    double x = Single(first * a0), z = Single(a2 * first), y = Single(a1 * first);
    double second = Single(Single(ctx.f1.f64) / sine);
    // Add the two together
    StoreFloat(out, Single(Real(pair + 44) * second + x));
    StoreFloat(out + 4, Single(Real(pair + 48) * second + y));
    StoreFloat(out + 8, Single(Real(pair + 52) * second + z));
    return out;
})

// Finds a point near an axis: the closest one on a segment, or the segment's start.
// Then it moves that point towards the axis, but at most by the radius: a point within the radius ends on the axis.
//   In:  r3 the segment's start; r4 its direction and length; r6 a point on the axis; r7 the axis' direction, one
//        unit long; f1 radius
//   Out: r8 the point
// (name unconfirmed)
H3_REPLACE_INT(8227A2E8, segment_closest_point_clamped, {
    uint32_t start = ctx.r3.u32, direction = ctx.r4.u32, point = ctx.r6.u32, axis = ctx.r7.u32, out = ctx.r8.u32;
    double radius = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    double d0 = Real(axis), d1 = Real(axis + 4), d2 = Real(axis + 8);
    double a0 = Real(direction), a1 = Real(direction + 4), a2 = Real(direction + 8);
    double zero = Real(kZero);
    // The cross product of the segment and the axis. Its length is 0 when they run the same way
    double n0 = Single(d2 * a1 - Single(d1 * a2));
    double n1 = Single(a0 * d1 - Single(d0 * a1));
    double n2 = Single(d0 * a2 - Single(a0 * d2));
    double length = Single(n2 * n2 + Single(n0 * n0 + Single(n1 * n1)));
    // Then every point is equally near: take the start
    if (!(length > zero))
        Copy(out, start, 12);
    else
    {
        double p0 = Real(start), p1 = Real(start + 4), p2 = Real(start + 8);
        // Where along the segment is it nearest to the axis? 0 is the start and 1 the end
        double dz = Single(Real(point + 8) - p2), dy = Single(Real(point + 4) - p1), dx = Single(Real(point) - p0);
        double e = Single(d2 * dy - Single(d1 * dz));
        double f = Single(d1 * dx - Single(d0 * dy));
        double g = Single(d0 * dz - Single(d2 * dx));
        double t = Single(g * n2 + Single(f * n1 + Single(e * n0)));
        t = Single(t / length);
        // Not before the start or after the end
        if (!(t > zero))
            t = zero;
        else if (!(t < Real(kOne)))
            t = Real(kOne);
        StoreFloat(out, Single(a0 * t + p0));
        StoreFloat(out + 4, Single(t * Real(direction + 4) + Real(start + 4)));
        StoreFloat(out + 8, Single(Real(direction + 8) * t + Real(start + 8)));
    }
    // How far is that point from the axis? Take away the part along the axis; what is left stands at a right angle
    // to it
    double z = Real(out + 8), y = Real(out + 4), x = Real(out);
    double limit = Single(radius * radius);
    double rz = Single(z - Real(point + 8)), ry = Single(y - Real(point + 4)), rx = Single(x - Real(point));
    double along = Single(d1 * ry + Single(d2 * rz));
    along = Single(-(d0 * rx + along));
    double cy = Single(d1 * along + ry), cz = Single(d2 * along + rz), cx = Single(d0 * along + rx);
    double distance = Single(cx * cx + Single(cz * cz + Single(cy * cy)));
    // Within the radius: done. (The squares are compared, which saves a square root)
    // Now move the point onto the axis: all the way when it is within the radius, or else by the radius
    double sx = cx, sy = cy, sz = cz;
    if (distance > limit)
    {
        double scale = Single(radius / Single(std::sqrt(distance)));
        sx = Single(scale * cx);
        sy = Single(cy * scale);
        sz = Single(cz * scale);
    }
    StoreFloat(out, Single(x - sx));
    StoreFloat(out + 4, Single(y - sy));
    StoreFloat(out + 8, Single(z - sz));
    return start;
})

// Grows a rectangle until it contains every point.
//   In:  r3 rectangle {least x, most x, least y, most y}; r4 how many points; r5 points {x, y}
//   Out: the rectangle, changed in place; r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(82156290, bounds2d_add_points, {
    uint32_t bounds = ctx.r3.u32, points = ctx.r5.u32;
    int32_t count = int32_t(ctx.r4.u32);
    for (int32_t i = 0; i < count; ++i)
    {
        // Compare with each side, and move the side if the point is outside
        // (each number is copied as it is, bit by bit)
        uint32_t point = points + uint32_t(i) * 8;
        if (Real(bounds) > Real(point))
            Store32(bounds, Load32(point));
        if (Real(bounds + 4) < Real(point))
            Store32(bounds + 4, Load32(point));
        if (Real(bounds + 8) > Real(point + 4))
            Store32(bounds + 8, Load32(point + 4));
        if (Real(bounds + 12) < Real(point + 4))
            Store32(bounds + 12, Load32(point + 4));
    }
    return bounds;
})

// Multiplies nine numbers (a light probe's, see sh_basis_weights) by one number.
//   In:  r5 the numbers; f1 what to multiply by
//   Out: r3 the results
// (name unconfirmed)
H3_REPLACE_INT(82162340, floats_scale9, {
    uint32_t out = ctx.r3.u32, in = ctx.r5.u32;
    double scale = ctx.f1.f64;
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 36; i += 4)
        StoreFloat(out + i, Single(Real(in + i) * scale));
    return out;
})

// Adds two sets of nine numbers (light probes, see sh_basis_weights).
//   In:  r5 and r6 the numbers
//   Out: r3 the results
// (name unconfirmed)
H3_REPLACE_INT(821626B0, floats_add9, {
    uint32_t out = ctx.r3.u32, a = ctx.r5.u32, b = ctx.r6.u32;
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 36; i += 4)
        StoreFloat(out + i, Single(Real(b + i) + Real(a + i)));
    return out;
})

// Describes the 2D line through two points by the direction square to it and its distance from the origin.
//   In:  r4 and r5 the points
//   Out: r3 {direction x, y, distance}; r3 = 0 when the points are the same
// (name unconfirmed)
H3_REPLACE_INT(82155D58, line_get_plane, {
    uint32_t out = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    // The direction from one to the other, turned by a quarter turn: swap x and y, and one sign
    StoreFloat(out, Single(Real(to + 4) - Real(from + 4)));
    double ny = Single(Real(from) - Real(to));
    double nx = Real(out);
    StoreFloat(out + 4, ny);
    // Its length, by Pythagoras
    double length = Single(std::sqrt(Single(nx * nx + Single(ny * ny))));
    double zero = Real(kZero);
    // Almost 0: the points are the same
    if (ppc::Abs(length) < Real(kZero + 9200))
    {
        StoreFloat(out + 8, zero);
        return 0;
    }
    // Make the length 1
    double inverse = Single(Real(kZero - 800) / length);
    double x = Single(Real(out) * inverse);
    StoreFloat(out, x);
    double y = Single(Real(out + 4) * inverse);
    StoreFloat(out + 4, y);
    if (length == zero)
    {
        StoreFloat(out + 8, zero);
        return 0;
    }
    // The distance is the dot product of that direction with any point of the line
    StoreFloat(out + 8, Single(Real(from + 4) * y + Single(Real(from) * x)));
    return out;
})

// Turns an angle into a direction in the horizontal plane.
//   In:  f1 the angle, in radians
//   Out: r3 {cosine, sine, 0}
// (name unconfirmed)
H3_REPLACE_INT(8219D3E0, vector_from_angle, {
    uint32_t out = ctx.r3.u32;
    double angle = ctx.f1.f64;
    GuestFrame frame(ctx, base, 32);
    // The sine, then the cosine. Both take f1 and answer there
    Call(ctx, base, sub_82081358);
    float sine = float(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081428);
    h3::GuestRef<float>(out + 4) = sine;
    Store32(out + 8, Load32(0x8202251C));  // 0.0
    h3::GuestRef<float>(out) = float(ctx.f1.f64);
    return out;
})

// Scales a rectangle made of whole numbers.
//   In:  r3 {top, left, bottom, right}, changed in place; r4 scale {x, y}
// (name unconfirmed)
H3_REPLACE_INT(82148BC8, rect16_scale, {
    uint32_t rect = ctx.r3.u32, scale = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    double x = Real(scale), y = Real(scale + 4);
    // Whole numbers become floats, are multiplied, and lose what comes after the point again
    int32_t y0 = ppc::Fctiwz(Single(Single(double(int16_t(Load16(rect + 2)))) * x));
    int32_t y1 = ppc::Fctiwz(Single(Single(double(int16_t(Load16(rect + 6)))) * x));
    int32_t x0 = ppc::Fctiwz(Single(Single(double(int16_t(Load16(rect)))) * y));
    int32_t x1 = ppc::Fctiwz(Single(Single(double(int16_t(Load16(rect + 4)))) * y));
    // Left and right were multiplied with x, top and bottom with y
    Store16(rect + 2, uint32_t(y0));
    Store16(rect + 6, uint32_t(y1));
    Store16(rect, uint32_t(x0));
    Store16(rect + 4, uint32_t(x1));
    return rect;
})

// Gives the value of a curve with two parts: a straight line up to a point, another shape after it.
//   In:  r3 curve {+4 where the parts meet}; r5 the values {+0, +4, +8, +12 power, +16, +20}; f1 x
//   Out: f1 the value; past the end it falls off by the power
// One path multiplies by f31 without setting it, as the original does: it is whatever the caller had there.
// (name unconfirmed)
H3_REPLACE_DOUBLE(82394C00, curve_evaluate_segment, {
    uint32_t curve = ctx.r3.u32, points = ctx.r5.u32;
    double x = ctx.f1.f64, callerF31 = ctx.f31.f64;
    GuestFrame frame(ctx, base, 16);
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kZero = 0x8202251C, kOne = 0x820221FC, kSmall = 0x8203AA78, kLimit = 0x8202490C;
    double least = Real(kSmall);
    // Where does the first part end? +8 says what part of the way, but it is never quite 0
    double scale = Real(points + 8);
    if (!(scale > least))
        scale = least;
    double split = Real(curve + 4), start = Single(split * scale);
    // In the first part: a straight line from +0 to +4
    if (x < start)
    {
        if (start <= least)
            return Real(kZero);
        double from = Real(points);
        double slope = Single(Single(Real(points + 4) - from) / start);
        return Single(slope * x + from);
    }
    // After the second part: a straight line from +16 to +20
    if (!(x < split))
    {
        double from = Real(points + 16);
        double slope = Single(Single(Real(points + 20) - from) / split);
        double offset = Single(-(split * slope - from));
        return Single(slope * x + offset);
    }
    // In between. When there is no room there, the original uses a register it never set
    double gap = Single(split - start), zero = Real(kZero);
    double size = gap < zero ? ppc::Neg(gap) : gap;
    if (size <= Real(kLimit))
        return Single(size * callerF31);
    // How far has x come from the height at the start towards the one at the end?
    double peak = Real(points + 4);
    double slope = Single(Single(Real(points + 16) - peak) / gap);
    double offset = Single(-(slope * start - peak));
    double magnitude = peak < zero ? ppc::Neg(peak) : peak;
    // A height of almost 0: we can't divide by it
    if (magnitude <= least)
        return Single(magnitude * peak);
    // As a part of the start's height
    double t = Single(Single(slope * x + offset) / peak);
    if (t < zero || t > Real(kOne))
        return Single(t * peak);
    // Bend it: raise it to the power that the curve has (+12)
    ctx.f1.f64 = t;
    ctx.f2.f64 = Real(points + 12);
    Call(ctx, base, sub_82098C90);
    ppc::FlushModeOff flushModeStaysOff(ctx);
    return Single(Single(ctx.f1.f64) * peak);
})
