// 3D maths: moving, turning and scaling points and directions (docs/ROADMAP.md 6.2).
//
// Words used here:
//   vector      three floats x, y, z: a place, or a direction
//   matrix4x3   where something is and how it is turned, 13 floats: +0 scale, +4 forward, +16 left, +28 up,
//               +40 position
//   matrix3x3   only the turning: forward, left, up
//   quaternion  the turning in four floats x, y, z, w. Smaller, and easy to blend
//   orientation what animations keep: a quaternion, a position and a scale
//
// The results have to match the console to the last digit, because small differences grow during a game and spoil film replays. That is why every
// step goes through Single(), which rounds to a float, and why sums are added up in an odd order (often y, z, x).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(8212B898, vector3d_is_unit);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8210FCB0, quaternion_interpolate);
H3_GAME_FUNCTION(8210FD50, quaternion_normalize);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::SingleBits;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kTwo = 0x820242D8, kThousandth = 0x8203AA78;              // 2, 0.001
    constexpr uint32_t kMinusAlmostNothing = 0x8273A1C4;                         // -0.0001
    constexpr uint32_t kShortScale = 0x820330B0, kShortInverse = 0x8203E1CC;     // 32767, 1 / 32767

    struct Vector
    {
        double x, y, z;
    };

    Vector Load(uint32_t address) { return { Real(address), Real(address + 4), Real(address + 8) }; }
    void Store(uint32_t address, const Vector& it)
    {
        StoreFloat(address, it.x);
        StoreFloat(address + 4, it.y);
        StoreFloat(address + 8, it.z);
    }
    void StoreScaled(uint32_t address, const Vector& it, double scale)
    {
        Store(address, { Single(it.x * scale), Single(it.y * scale), Single(it.z * scale) });
    }

    // a1 * b1 + a2 * b2 + a3 * b3, added up in this order, rounded after each step
    double Sum(double a1, double b1, double a2, double b2, double a3, double b3)
    {
        return Single(a3 * b3 + Single(a2 * b2 + Single(a1 * b1)));
    }

    // The square of a vector's length, with Pythagoras
    double LengthSquared(const Vector& it) { return Sum(it.y, it.y, it.x, it.x, it.z, it.z); }

    // Whether a number is not further than 0.001 from another. Infinity and "not a number" aren't: all bits of their exponent are 1
    bool IsNearly(double number, double wanted)
    {
        constexpr uint32_t kExponent = 0x7F800000;
        const double off = Single(number - wanted);
        return (SingleBits(off) & kExponent) != kExponent && std::fabs(off) < Real(kThousandth);
    }

    // The way from one place to another
    Vector Between(uint32_t from, uint32_t to)
    {
        return { Single(Real(to) - Real(from)), Single(Real(to + 4) - Real(from + 4)), Single(Real(to + 8) - Real(from + 8)) };
    }

    // The cross product: a vector that is square to both
    Vector Cross(const Vector& a, const Vector& b)
    {
        return { Single(a.y * b.z - Single(a.z * b.y)), Single(a.z * b.x - Single(a.x * b.z)), Single(a.x * b.y - Single(a.y * b.x)) };
    }

    // Puts a matrix to the place 0, 0, 0 and gives it the scale 1
    void SetPlaceAndScale(uint32_t matrix)
    {
        const double zero = Real(kZero), one = Real(kOne);
        Store(matrix + 40, { zero, zero, zero });
        StoreFloat(matrix, one);
    }

    // How large the matrix is, but not nearer to 0 than 0.0001: we want to divide by it
    double ClampedScale(double scale)
    {
        if (scale < Real(kZero))
            return scale > Real(kMinusAlmostNothing) ? Real(kMinusAlmostNothing) : scale;
        return scale > Real(kAlmostNothing) ? scale : Real(kAlmostNothing);
    }

    // Turns a direction back out of a matrix: undoes its scale, and sees how far the direction goes along each of its axes
    uint32_t InverseRotate(uint32_t matrix, Vector it, uint32_t out)
    {
        const double scale = Real(matrix), one = Real(kOne);
        // Most matrices have the scale 1
        if (scale != one)
        {
            const double inverse = Single(one / ClampedScale(scale));
            it = { Single(inverse * it.x), Single(inverse * it.y), Single(inverse * it.z) };
        }
        const auto Along = [&](uint32_t axis) { return Sum(Real(axis + 4), it.y, Real(axis + 8), it.z, Real(axis), it.x); };
        Store(out, { Along(matrix + 4), Along(matrix + 16), Along(matrix + 28) });
        return out;
    }
}

// Moves a point along with a matrix: from "seen from the object" to "in the world".
//   In:  r3 the matrix; r4 the point; r5 where to put the moved one
//   Out: r3 = r5
H3_REPLACE_INT(820ADE58, matrix4x3_transform_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t matrix = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r5.u32;
    // Its scale first
    const double y = Real(point + 4), z = Real(point + 8), x = Real(point), scale = Real(matrix);
    const Vector it = {Single(x * scale), Single(y * scale), Single(z * scale)};
    // So far along the matrix's left, up and forward axes, and then its own place
    for (uint32_t i = 0; i < 12; i += 4)
    {
        const double turned = Sum(Real(matrix + 16 + i), it.y, Real(matrix + 28 + i), it.z, Real(matrix + 4 + i), it.x);
        StoreFloat(out + i, Single(turned + Real(matrix + 40 + i)));
    }
    return out;
})

// Turns and scales a direction with a matrix. A direction has no place, so the matrix's place isn't used.
//   In:  r3 the matrix; r4 the direction; r5 where to put the result
//   Out: r3 = r5
H3_REPLACE_INT(820ED598, matrix4x3_transform_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t matrix = ctx.r3.u32, direction = ctx.r4.u32, out = ctx.r5.u32;
    Vector it = Load(direction);
    const double scale = Real(matrix);
    // Most matrices have the scale 1
    if (scale != Real(kOne))
        it = {Single(scale * it.x), Single(scale * it.y), Single(scale * it.z)};
    // So far along the matrix's left, up and forward axes
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + i, Sum(Real(matrix + 16 + i), it.y, Real(matrix + 28 + i), it.z, Real(matrix + 4 + i), it.x));
    return out;
})

// Makes a matrix that faces a given way, at the origin.
//   In:  r3 where to put it; r4 forward; r5 up
//   Out: r3 as it came
H3_REPLACE_INT(820F07D0, matrix4x3_from_forward_and_up, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t matrix = ctx.r3.u32, forward = ctx.r4.u32, up = ctx.r5.u32;
    StoreFloat(matrix, Real(kOne));
    Copy(matrix + 4, forward, 12);
    // Left is square to both
    const double zero = Real(kZero);
    Store(matrix + 16, Cross(Load(up), Load(forward)));
    Copy(matrix + 28, up, 12);
    // It stands at 0, 0, 0
    for (const uint32_t at : {40u, 44u, 48u})
        StoreFloat(matrix + at, zero);
    return matrix;
})

// Shortens a vector that is too long, without changing where it points.
//   In:  r3 the vector, changed in place; f1 the longest it may be
//   Out: r3 = 1 when it was shortened, else 0
H3_REPLACE_INT(820E83C0, vector3d_clamp_length, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vector = ctx.r3.u32;
    const double most = ctx.f1.f64, limit = Single(most * most);
    const Vector it = Load(vector);
    // Compare the squares: that saves working out a root for every vector that is short enough
    const double squared = LengthSquared(it);
    if (!(squared > limit))
        return 0;
    // Too long: make each number smaller by the same amount
    StoreScaled(vector, it, Single(most / Single(std::sqrt(squared))));
    return 1;
})

// Turns a vector around an axis.
//   In:  r3 the vector, changed in place; r4 the axis (length 1); f1 sine and f2 cosine of the angle
//   Out: r3 unchanged
H3_REPLACE_INT(8209B278, vector3d_rotate_about_axis, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vector = ctx.r3.u32, axisAt = ctx.r4.u32;
    const double sine = ctx.f1.f64, cosine = ctx.f2.f64;
    const Vector it = Load(vector), axis = Load(axisAt);
    // Rodrigues' formula: vector * cosine + axis * (axis . vector) * (1 - cosine) - (vector x axis) * sine
    const double rest = Single(Real(kOne) - cosine);
    const double along = Single(Sum(axis.y, it.y, axis.x, it.x, axis.z, it.z) * rest);
    const Vector side = Cross(it, axis);
    // The original adds the parts of y in another order, which can change the last digit. The axis is read again, because the vector can lie over it
    const double x = Single(axis.x * along + Single(it.x * cosine));
    StoreFloat(vector, Single(ppc::Fnmsub(side.x, sine, x)));
    const double y = Single(it.y * cosine + Single(along * Real(axisAt + 4)));
    StoreFloat(vector + 4, Single(ppc::Fnmsub(side.y, sine, y)));
    const double z = Single(Real(axisAt + 8) * along + Single(it.z * cosine));
    StoreFloat(vector + 8, Single(ppc::Fnmsub(side.z, sine, z)));
    return vector;
})

// Gives some vector that is square to another one. There are many; this picks one that is easy to work out.
//   In:  r3 the vector; r4 where to put the answer (its length isn't 1)
//   Out: r3 = r4
H3_REPLACE_INT(820F7D68, vector3d_perpendicular, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vector = ctx.r3.u32, out = ctx.r4.u32;
    const Vector it = Load(vector);
    const double x = std::fabs(it.x), y = std::fabs(it.y), z = std::fabs(it.z), zero = Real(kZero);
    // Make the smallest of the three numbers 0, swap the other two and turn one of them around. The result is square to the vector, because the two
    // products cancel each other out
    if (!(x > y) && !(x > z))
        Store(out, {zero, it.z, -it.y});
    else if (!(y > z))
        Store(out, {-it.z, zero, it.x});
    else
        Store(out, {it.y, -it.x, zero});
    return out;
})

// Grows a box until a point is inside.
//   In:  r3 the box {least x, most x, least y, most y, least z, most z}, changed in place; r4 the point
//   Out: r3 unchanged
H3_REPLACE_INT(82112CC8, real_rectangle3d_enclose_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t box = ctx.r3.u32, point = ctx.r4.u32;
    // For each axis the box keeps the least and the most next to each other
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        const uint32_t least = box + axis * 8, most = least + 4, at = point + axis * 4;
        if (Real(least) > Real(at))
            StoreFloat(least, Real(at));
        if (Real(most) < Real(at))
            StoreFloat(most, Real(at));
    }
    return box;
})

// Moves a number toward another, but only by so much at a time.
//   In:  r3 address of the number; f1 where it should go; f2 the largest step
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(820F0608, real_approach, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t value = ctx.r3.u32;
    const double target = ctx.f1.f64, step = ctx.f2.f64, now = Real(value), way = Single(target - now);
    // Not further down than one step ..
    const double limited = way > -step ? way : -step;
    // .. and not further up
    StoreFloat(value, Single(now + (limited < step ? limited : step)));
    return value;
})

// Makes a vector's length 1 without changing where it points.
//   In:  r3 the vector, changed in place
//   Out: f1 the length it had, or 0 when it was too short to have a direction (then it isn't changed)
// (name unconfirmed)
H3_REPLACE_FLOAT(8209B308, vector3d_normalize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vector = ctx.r3.u32;
    const Vector it = Load(vector);
    const double length = Single(std::sqrt(LengthSquared(it)));
    if (std::fabs(length) < Real(kAlmostNothing))
        return Real(kZero);
    // Multiply by 1 / length, as the original does, instead of dividing
    StoreScaled(vector, it, Single(Real(kOne) / length));
    return length;
})

// The same as vector3d_normalize, for two dimensions.
// (name unconfirmed)
H3_REPLACE_FLOAT(820AE678, vector2d_normalize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vector = ctx.r3.u32;
    const double x = Real(vector), y = Real(vector + 4);
    const double length = Single(std::sqrt(Single(x * x + Single(y * y))));
    // Too short: there is no useful direction, and dividing by the length would go wrong
    if (std::fabs(length) < Real(kAlmostNothing))
        return Real(kZero);
    const double scale = Single(Real(kOne) / length);
    StoreFloat(vector, Single(x * scale));
    StoreFloat(vector + 4, Single(y * scale));
    return length;
})

// Like vector3d_normalize, but a vector that is too short is replaced by another one.
//   In:  r3 the vector, changed in place; r4 what to use instead
//   Out: f1 the length it had, or 0
// (name unconfirmed)
H3_REPLACE_FLOAT(820D93F8, vector3d_normalize_with_fallback, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vector = ctx.r3.u32, instead = ctx.r4.u32;
    const Vector it = Load(vector);
    const double length = Single(std::sqrt(LengthSquared(it)));
    // Too short to have a useful direction
    if (std::fabs(length) < Real(kAlmostNothing))
    {
        Copy(vector, instead, 12);
        return Real(kZero);
    }
    StoreScaled(vector, it, Single(Real(kOne) / length));
    return length;
})

// The opposite of matrix4x3_transform_point: from "in the world" to "seen from the object".
//   In:  r3 the matrix; r4 the point; r5 where to put the result
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_INT(8209FB10, matrix4x3_inverse_transform_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t matrix = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r5.u32;
    // Take the matrix's place off first, then turn it back
    const double x = Single(Real(point) - Real(matrix + 40)), y = Single(Real(point + 4) - Real(matrix + 44)),
                 z = Single(Real(point + 8) - Real(matrix + 48));
    return InverseRotate(matrix, {x, y, z}, out);
})

// The opposite of matrix4x3_transform_vector.
//   In:  r3 the matrix; r4 the direction; r5 where to put the result
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_INT(8209FBF0, matrix4x3_inverse_transform_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t matrix = ctx.r3.u32, direction = ctx.r4.u32, out = ctx.r5.u32;
    return InverseRotate(matrix, Load(direction), out);
})

// Makes the matrix that undoes another one.
//   In:  r3 the matrix; r4 where to put the result, which may be the same place
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820F25A0, matrix4x3_inverse, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t in = ctx.r3.u32, out = ctx.r4.u32;
    // The place has to go the other way
    const double one = Real(kOne), scale = Real(in);
    double x = -Real(in + 40), y = -Real(in + 44), z = -Real(in + 48);
    // The scale becomes 1 / scale, and the place gets that, too
    if (scale == one)
        StoreFloat(out, one);
    else
    {
        const double inverse = Single(one / ClampedScale(scale));
        StoreFloat(out, inverse);
        x = Single(inverse * x);
        y = Single(inverse * y);
        z = Single(inverse * z);
    }
    // Rows and columns of the rotation change places; the three numbers on the diagonal stay. The result can lie over the matrix itself, so each pair
    // is read before it is written
    for (const uint32_t at : {4u, 20u, 36u})
        StoreFloat(out + at, Real(in + at));
    const auto Swap = [&](uint32_t first, uint32_t second) {
        const double one = Real(in + first), other = Real(in + second);
        StoreFloat(out + first, other);
        StoreFloat(out + second, one);
    };
    Swap(16, 8);
    Swap(28, 12);
    Swap(32, 24);
    // Turn the place back, too. The original adds up the three products in another order each time, which can change the last digit
    const auto M = [&](uint32_t at) { return Real(out + at); };
    StoreFloat(out + 40, Sum(M(28), z, M(16), y, M(4), x));
    StoreFloat(out + 44, Sum(M(8), x, M(32), z, M(20), y));
    StoreFloat(out + 48, Sum(M(12), x, M(36), z, M(24), y));
    return in;
})

// Turns a quaternion into the three axes of a rotation.
//   In:  r3 where to put them {forward, +12 left, +24 up}; r4 the quaternion {x, y, z, w}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8209D0D0, matrix3x3_from_quaternion, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, quaternion = ctx.r4.u32;
    const double x = Real(quaternion), y = Real(quaternion + 4), z = Real(quaternion + 8), w = Real(quaternion + 12);
    // The square of its length should be 1. If it isn't, this factor makes up for it. Nearly 0: no rotation at all
    const double squared = Single(w * w + Sum(y, y, x, x, z, z));
    const double factor = squared > Real(kAlmostNothing) ? Single(Real(kTwo) / squared) : Real(kZero);
    // The usual formula: each number of the rotation is made of products of two of x, y, z and w
    const double z2 = Single(z * factor), y2 = Single(y * factor), x2 = Single(x * factor);
    const double zz = Single(z * z2), yy = Single(y * y2), xx = Single(x * x2);
    const double wx = Single(w * x2), wy = Single(w * y2), wz = Single(w * z2);
    const double xy = Single(x * y2), xz = Single(x * z2), yz = Single(y * z2), one = Real(kOne);
    StoreFloat(out, Single(one - Single(zz + yy)));
    StoreFloat(out + 4, Single(xy + wz));
    StoreFloat(out + 8, Single(xz - wy));
    StoreFloat(out + 12, Single(xy - wz));
    StoreFloat(out + 16, Single(one - Single(zz + xx)));
    StoreFloat(out + 20, Single(yz + wx));
    StoreFloat(out + 24, Single(xz + wy));
    StoreFloat(out + 28, Single(yz - wx));
    StoreFloat(out + 32, Single(one - Single(yy + xx)));
    return out;
})

// Makes a matrix of where the camera is and how it is turned.
//   In:  r3 where to put it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82153830, matrix4x3_from_current_view, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t matrix = ctx.r3.u32;
    // The camera's place is at +332 of the view, and then its forward and up directions
    const uint32_t camera = Load32(kViewNow) + 332;
    Copy(matrix + 40, camera, 12);
    Copy(matrix + 4, camera + 12, 12);
    Copy(matrix + 28, camera + 24, 12);
    // Left is square to both
    Store(matrix + 16, Cross(Load(matrix + 28), Load(matrix + 4)));
    StoreFloat(matrix, Real(kOne));
    return matrix;
})

// Takes one vector from another: the way from the second point to the first.
//   In:  r3 the first; r4 the second; r5 where to put the result, which may be one of the two
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8213BE28, vector3d_subtract, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, out = ctx.r5.u32;
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + i, Single(Real(first + i) - Real(second + i)));
    return first;
})

// Tells whether a vector's length is 1, or very nearly.
//   In:  r3 the vector
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8212B898, vector3d_is_unit, {
    ppc::FlushModeOff flushModeOff(ctx);
    return IsNearly(LengthSquared(Load(ctx.r3.u32)), Real(kOne));
})

// Gives how far a point is from a line between two points, squared (which saves working out a root).
//   In:  r3 the point; r4 where the line starts; r5 the way from its start to its end
//   Out: f1 the distance times itself
// (name unconfirmed)
H3_REPLACE_FLOAT(820D1230, point_segment_distance_squared, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t point = ctx.r3.u32, start = ctx.r4.u32, wayAt = ctx.r5.u32;
    const Vector way = Load(wayAt);
    // The square of the line's length
    const double square = Single(way.x * way.x);
    const double length = Single(Single(way.y * way.y + Single(way.z * way.z)) + square);
    // A line without a length is a point
    if (!(length > Real(kAlmostNothing)))
    {
        const Vector to = Between(point, start);
        return Sum(to.z, to.z, to.x, to.x, to.y, to.y);
    }
    // How far along the line the closest place is, from 0 at its start to 1 at its end
    const Vector from = Between(start, point);
    const double zero = Real(kZero), one = Real(kOne);
    const double far = Single(Sum(way.z, from.z, way.y, from.y, way.x, from.x) / length);
    const double part = !(far > zero) ? zero : far < one ? far : one;
    // The way from that place to the point
    const double x = Single(way.x * -part + from.x), z = Single(-part * way.z + from.z), y = Single(-part * way.y + from.y);
    return Sum(z, z, x, x, y, y);
})

// Turns a direction with a rotation.
//   In:  r3 {forward, +12 left, +24 up}; r4 the direction; r5 where to put the result
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_INT(820F3050, matrix3x3_transform_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t rotation = ctx.r3.u32, given = ctx.r4.u32, out = ctx.r5.u32;
    // The result goes over the direction itself: the original works with a copy of it then
    const uint32_t direction = given == out ? ctx.r1.u32 - 16 : given;
    if (given == out)
        Copy(direction, given, 12);
    const auto M = [&](uint32_t at) { return Real(rotation + at); };
    const auto D = [&](uint32_t at) { return Real(direction + at); };
    // So far along the left, up and forward axes. The original adds them up in another order for x, which can change the last digit
    StoreFloat(out, Sum(M(12), D(4), M(24), D(8), M(0), D(0)));
    StoreFloat(out + 4, Sum(M(4), D(0), M(28), D(8), M(16), D(4)));
    StoreFloat(out + 8, Sum(M(8), D(0), M(32), D(8), M(20), D(4)));
    return out;
})

// Tells whether a straight path hits a ball.
//   In:  r3 where the path starts; r4 the way to its end; r5 the ball's middle; f1 its radius
//   Out: r3 = 1 when it does, or when it starts inside
// (name unconfirmed)
H3_REPLACE_INT(8209F098, ray_intersects_sphere, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t start = ctx.r3.u32, wayAt = ctx.r4.u32, middle = ctx.r5.u32;
    const double radius = ctx.f1.f64, zero = Real(kZero);
    // Where the path starts, seen from the ball's middle. Less than the radius away: it starts inside
    const Vector from = Between(middle, start), way = Load(wayAt);
    const double outside = Single(ppc::Fnmsub(radius, radius, Sum(from.y, from.y, from.z, from.z, from.x, from.x)));
    if (outside < zero)
        return 1;
    // Does the path go toward the ball at all? Below 0 it does
    const double toward = Sum(way.y, from.y, way.z, from.z, way.x, from.x);
    if (!(toward < zero))
        return 0;
    // The usual formula for where a line meets a ball. 0 or less: it goes past
    const double length = Sum(way.y, way.y, way.z, way.z, way.x, way.x);
    const double under = Single(toward * toward - Single(length * outside));
    if (!(under > zero))
        return 0;
    // It does hit if it goes on far enough. Is that before the end of the path? This works it out without a root
    const double left = Single(-length - toward);
    return left < zero || Single(left * left) < under;
})

// Gives a rotation somewhere between two others. The result still has to be normalized.
//   In:  r3 and r4 the two quaternions; r6 where to put the result; f1 how far, 0 to 1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8210FCB0, quaternion_interpolate, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r6.u32;
    double part = ctx.f1.f64;
    const double rest = Single(Real(kOne) - part);
    // Every rotation has two quaternions, q and -q. Use the one on the near side, or it would turn the long way round
    const double same = Single(Real(a + 12) * Real(b + 12) + Sum(Real(b + 4), Real(a + 4), Real(b + 8), Real(a + 8), Real(b), Real(a)));
    if (same < Real(kZero))
        part = -part;
    // Mix each of the four numbers. The original adds the two parts of x and w in the other order than those of y and z
    StoreFloat(out, Single(Real(a) * rest + Single(Real(b) * part)));
    for (const uint32_t at : {4u, 8u})
        StoreFloat(out + at, Single(Real(b + at) * part + Single(rest * Real(a + at))));
    StoreFloat(out + 12, Single(Real(a + 12) * rest + Single(part * Real(b + 12))));
    return a;
})

// Makes a quaternion's length 1, as it has to be to stand for a rotation.
//   In:  r3 the quaternion, changed in place; all zeros become "no rotation"
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(8210FD50, quaternion_normalize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t quaternion = ctx.r3.u32;
    const double x = Real(quaternion), y = Real(quaternion + 4), z = Real(quaternion + 8), w = Real(quaternion + 12), zero = Real(kZero);
    const double squared = Single(w * w + Sum(y, y, x, x, z, z));
    // It has no length: 0, 0, 0, 1 means "no rotation"
    if (!(squared > zero))
    {
        for (const uint32_t at : {0u, 4u, 8u})
            StoreFloat(quaternion + at, zero);
        StoreFloat(quaternion + 12, Real(kOne));
        return quaternion;
    }
    // Divide each number by the length
    const double scale = Single(Real(kOne) / Single(std::sqrt(squared)));
    StoreFloat(quaternion, Single(x * scale));
    StoreFloat(quaternion + 4, Single(y * scale));
    StoreFloat(quaternion + 8, Single(z * scale));
    StoreFloat(quaternion + 12, Single(w * scale));
    return quaternion;
})

// Splits a vector in two: the part that goes along a direction, and the part that is square to it.
//   In:  r3 the vector; r4 the direction (length 1); r5 where to put the part along it, r6 where to put the rest. Either may be 0 when it
//          isn't wanted
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82127D60, vector3d_project, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vector = ctx.r3.u32, direction = ctx.r4.u32, alongTo = ctx.r5.u32, rest = ctx.r6.u32;
    // When nobody wants the part along the direction, it still has to be kept somewhere
    const uint32_t along = alongTo != 0 ? alongTo : ctx.r1.u32 - 16;
    // How much of the vector goes along the direction (their dot product)
    const Vector it = Load(vector), way = Load(direction);
    const double dot = Sum(it.y, way.y, it.x, way.x, way.z, it.z);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(along + i, Single(Real(direction + i) * dot));
    // The second part is what is left when the first is taken off
    if (rest != 0)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(rest + i, Single(Real(vector + i) - Real(along + i)));
    return vector;
})

// Gives the angle of a 2D direction (atan2), quickly and with a small error.
//   In:  f1 y; f2 x
//   Out: f1 the angle in radians, from minus pi to pi
// (name unconfirmed)
H3_REPLACE_FLOAT(82612A88, arctangent2, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTiny = 0x82000AB8;  // 2^-23, about 0.0000001
    constexpr uint32_t kThird = 0x82014DD8, kFifth = 0x82014DD4;  // 0.121079 and 0.09352282: the factors of the two steps
    constexpr uint32_t kQuarterTurn = 0x82000A90, kHalfTurn = 0x82000B58;  // pi / 2, pi
    constexpr uint32_t kNothing = 0x82000AF8;  // 0
    const double y = ctx.f1.f64, x = ctx.f2.f64, up = std::fabs(y), side = std::fabs(x);
    // The angle from the nearer axis, with positive numbers. The tiny number keeps it from dividing by 0. Two steps of a series are accurate enough
    // for a ratio from 0 to 1
    const bool isSteep = up > side;
    const double ratio = isSteep ? Single(side / Single(up + Real(kTiny))) : Single(up / Single(side + Real(kTiny))), square = Single(ratio * ratio);
    const double first = Single(ppc::Fnmsub(square, Real(kThird), ratio));
    double angle = Single(ppc::Fnmsub(Single(square * ratio), Real(kFifth), first));
    // From the y axis: the angle from the x axis is a quarter turn minus that
    if (isSteep)
        angle = Single(Real(kQuarterTurn) - angle);
    // Now put the signs back: left of the y axis, and below the x axis
    if (x < Real(kNothing))
        angle = Single(Real(kHalfTurn) - angle);
    return y < Real(kNothing) ? -angle : angle;
})

// The opposite of matrix3x3_transform_vector: turns a direction back.
//   In:  r3 {forward, +12 left, +24 up}; r4 the direction; r5 where to put the result
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_INT(821ECF88, matrix3x3_transform_vector_transposed, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t rotation = ctx.r3.u32, given = ctx.r4.u32, out = ctx.r5.u32;
    // The result goes over the direction itself: the original works with a copy of it then
    const uint32_t direction = given == out ? ctx.r1.u32 - 16 : given;
    if (given == out)
        Copy(direction, given, 12);
    const auto M = [&](uint32_t at) { return Real(rotation + at); };
    const auto D = [&](uint32_t at) { return Real(direction + at); };
    // How far it goes along each of the axes. Again x is added up in another order
    StoreFloat(out, Sum(M(4), D(4), M(8), D(8), M(0), D(0)));
    StoreFloat(out + 4, Sum(M(12), D(0), M(20), D(8), M(16), D(4)));
    StoreFloat(out + 8, Sum(M(24), D(0), M(32), D(8), M(28), D(4)));
    return out;
})

// Makes the 3x3 matrix that undoes another one, of any kind (not only rotations).
//   In:  r3 the matrix; r5 where to put the result; f1 its determinant, which the caller has already worked out
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_INT(821ECE48, matrix3x3_inverse_from_determinant, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t given = ctx.r3.u32, out = ctx.r5.u32;
    // The result goes over the matrix itself: the original works with a copy of it then
    const uint32_t matrix = given == out ? ctx.r1.u32 - 64 : given;
    if (given == out)
        Copy(matrix, given, 36);
    const auto M = [&](uint32_t row, uint32_t column) { return Real(matrix + (row * 3 + column) * 4); };
    const double scale = Single(Real(kOne) / ctx.f1.f64);
    for (uint32_t row = 0; row < 3; ++row)
        for (uint32_t column = 0; column < 3; ++column)
        {
            // Leave out this row and column. What is left is a matrix of 2 x 2, and its own determinant is the number that we need. It goes to the
            // place with row and column swapped. (After the last one comes the first again.)
            const uint32_t nextRow = (row + 1) % 3, otherRow = (row + 2) % 3, nextColumn = (column + 1) % 3, otherColumn = (column + 2) % 3;
            const double product = Single(M(nextRow, otherColumn) * M(otherRow, nextColumn));
            const double left = Single(M(nextRow, nextColumn) * M(otherRow, otherColumn) - product);
            StoreFloat(out + (column * 3 + row) * 4, Single(left * scale));
        }
    return out;
})

// Repairs a rotation that has become a little crooked: all axes length 1 and square to each other again.
//   In:  r3 {forward, left, up}, changed in place. Forward keeps its direction
//   Out: r3 = 1, or 0 when an axis had no length
// (name unconfirmed)
H3_REPLACE_INT(821ECBA0, matrix3x3_orthonormalize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t forward = ctx.r3.u32;
    const uint32_t left = forward + 12, up = forward + 24;
    GuestFrame frame(ctx, base, 48);
    const double zero = Real(kZero);
    // Makes an axis 1 long. The answer is whether it had no length: then there is nothing to repair
    const auto HasNoLength = [&](uint32_t axis) {
        Call(ctx, base, vector3d_normalize, axis);
        return ctx.f1.f64 == zero;
    };
    bool isBroken = HasNoLength(forward);
    // (The original doesn't look at the answer for up. If it has no length now, it hasn't later, either.)
    Call(ctx, base, vector3d_normalize, up);
    // Take the part of up that goes along forward off it, so that the two are square to each other
    const Vector ahead = Load(forward), above = Load(up);
    const double dot = Sum(above.z, ahead.z, above.y, ahead.y, above.x, ahead.x);
    StoreFloat(up, Single(above.x - Single(ahead.x * dot)));
    StoreFloat(up + 4, Single(above.y - Single(ahead.y * dot)));
    StoreFloat(up + 8, Single(above.z - Single(ahead.z * dot)));
    // That has made it shorter
    isBroken |= HasNoLength(up);
    // Left is square to both
    Store(left, Cross(Load(up), Load(forward)));
    isBroken |= HasNoLength(left);
    return !isBroken;
})

// Makes a matrix from a position and a rotation, with scale 1.
//   In:  r3 where to put it; r4 the position; r5 the quaternion
//   Out: r3 = its rotation part (+4)
// (name unconfirmed)
H3_REPLACE_INT(8209D068, matrix4x3_from_point_and_quaternion, {
    const uint32_t matrix = ctx.r3.u32, point = ctx.r4.u32, quaternion = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t last = Call(ctx, base, matrix3x3_from_quaternion, matrix + 4, quaternion);
    SetPlaceAndScale(matrix);
    Copy(matrix + 40, point, 12);
    return last;
})

// Makes a matrix from an "orientation", the form animations keep: rotation, position and scale.
//   In:  r3 where to put it; r4 the orientation {the quaternion, +16 position, +28 scale}
//   Out: r3 = its rotation part (+4)
// (name unconfirmed)
H3_REPLACE_INT(820DBB28, matrix4x3_from_orientation, {
    const uint32_t matrix = ctx.r3.u32, orientation = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t last = Call(ctx, base, matrix3x3_from_quaternion, matrix + 4, orientation);
    Copy(matrix + 40, orientation + 16, 12);
    StoreFloat(matrix, Real(orientation + 28));
    return last;
})

// Gives an orientation somewhere between two others. This is how animations blend.
//   In:  r3 and r4 the orientations {the quaternion, +16 position, +28 scale}; r6 where to put the result; f1 how far, 0 to 1
//   Out: r3 = r6
// (name unconfirmed)
H3_REPLACE_INT(8210FC30, orientation_interpolate, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r6.u32;
    const double part = ctx.f1.f64;
    GuestFrame frame(ctx, base, 16);
    // The mixed rotation isn't 1 long any more
    Call(ctx, base, quaternion_interpolate, a, b, 0u, out);
    const uint32_t last = Call(ctx, base, quaternion_normalize, out);
    // The position and the scale: so much of the way from the first to the second
    for (uint32_t at = 16; at <= 28; at += 4)
    {
        const double from = Real(a + at);
        StoreFloat(out + at, Single(Single(Real(b + at) - from) * part + from));
    }
    return last;
})

// Tells whether two vectors both have length 1 and are square to each other, as forward and up should be.
//   In:  r3 and r4 the vectors
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8212B7D0, vectors_are_perpendicular_units, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, vector3d_is_unit, a)) || !True(Call(ctx, base, vector3d_is_unit, b)))
        return 0;
    // Their dot product is 0 when they are square to each other
    const Vector first = Load(a), second = Load(b);
    return IsNearly(Sum(first.y, second.y, first.z, second.z, first.x, second.x), 0);
})

// Gives the shortest rotation that turns one direction into another.
//   In:  r3 where to put the quaternion; r4 the first direction; r5 the second (both length 1)
//   Out: r3 = r4, or r3 as it came when the two are opposite
// (name unconfirmed)
H3_REPLACE_INT(820F82A8, quaternion_from_vectors, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const Vector a = Load(from), b = Load(to);
    const double zero = Real(kZero), one = Real(kOne);
    // A formula that gives the quaternion without working out the angle itself
    const double sum = Single(Sum(b.x, a.x, a.y, b.y, b.z, a.z) + one), twice = Single(sum * Real(kTwo));
    const double root = Single(std::sqrt(twice > zero ? twice : zero));
    // They are opposite: a half turn about any axis that is square to the first will do
    if (root < Real(kThousandth))
    {
        const uint32_t last = Call(ctx, base, vector3d_perpendicular, from, out);
        StoreFloat(out + 12, zero);
        return last;
    }
    // The axis to turn about is square to both
    const Vector axis = Cross(a, b);
    StoreFloat(out + 12, Single(root * Real(kHalf)));
    StoreScaled(out, axis, Single(one / root));
    return from;
})

// Gives the direction square to another one that points up the most.
//   In:  r3 the vector; r4 where to put the result
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(8209AED0, vector3d_up_perpendicular, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kForward = 0x8203AACC;
    const uint32_t vector = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const double x = Real(vector), zero = Real(kZero);
    // First a level direction that is square to it, and 1 long
    const uint32_t level = frame.Address(0);
    Store(level, {Real(vector + 4), -x, zero});
    Call(ctx, base, vector3d_normalize, level);
    // The vector goes straight up or down: then every level direction will do
    if (ctx.f1.f64 == zero)
        Copy(level, kForward, 12);
    // What is square to both points up as much as it can
    Store(out, Cross(Load(level), {x, Real(vector + 4), Real(vector + 8)}));
    return out;
})

// Finds the place on a line (or the single point) that is closest to somebody who listens: a long thing, such as a river, sounds from its nearest
// place.
//   In:  r3 where the sound comes from {.., +2 kind: 0 a point, 1 and 2 a line, .., +12 start, +24 its rotation, .., +56 its length}; r4 which
//          listener (80 bytes each, +224 the place); r5 where to put the place
//   Out: r3 is a leftover, which nobody uses
// (name after what it does)
H3_REPLACE_INT(8213B830, sound_get_closest_place_to_listener, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t source = ctx.r3.u32, listener = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Only three kinds have a place
    const uint32_t kind = Signed8(Load8(source + 2));
    if (kind >= 3)
        return source;
    if (kind == 0)
    {
        Copy(out, source + 12, 12);
        return source;
    }
    // A line: its direction is the "up" axis of its rotation
    const uint32_t last = Call(ctx, base, matrix3x3_from_quaternion, frame.Address(0), source + 24);
    const Vector way = Load(frame.Address(24)), start = Load(source + 12);
    const uint32_t ear = listener * 80 + Load32(kSoundSystem);
    // How far along the line the closest place is, from 0 to 1
    const double length = Real(source + 56), zero = Real(kZero), one = Real(kOne);
    double part = zero;
    if (!(length < Real(kThousandth)))
    {
        // How much of the way from the start to the listener goes along the line?
        const double x = Single(Real(ear + 224) - start.x), z = Single(Real(ear + 232) - start.z), y = Single(Real(ear + 228) - start.y);
        const double far = Single(Sum(way.z, z, way.x, x, way.y, y) / length);
        if (far > zero)
            part = far < one ? far : one;
    }
    const double distance = Single(length * part);
    StoreFloat(out, Single(way.x * distance + Real(source + 12)));
    StoreFloat(out + 4, Single(way.y * distance + Real(source + 16)));
    StoreFloat(out + 8, Single(way.z * distance + Real(source + 20)));
    return last;
})

// Makes a rotation small: four fractions become four numbers of 16 bits. See quaternion_shorts_to_matrix.
//   In:  r3 where to put them, -32767 to 32767 for -1 to 1; r4 the quaternion, whose length becomes 1
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(82336098, quaternion_normalize_pack_shorts, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, quaternion = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t last = Call(ctx, base, quaternion_normalize, quaternion);
    const double scale = Real(kShortScale);
    for (uint32_t i = 0; i < 4; ++i)
    {
        // What comes after the point is cut off. The number goes over the stack
        const uint32_t whole = ToWhole(Single(Real(quaternion + i * 4) * scale));
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(whole))));
        Store16(out + i * 2, whole);
    }
    return last;
})

// Makes a matrix from a rotation kept as four numbers of 16 bits, at the origin and with scale 1.
//   In:  r3 the four numbers; r4 where to put the matrix
//   Out: r3 = its rotation part (+4)
// (name unconfirmed)
H3_REPLACE_INT(82336128, quaternion_shorts_to_matrix, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t shorts = ctx.r3.u32, matrix = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // The original puts them on the stack to turn them into fractions
    int32_t numbers[4];
    for (uint32_t i = 0; i < 4; ++i)
    {
        numbers[i] = Short(shorts + i * 2);
        Store64(i < 3 ? frame.Address(i * 8) : frame.Address(32), uint64_t(int64_t(numbers[i])));
    }
    // Times 1 / 32767 gives -1 to 1 again
    const uint32_t quaternion = frame.Address(32);
    const double scale = Real(kShortInverse);
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(quaternion + i * 4, Single(Single(double(numbers[i])) * scale));
    // That has changed the length a little
    Call(ctx, base, quaternion_normalize, quaternion);
    const uint32_t last = Call(ctx, base, matrix3x3_from_quaternion, matrix + 4, quaternion);
    SetPlaceAndScale(matrix);
    return last;
})
