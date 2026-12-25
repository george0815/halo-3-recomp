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
// The results have to match the console to the last digit, because small differences grow during a game and spoil
// film replays. That is why every step goes through Single(), which rounds to a float, and why sums are added up in
// an odd order (y, z, x). When a result is NaN ("not a number"), its hidden bits depend on the processor, so the
// original function gets to do it (std::nullopt).
//
// Reads and writes go through a StoreOverlay, which remembers what was written: the result may be put over one of the
// inputs. H3Native/README.md explains how to read these functions; names are guesses.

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
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Stores a number as 32 bits
    void StoreReal(StoreOverlay& memory, uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }
    // Copies a number, the way the console's float registers do it: a few special NaN values change
    void CopyReal(StoreOverlay& memory, uint32_t address, uint32_t from)
    {
        memory.Store32(address, objects::FloatRegisterBits(memory.Load32(from)));
    }
    // The same with the other sign
    void CopyNegatedReal(StoreOverlay& memory, uint32_t address, uint32_t from)
    {
        memory.Store32(address, objects::FloatRegisterBits(memory.Load32(from)) ^ 0x80000000u);
    }
    // The same for a number that was loaded before
    uint32_t NegatedBits(uint32_t bits) { return objects::FloatRegisterBits(bits) ^ 0x80000000u; }

    // c - a * b, rounded only at the end. "volatile" keeps the compiler from changing the formula: a NaN would
    // come out with another sign
    double NegatedMultiplySubtract(double a, double b, double c)
    {
        volatile double inner = a * b - c;
        return Single(-inner);
    }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }
}

// Moves a point along with a matrix: from "seen from the object" to "in the world".
//   In:  r3 matrix; r4 the point
//   Out: r5 the moved point; r3 = r5
H3_REPLACE_STORES(820ADE58, matrix4x3_transform_point, {
    uint32_t m = ctx.r3.u32, p = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    // Make the point larger or smaller first
    double y = Real(memory, p + 4), z = Real(memory, p + 8), x = Real(memory, p + 0);
    double scale = Real(memory, m + 0);
    y = Single(y * scale);
    z = Single(z * scale);
    x = Single(x * scale);
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t o = axis * 4;
        // Go that far along the matrix's left, up and forward axes, then add its position. Each axis is 12 bytes
        double v = Single(Real(memory, m + 16 + o) * y);
        v = Single(Real(memory, m + 28 + o) * z + v);
        v = Single(Real(memory, m + 4 + o) * x + v);
        v = Single(v + Real(memory, m + 40 + o));
        StoreReal(memory, out + o, v);
    }
    return out;
})

// Turns and scales a direction with a matrix. A direction has no place, so the matrix's position isn't used.
//   In:  r3 matrix; r4 the direction
//   Out: r5 the result; r3 = r5
H3_REPLACE_STORES(820ED598, matrix4x3_transform_vector, {
    uint32_t m = ctx.r3.u32, v = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    double x = Real(memory, v + 0), y = Real(memory, v + 4), z = Real(memory, v + 8);
    double scale = Real(memory, m + 0);
    // Most matrices have scale 1, and then this can be skipped
    if (!(scale == Real(kRealOne)))
    {
        x = Single(scale * x);
        y = Single(scale * y);
        z = Single(scale * z);
    }
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t o = axis * 4;
        // Go that far along the matrix's left, up and forward axes
        double r = Single(Real(memory, m + 16 + o) * y);
        r = Single(Real(memory, m + 28 + o) * z + r);
        r = Single(Real(memory, m + 4 + o) * x + r);
        StoreReal(memory, out + o, r);
    }
    return out;
})

// Makes a matrix that faces a given way, at the origin.
//   In:  r4 forward; r5 up
//   Out: r3 the matrix, with scale 1; r3 unchanged
H3_REPLACE_STORES(820F07D0, matrix4x3_from_forward_and_up, {
    uint32_t out = ctx.r3.u32, f = ctx.r4.u32, u = ctx.r5.u32;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    // Scale 1, and forward as it is
    StoreReal(memory, out + 0, Real(kRealOne));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 4 + o, memory.Load32(f + o));
    double zero = Real(kRealZero);
    // Left is square to both: the cross product of up and forward
    double uy = Real(memory, u + 4), fx = Real(memory, f + 0), ux = Real(memory, u + 0);
    double fy = Real(memory, f + 4), uz = Real(memory, u + 8), fz = Real(memory, f + 8);
    double fxuy = Single(fx * uy), uzfy = Single(uz * fy), fzux = Single(fz * ux);
    StoreReal(memory, out + 24, Single(ux * fy - fxuy));
    StoreReal(memory, out + 16, Single(fz * uy - uzfy));
    StoreReal(memory, out + 20, Single(uz * fx - fzux));
    // Up as it is
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 28 + o, memory.Load32(u + o));
    for (uint32_t o = 0; o < 12; o += 4)
        // Position 0, 0, 0
        StoreReal(memory, out + 40 + o, zero);
    return out;
})

// Shortens a vector that is too long, without changing where it points.
//   In:  r3 the vector, changed in place; f1 the longest it may be
//   Out: r3 = 1 when it was shortened, else 0
H3_REPLACE_STORES(820E83C0, vector3d_clamp_length, {
    uint32_t v = ctx.r3.u32;
    double length = ctx.f1.f64;
    // Compare squares, which saves working out a root for every vector that is short enough
    double limit = Single(length * length);
    double y = Real(v + 4), x = Real(v + 0), z = Real(v + 8);
    double squared = Single(y * y);
    squared = Single(x * x + squared);
    squared = Single(z * z + squared);
    if (!(squared > limit))
        return 0;
    Watch(stores, run, v, 12);
    // Too long: make each number smaller by the same amount
    double scale = Single(length / Single(std::sqrt(squared)));
    stores.Store32(v + 0, SingleBits(Single(x * scale)));
    stores.Store32(v + 4, SingleBits(Single(y * scale)));
    stores.Store32(v + 8, SingleBits(Single(z * scale)));
    return 1;
})

// Turns a vector around an axis.
//   In:  r3 the vector, changed in place; r4 the axis (length 1); f1 sine and f2 cosine of the angle
//   Out: r3 unchanged
H3_REPLACE_STORES(8209B278, vector3d_rotate_about_axis, {
    uint32_t v = ctx.r3.u32, a = ctx.r4.u32;
    double sine = ctx.f1.f64, cosine = ctx.f2.f64;
    Watch(stores, run, v, 12);
    StoreOverlay memory(stores);
    // This is Rodrigues' formula: result = v * cos + axis * (axis . v) * (1 - cos) - (v x axis) * sin. The steps are
    // in the original's order, because another order changes the last digit; the f names are its registers
    double ay = Real(memory, a + 4), ax = Real(memory, a + 0);
    double vx = Real(memory, v + 0), vz = Real(memory, v + 8);
    double f4 = Single(vx * cosine);
    double az = Real(memory, a + 8);
    // axis . v: how much of v goes along the axis (finished in f12)
    double f31 = Single(ay * vz);
    double f6 = Single(vx * az);
    double f7 = Single(Real(kRealOne) - cosine);
    double vy = Real(memory, v + 4);
    double f8 = Single(ay * vy);
    double f5 = Single(ax * vy);
    double f3 = Single(ax * vx + f8);
    // v x axis, the cross product: f11, f8 and f10 are its x, y and z
    double f10 = Single(vx * ay - f5);
    f8 = Single(ax * vz - f6);
    f6 = Single(vz * cosine);
    double f12 = Single(az * vz + f3);
    double f11 = Single(vy * az - f31);
    f12 = Single(f12 * f7);
    // Put the three parts together for x...
    double r = Single(ax * f12 + f4);
    r = NegatedMultiplySubtract(f11, sine, r);
    // "Not a number" (NaN) can have different bits here than on the console: let the original function handle it
    if (std::isnan(r))
        return std::nullopt;
    StoreReal(memory, v + 0, r);
    // ... for y...
    r = Single(f12 * Real(memory, a + 4));
    r = Single(vy * cosine + r);
    r = NegatedMultiplySubtract(f8, sine, r);
    if (std::isnan(r))
        return std::nullopt;
    StoreReal(memory, v + 4, r);
    // ... and for z
    r = Single(Real(memory, a + 8) * f12 + f6);
    r = NegatedMultiplySubtract(f10, sine, r);
    if (std::isnan(r))
        return std::nullopt;
    StoreReal(memory, v + 8, r);
    return v;
})

namespace
{
    // A direction at right angles to another one. (The code of vector3d_perpendicular)
    void Perpendicular(StoreOverlay& memory, uint32_t v, uint32_t out)
    {
        // Which of the three numbers is the smallest? Make that one 0, swap the other two and turn one around. The
        // result is square to v, because the two products cancel out
        uint32_t yBits = memory.Load32(v + 4), zBits = memory.Load32(v + 8);
        double ax = std::fabs(Real(memory, v + 0)), ay = std::fabs(Real(memory, v + 4)), az = std::fabs(Real(memory, v + 8));
        uint32_t zero = SingleBits(Real(kRealZero));
        // x is the smallest: (0, z, -y)
        if (!(ax > ay) && !(ax > az))
        {
            memory.Store32(out + 0, zero);
            CopyReal(memory, out + 4, v + 8);
            CopyNegatedReal(memory, out + 8, v + 4);
        }
        // y is the smallest: (-z, 0, x)
        else if (!(ay > az))
        {
            memory.Store32(out + 0, NegatedBits(zBits));
            memory.Store32(out + 4, zero);
            CopyReal(memory, out + 8, v + 0);
        }
        else
        {
            // z is the smallest: (y, -x, 0)
            memory.Store32(out + 0, objects::FloatRegisterBits(yBits));
            CopyNegatedReal(memory, out + 4, v + 0);
            memory.Store32(out + 8, zero);
        }
    }
}

// Gives some vector that is square to another one. There are many; this picks one that is easy to work out.
//   In:  r3 the vector
//   Out: r4 the answer (not length 1); r3 = r4
H3_REPLACE_STORES(820F7D68, vector3d_perpendicular, {
    uint32_t v = ctx.r3.u32, out = ctx.r4.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    Perpendicular(memory, v, out);
    return out;
})

// Grows a box until a point is inside.
//   In:  r3 the box {least x, most x, least y, most y, least z, most z}, changed in place; r4 the point
//   Out: r3 unchanged
H3_REPLACE_STORES(82112CC8, real_rectangle3d_enclose_point, {
    uint32_t bounds = ctx.r3.u32, point = ctx.r4.u32;
    Watch(stores, run, bounds, 24);
    StoreOverlay memory(stores);
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        // For each axis the box keeps least and most next to each other
        uint32_t lower = bounds + axis * 8, upper = lower + 4, p = point + axis * 4;
        // The point is lower than the least: that becomes the new least
        if (Real(memory, lower) > Real(memory, p))
            CopyReal(memory, lower, p);
        // The same for the most
        if (Real(memory, upper) < Real(memory, p))
            CopyReal(memory, upper, p);
    }
    return bounds;
})

// Moves a number toward another, but only by so much at a time.
//   In:  r3 address of the number; f1 where it should go; f2 the largest step
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(820F0608, real_approach, {
    uint32_t value = ctx.r3.u32;
    double target = ctx.f1.f64, step = ctx.f2.f64;
    Watch(stores, run, value, 4);
    double current = Real(value);
    double lowest = -step;
    // How far there is to go, but no further down than one step
    double difference = Single(target - current);
    double clamped = difference > lowest ? difference : lowest;
    double result;
    // Further up than one step: take one step up
    if (!(clamped < step))
        result = Single(current + step);
    // Further down than one step: take one step down
    else if (!(difference > lowest))
        result = Single(current + lowest);
    else
        // Close enough: go all the way
        result = Single(current + difference);
    stores.Store32(value, SingleBits(result));
    return value;
})

namespace
{
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealNegativeEpsilon = 0x8273A1C4;  // -0.0001
    // 0x820221FC + 8412: 2.0.
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kCurrentView = 0x828C46DC;  // what is drawn now: the camera (+332 where, +344 forward, +356 up), and for whom

    // Makes a direction 1 long: divide it by its length, and return the length. If that is nearly 0, the
    // direction stays as it is, or becomes the one at "fallback", and the result is 0
    std::optional<float> Normalize(GuestStores& stores, Run run, uint32_t v, uint32_t components, std::optional<uint32_t> fallback)
    {
        // The length, with Pythagoras: the root of x*x + y*y + z*z
        double y = Real(v + 4), x = Real(v + 0);
        double z = components == 3 ? Real(v + 8) : 0.0;
        double squared = Single(y * y);
        squared = Single(x * x + squared);
        if (components == 3)
            squared = Single(z * z + squared);
        double length = Single(std::sqrt(squared));
        // Shorter than 0.0001: there is no useful direction, and dividing by the length would go wrong
        if (std::fabs(length) < Real(kRealEpsilon))
        {
            if (fallback)
            {
                Watch(stores, run, v, 12);
                StoreOverlay memory(stores);
                for (uint32_t o = 0; o < 12; o += 4)
                    memory.Store32(v + o, memory.Load32(*fallback + o));
            }
            return objects::LoadFloat(kRealZero);
        }
        // Divide each number by the length (multiply by 1/length, as the original does)
        double inverse = Single(Real(kRealOne) / length);
        double out[3] = { Single(x * inverse), Single(y * inverse), Single(z * inverse) };
        for (uint32_t i = 0; i < components; i++)
            // Not a number: let the original function handle it
            if (std::isnan(out[i]))
                return std::nullopt;
        if (std::isnan(length))
            return std::nullopt;
        // Only for the replay check: also compare the vector with what the original leaves there
        Watch(stores, run, v, components * 4);
        for (uint32_t i = 0; i < components; i++)
            stores.Store32(v + i * 4, SingleBits(out[i]));
        return float(length);
    }

    // How large the matrix is, but never too near to 0: we want to divide by it
    double ClampedScale(double scale)
    {
        // Negative: not closer to 0 than -0.0001
        if (scale < Real(kRealZero))
        {
            double low = Real(kRealNegativeEpsilon);
            return scale > low ? low : scale;
        }
        // Positive: not closer to 0 than 0.0001
        double high = Real(kRealEpsilon);
        return scale > high ? scale : high;
    }

    // Turns a direction back out of a matrix: divide by its size, then see how far it goes forward, left and up
    // (dot products)
    std::optional<uint32_t> InverseRotate(GuestStores& stores, Run run, uint32_t m, double dx, double dy, double dz, uint32_t out)
    {
        StoreOverlay memory(stores);
        double scale = Real(memory, m + 0);
        // Undo the matrix's scale (nothing to do when it is 1)
        if (!(scale == Real(kRealOne)))
        {
            double inverse = Single(Real(kRealOne) / ClampedScale(scale));
            dx = Single(inverse * dx);
            dy = Single(inverse * dy);
            dz = Single(inverse * dz);
        }
        double r[3];
        for (uint32_t axis = 0; axis < 3; axis++)
        {
            // How far along each of the matrix's axes the vector goes (a dot product) is what it is "seen from" the
            // matrix
            uint32_t row = m + 4 + axis * 12;
            double v = Single(Real(memory, row + 4) * dy);
            v = Single(Real(memory, row + 8) * dz + v);
            v = Single(Real(memory, row + 0) * dx + v);
            // Not a number: let the original function handle it
            if (std::isnan(v))
                return std::nullopt;
            r[axis] = v;
        }
        Watch(stores, run, out, 12);
        for (uint32_t axis = 0; axis < 3; axis++)
            stores.Store32(out + axis * 4, SingleBits(r[axis]));
        return out;
    }
}

// Makes a vector's length 1 without changing where it points.
//   In:  r3 the vector, changed in place
//   Out: f1 the length it had, or 0 when it was too short to have a direction (then it isn't changed)
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(8209B308, vector3d_normalize, {
    // All the work is in Normalize above
    return Normalize(stores, run, ctx.r3.u32, 3, std::nullopt);
})

// The same as vector3d_normalize, for two dimensions.
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(820AE678, vector2d_normalize, {
    return Normalize(stores, run, ctx.r3.u32, 2, std::nullopt);
})

// Like vector3d_normalize, but a vector that is too short is replaced by another one.
//   In:  r3 the vector, changed in place; r4 what to use instead
//   Out: f1 the length it had, or 0
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(820D93F8, vector3d_normalize_with_fallback, {
    // All the work is in Normalize above
    return Normalize(stores, run, ctx.r3.u32, 3, ctx.r4.u32);
})

// The opposite of matrix4x3_transform_point: from "in the world" to "seen from the object".
//   In:  r3 matrix; r4 the point
//   Out: r5 the result; r3 = r5
// (name unconfirmed)
H3_REPLACE_STORES(8209FB10, matrix4x3_inverse_transform_point, {
    uint32_t m = ctx.r3.u32, p = ctx.r4.u32;
    // Take the matrix's position off first, then turn it back
    double dx = Single(Real(p + 0) - Real(m + 40));
    double dy = Single(Real(p + 4) - Real(m + 44));
    double dz = Single(Real(p + 8) - Real(m + 48));
    return InverseRotate(stores, run, m, dx, dy, dz, ctx.r5.u32);
})

// The opposite of matrix4x3_transform_vector.
//   In:  r3 matrix; r4 the direction
//   Out: r5 the result; r3 = r5
// (name unconfirmed)
H3_REPLACE_STORES(8209FBF0, matrix4x3_inverse_transform_vector, {
    uint32_t m = ctx.r3.u32, v = ctx.r4.u32;
    return InverseRotate(stores, run, m, Real(v + 0), Real(v + 4), Real(v + 8), ctx.r5.u32);
})

// Makes the matrix that undoes another one.
//   In:  r3 matrix
//   Out: r4 the result, which may be the same place; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(820F25A0, matrix4x3_inverse, {
    uint32_t in = ctx.r3.u32, out = ctx.r4.u32;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    // The result may go over the matrix itself, so every read and write is in exactly the original's order. These
    // small helpers copy numbers the way the console's float registers do
    auto load = [&](uint32_t address) { return memory.Load32(address); };
    auto value = [](uint32_t b) {
        float f;
        std::memcpy(&f, &b, sizeof(f));
        return double(f);
    };
    auto store = [&](uint32_t address, uint32_t b) { memory.Store32(address, objects::FloatRegisterBits(b)); };
    double scale = Real(memory, in + 0);
    // The position, turned around
    double tx = -Real(memory, in + 40), ty = -Real(memory, in + 44), tz = -Real(memory, in + 48);
    double one = Real(kRealOne);
    // The scale becomes 1 / scale, and the position gets that too
    if (scale == one)
        StoreReal(memory, out + 0, one);
    else
    {
        double inverse = Single(one / ClampedScale(scale));
        StoreReal(memory, out + 0, inverse);
        tx = Single(inverse * tx);
        ty = Single(inverse * ty);
        tz = Single(inverse * tz);
    }
    // The rotation is transposed: rows and columns change places. The numbers on the diagonal stay
    store(out + 4, load(in + 4));
    store(out + 20, load(in + 20));
    store(out + 36, load(in + 36));
    // Swap the first pair...
    uint32_t in16 = load(in + 16), in8 = load(in + 8);
    store(out + 16, in8);
    store(out + 8, in16);
    // ... the second...
    uint32_t in28 = load(in + 28), in12 = load(in + 12);
    store(out + 28, in12);
    double f6 = Single(value(in12) * tz);
    double f8 = Real(memory, out + 4), f5 = Real(memory, out + 8);
    store(out + 12, in28);
    f5 = Single(f5 * tx);
    uint32_t in32 = load(in + 32);
    double f9 = Real(memory, out + 36), f7 = Real(memory, out + 20);
    double f10 = Single(value(in8) * ty + f6);
    f10 = Single(f8 * tx + f10);
    double f13 = Single(Real(memory, out + 12) * tx);
    // ... and the third. In between, the new position is being added up: the old one, turned back
    uint32_t in24 = load(in + 24);
    store(out + 32, in24);
    f8 = Single(value(in24) * tz + f5);
    store(out + 24, in32);
    f13 = Single(f9 * tz + f13);
    double f11 = Single(f7 * ty + f8);
    double f0 = Single(value(in32) * ty + f13);
    // Not a number: let the original function handle it
    if (std::isnan(f10) || std::isnan(f11) || std::isnan(f0))
        return std::nullopt;
    StoreReal(memory, out + 40, f10);
    StoreReal(memory, out + 44, f11);
    StoreReal(memory, out + 48, f0);
    return in;
})

namespace
{
    // From a quaternion to a rotation matrix: the usual formula. (The code of matrix3x3_from_quaternion.) False
    // when a number isn't one (NaN); then nothing is stored
    bool Matrix3x3FromQuaternion(StoreOverlay& memory, uint32_t out, uint32_t q)
    {
        // The quaternion's length, squared. It should be 1
        double qy = Real(memory, q + 4);
        double f0 = Single(qy * qy);
        double qx = Real(memory, q + 0), qz = Real(memory, q + 8), qw = Real(memory, q + 12);
        f0 = Single(qx * qx + f0);
        f0 = Single(qz * qz + f0);
        f0 = Single(qw * qw + f0);
        // If it isn't, this factor makes up for it. Nearly 0: use no rotation at all
        double s = f0 > Real(kRealEpsilon) ? Single(Real(kRealTwo) / f0) : Real(kRealZero);
        // The usual formula: each number of the rotation is made of products of two of x, y, z and w
        double sz = Single(qz * s), sy = Single(qy * s), sx = Single(qx * s);
        double zz = Single(qz * sz), yy = Single(qy * sy), xx = Single(qx * sx);
        double wy = Single(qw * sy), wx = Single(qw * sx), wz = Single(qw * sz);
        double xy = Single(qx * sy), xz = Single(qx * sz), yz = Single(qy * sz);
        double zzyy = Single(zz + yy), zzxx = Single(zz + xx), yyxx = Single(yy + xx);
        double one = Real(kRealOne);
        // Where each goes: forward is +0 to +8, left +12 to +20, up +24 to +32
        const std::pair<uint32_t, double> results[] = {
            { 12, Single(xy - wz) },
            { 24, Single(xz + wy) },
            { 4, Single(xy + wz) },
            { 28, Single(yz - wx) },
            { 8, Single(xz - wy) },
            { 0, Single(one - zzyy) },
            { 16, Single(one - zzxx) },
            { 20, Single(yz + wx) },
            { 32, Single(one - yyxx) },
        };
        for (const auto& [offset, v] : results)
            // Not a number: nothing is written, and the caller lets the original do it
            if (std::isnan(v))
                return false;
        for (const auto& [offset, v] : results)
            StoreReal(memory, out + offset, v);
        return true;
    }
}

// Turns a quaternion into the three axes of a rotation.
//   In:  r4 the quaternion {x, y, z, w}
//   Out: r3 {forward, left, up}; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(8209D0D0, matrix3x3_from_quaternion, {
    uint32_t out = ctx.r3.u32, q = ctx.r4.u32;
    Watch(stores, run, out, 36);
    StoreOverlay memory(stores);
    // All the work is in Matrix3x3FromQuaternion above
    if (!Matrix3x3FromQuaternion(memory, out, q))
        return std::nullopt;
    return out;
})

// Makes a matrix of where the camera is and how it is turned.
//   In:  nothing (the view that is being drawn, at 0x828C46DC)
//   Out: r3 the matrix, with scale 1; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(82153830, matrix4x3_from_current_view, {
    uint32_t out = ctx.r3.u32;
    // The camera's position is at +332 of the view, followed by its forward and up directions
    uint32_t camera = objects::Load32(kCurrentView) + 332;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    for (uint32_t o = 0; o < 12; o += 4)
        // Copy the position, forward and up
        memory.Store32(out + 40 + o, memory.Load32(camera + o));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 4 + o, memory.Load32(camera + 12 + o));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 28 + o, memory.Load32(camera + 24 + o));
    // Left is square to both: the cross product of up and forward
    double uy = Real(memory, out + 32), fx = Real(memory, out + 4), ux = Real(memory, out + 28);
    double fxuy = Single(fx * uy);
    double fy = Real(memory, out + 8), uz = Real(memory, out + 36), fz = Real(memory, out + 12);
    double uzfy = Single(uz * fy), fzux = Single(fz * ux);
    double l24 = Single(ux * fy - fxuy), l16 = Single(fz * uy - uzfy), l20 = Single(uz * fx - fzux);
    // Not a number: let the original function handle it
    if (std::isnan(l24) || std::isnan(l16) || std::isnan(l20))
        return std::nullopt;
    StoreReal(memory, out + 24, l24);
    StoreReal(memory, out + 16, l16);
    StoreReal(memory, out + 20, l20);
    // Scale 1
    StoreReal(memory, out + 0, Real(kRealOne));
    return out;
})

namespace
{
    constexpr uint32_t kRealUnitTolerance = 0x8203AA78;  // 0.001
    constexpr uint32_t kRealFloatEpsilon = 0x82000AB8;  // 2^-23, about 0.0000001
    constexpr uint32_t kRealHalfPi = 0x82000A90;  // pi / 2, a quarter of a turn
    constexpr uint32_t kRealZeroB = 0x82000AF8;  // 0.0
    constexpr uint32_t kRealPi = 0x82000B58;  // pi, half a turn
    constexpr uint32_t kArctangentCubic = 0x82014DD8;  // 0.121079
    constexpr uint32_t kArctangentQuintic = 0x82014DD4;  // 0.09352282
}

// Takes one vector from another: the way from the second point to the first.
//   In:  r3 the first; r4 the second
//   Out: r5 the result; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(8213BE28, vector3d_subtract, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    // When we are being checked: compare these places, too
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    // x, y and z, one after the other. Each is stored at once, because the result may go over one of the two vectors
    for (uint32_t o = 0; o < 12; o += 4)
    {
        double bv = Real(memory, b + o), av = Real(memory, a + o);
        StoreReal(memory, out + o, Single(av - bv));
    }
    return a;
})

namespace
{
    // vector3d_is_unit's body (sub_8212B898).
    bool VectorIsUnit(uint32_t v)
    {
        // The length squared: 1 as well when the length is 1
        double y = Real(v + 4);
        double squared = Single(y * y);
        double x = Real(v + 0), z = Real(v + 8);
        squared = Single(x * x + squared);
        squared = Single(z * z + squared);
        // How far it is from 1
        double difference = Single(squared - Real(kRealOne));
        // These bits are all on for infinity and "not a number"
        if ((SingleBits(difference) & 0x7F800000u) == 0x7F800000u)
            return false;
        return std::fabs(difference) < Real(kRealUnitTolerance);
    }
}

// Tells whether a vector's length is 1, or very nearly.
//   In:  r3 the vector
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8212B898, vector3d_is_unit, {
    return VectorIsUnit(ctx.r3.u32) ? 1u : 0u;
})

// Gives how far a point is from a line between two points, squared (which saves working out a root).
//   In:  r3 the point; r4 where the line starts; r5 the way from its start to its end
//   Out: f1 the distance times itself
// (name unconfirmed)
H3_REPLACE_FLOAT(820D1230, point_segment_distance_squared, {
    uint32_t p = ctx.r3.u32, s = ctx.r4.u32, d = ctx.r5.u32;
    // How long the line is, squared
    double dz = Real(d + 8), dx = Real(d + 0), dy = Real(d + 4);
    double dzz = Single(dz * dz);
    double dxx = Single(dx * dx);
    double length = Single(dy * dy + dzz);
    length = Single(length + dxx);
    double result;
    // A line without a length is a point: the distance to that
    if (!(length > Real(kRealEpsilon)))
    {
        double ex = Single(Real(s + 0) - Real(p + 0));
        double ez = Single(Real(s + 8) - Real(p + 8));
        double ey = Single(Real(s + 4) - Real(p + 4));
        ez = Single(ez * ez);
        ex = Single(ex * ex + ez);
        result = Single(ey * ey + ex);
    }
    else
    {
        // The way from the line's start to the point
        double my = Single(Real(p + 4) - Real(s + 4));
        double mz = Single(Real(p + 8) - Real(s + 8));
        double mx = Single(Real(p + 0) - Real(s + 0));
        // How far along the line the closest place is: t, from 0 at the start to 1 at the end
        double dot = Single(dz * mz);
        double dd = Single(dz * dz);
        dot = Single(dy * my + dot);
        dd = Single(dy * dy + dd);
        dot = Single(dx * mx + dot);
        dd = Single(dd + dxx);
        double t = Single(dot / dd);
        // It can't be before the start or after the end
        double zero = Real(kRealZero), one = Real(kRealOne);
        if (!(t > zero))
            t = zero;
        else if (!(t < one))
            t = one;
        // The way from that place to the point, and its length squared
        t = -t;
        double rx = Single(dx * t + mx);
        double rz = Single(t * dz + mz);
        double ry = Single(t * dy + my);
        rz = Single(rz * rz);
        rx = Single(rx * rx + rz);
        result = Single(ry * ry + rx);
    }
    // Not a number: let the original function handle it
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// Turns a direction with a rotation.
//   In:  r3 {forward, left, up}; r4 the direction
//   Out: r5 the result; r3 = r5
// (name unconfirmed)
H3_REPLACE_STORES(820F3050, matrix3x3_transform_vector, {
    uint32_t m = ctx.r3.u32, v = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    // r4 == r5: the original reads a copy on its stack (below r1, never stored to again). When the result goes over
    // the direction itself, the original first makes a copy. Otherwise it reads the direction again for each axis
    bool copied = v == out;
    double copy[3] = { Real(memory, v + 0), Real(memory, v + 4), Real(memory, v + 8) };
    auto component = [&](uint32_t i) { return copied ? copy[i] : Real(memory, v + i * 4); };
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t o = axis * 4;
        // Go that far along the left, up and forward axes. The original adds them up in another order for x than for
        // y and z, which changes the last digit
        double first = axis == 0 ? component(1) : component(0);
        double f0 = Single(Real(memory, m + (axis == 0 ? 12 : o)) * first);
        double z = component(2);
        f0 = Single(Real(memory, m + 24 + o) * z + f0);
        // And the third part last
        double last = axis == 0 ? component(0) : component(1);
        f0 = Single(Real(memory, m + (axis == 0 ? 0 : 12 + o)) * last + f0);
        if (std::isnan(f0))
            return std::nullopt;
        StoreReal(memory, out + o, f0);
    }
    return out;
})

// Tells whether a straight path hits a ball.
//   In:  r3 where the path starts; r4 the way to its end; r5 the ball's middle; f1 its radius
//   Out: r3 = 1 when it does, or when it starts inside
// (name unconfirmed)
H3_REPLACE_INT(8209F098, ray_intersects_sphere, {
    uint32_t o = ctx.r3.u32, d = ctx.r4.u32, c = ctx.r5.u32;
    double radius = ctx.f1.f64;
    // The way from the ball's middle to where the path starts
    double my = Single(Real(o + 4) - Real(c + 4));
    double mz = Single(Real(o + 8) - Real(c + 8));
    double mx = Single(Real(o + 0) - Real(c + 0));
    // How far that is, squared, minus the radius squared: below 0 the path starts inside the ball
    double m2 = Single(my * my);
    m2 = Single(mz * mz + m2);
    m2 = Single(mx * mx + m2);
    double outside = NegatedMultiplySubtract(radius, radius, m2);
    double zero = Real(kRealZero);
    if (outside < zero)
        return 1;
    // Is the path going toward the ball at all? b is negative when it is
    double dy = Real(d + 4), dz = Real(d + 8), dx = Real(d + 0);
    double b = Single(dy * my);
    b = Single(dz * mz + b);
    b = Single(dx * mx + b);
    if (!(b < zero))
        return 0;
    // The length of the path, squared
    double a = Single(dy * dy);
    a = Single(dz * dz + a);
    a = Single(dx * dx + a);
    double ac = Single(a * outside);
    // The usual formula for where a line meets a ball. 0 or less: it goes past
    double discriminant = Single(b * b - ac);
    if (!(discriminant > zero))
        return 0;
    // It does hit if we go on far enough. Is that before the end of the path? This is worked out without a root
    double near = Single(-a - b);
    if (near < zero)
        return 1;
    near = Single(near * near);
    return near < discriminant ? 1u : 0u;
})

namespace
{
    // Goes a part of the way from one turn to another. (The code of quaternion_interpolate.) False when a number
    // isn't one (NaN): then the original function handles it
    bool QuaternionInterpolate(StoreOverlay& memory, uint32_t a, uint32_t b, double t, uint32_t out)
    {
        // Do the two point the same way? (their dot product)
        double ay = Real(memory, a + 4), by = Real(memory, b + 4);
        double dot = Single(by * ay);
        double bz = Real(memory, b + 8), az = Real(memory, a + 8);
        double ax = Real(memory, a + 0), bx = Real(memory, b + 0);
        double aw = Real(memory, a + 12), bw = Real(memory, b + 12);
        double s = Single(Real(kRealOne) - t);
        dot = Single(bz * az + dot);
        dot = Single(bx * ax + dot);
        dot = Single(aw * bw + dot);
        // Every rotation has two quaternions, q and -q. Use the one on the near side, or it would turn the long way
        // round
        if (dot < Real(kRealZero))
            t = -t;
        // Mix each of the four numbers: less of the first and more of the second as t grows
        double x = Single(ax * s + Single(bx * t));
        if (std::isnan(x))
            return false;
        StoreReal(memory, out + 0, x);
        // The same for y, z and w. The order of adding is the original's: it matters for the rounding
        double y = Single(s * Real(memory, a + 4));
        y = Single(Real(memory, b + 4) * t + y);
        if (std::isnan(y))
            return false;
        StoreReal(memory, out + 4, y);
        double z = Single(s * Real(memory, a + 8));
        z = Single(Real(memory, b + 8) * t + z);
        if (std::isnan(z))
            return false;
        StoreReal(memory, out + 8, z);
        double w = Single(t * Real(memory, b + 12));
        w = Single(Real(memory, a + 12) * s + w);
        if (std::isnan(w))
            return false;
        StoreReal(memory, out + 12, w);
        return true;
    }

    // Makes the four numbers of a quaternion 1 long, as they have to be for a turn. (The code of
    // quaternion_normalize.) False when a number isn't one (NaN)
    bool QuaternionNormalize(StoreOverlay& memory, uint32_t q)
    {
        // The length, squared
        double y = Real(memory, q + 4);
        double squared = Single(y * y);
        double x = Real(memory, q + 0), z = Real(memory, q + 8), w = Real(memory, q + 12);
        double zero = Real(kRealZero);
        squared = Single(x * x + squared);
        squared = Single(z * z + squared);
        squared = Single(w * w + squared);
        // All zeros: make it (0, 0, 0, 1), which means "no rotation"
        if (!(squared > zero))
        {
            uint32_t zeroBits = SingleBits(zero);
            memory.Store32(q + 0, zeroBits);
            memory.Store32(q + 4, zeroBits);
            memory.Store32(q + 8, zeroBits);
            memory.Store32(q + 12, SingleBits(Real(kRealOne)));
            return true;
        }
        // Divide each number by the length
        double inverse = Single(Real(kRealOne) / Single(std::sqrt(squared)));
        double r[4] = { Single(x * inverse), Single(y * inverse), Single(z * inverse), Single(w * inverse) };
        for (double v : r)
            if (std::isnan(v))
                return false;
        for (uint32_t i = 0; i < 4; i++)
            memory.Store32(q + i * 4, SingleBits(r[i]));
        return true;
    }
}

// Gives a rotation somewhere between two others. The result still has to be normalized.
//   In:  r3 and r4 the two quaternions; f1 how far, 0 to 1
//   Out: r6 the result; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(8210FCB0, quaternion_interpolate, {
    uint32_t out = ctx.r6.u32;
    Watch(stores, run, out, 16);
    StoreOverlay memory(stores);
    // All the work is in QuaternionInterpolate above
    if (!QuaternionInterpolate(memory, ctx.r3.u32, ctx.r4.u32, ctx.f1.f64, out))
        return std::nullopt;
    return ctx.r3.u32;
})

// Makes a quaternion's length 1, as it has to be to stand for a rotation.
//   In:  r3 the quaternion, changed in place; all zeros become "no rotation"
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(8210FD50, quaternion_normalize, {
    uint32_t q = ctx.r3.u32;
    Watch(stores, run, q, 16);
    StoreOverlay memory(stores);
    // All the work is in QuaternionNormalize above
    if (!QuaternionNormalize(memory, q))
        return std::nullopt;
    return q;
})

// Splits a vector in two: the part that goes along a direction, and the part that is square to it.
//   In:  r3 the vector; r4 the direction (length 1)
//   Out: r5 the part along it, r6 the rest; either may be 0 when it isn't wanted; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(82127D60, vector3d_project, {
    uint32_t v = ctx.r3.u32, n = ctx.r4.u32, parallel = ctx.r5.u32, perpendicular = ctx.r6.u32;
    // Only for the replay check: also compare the results with what the original leaves there
    if (parallel != 0)
        Watch(stores, run, parallel, 12);
    if (perpendicular != 0)
        Watch(stores, run, perpendicular, 12);
    StoreOverlay memory(stores);
    // When the caller doesn't want the part along the direction, it still has to be kept somewhere
    double local[3] = {};
    auto storeParallel = [&](uint32_t i, double value) {
        if (parallel != 0)
            StoreReal(memory, parallel + i * 4, value);
        else
            local[i] = double(float(value));
    };
    auto loadParallel = [&](uint32_t i) { return parallel != 0 ? Real(memory, parallel + i * 4) : local[i]; };
    // How much of the vector goes along the direction (their dot product)
    double ny = Real(memory, n + 4), vy = Real(memory, v + 4);
    double dot = Single(vy * ny);
    double nx = Real(memory, n + 0), vx = Real(memory, v + 0);
    double nz = Real(memory, n + 8), vz = Real(memory, v + 8);
    dot = Single(vx * nx + dot);
    dot = Single(nz * vz + dot);
    // That much of the direction is the first part. For x, y and z. A number that isn't valid is left to the original
    double px = Single(nx * dot);
    if (std::isnan(px))
        return std::nullopt;
    storeParallel(0, px);
    double py = Single(dot * Real(memory, n + 4));
    if (std::isnan(py))
        return std::nullopt;
    storeParallel(1, py);
    double pz = Single(Real(memory, n + 8) * dot);
    if (std::isnan(pz))
        return std::nullopt;
    storeParallel(2, pz);
    // The second part is what is left when the first is taken off
    if (perpendicular == 0)
        return v;
    for (uint32_t i = 0; i < 3; i++)
    {
        double p = loadParallel(i);
        StoreReal(memory, perpendicular + i * 4, Single(Real(memory, v + i * 4) - p));
    }
    return v;
})

// Gives the angle of a 2D direction (atan2), quickly and with a small error.
//   In:  f1 y; f2 x
//   Out: f1 the angle in radians, from minus pi to pi
// (name unconfirmed)
H3_REPLACE_FLOAT(82612A88, arctangent2, {
    double y = ctx.f1.f64, x = ctx.f2.f64;
    // Work with positive numbers first
    double ay = std::fabs(y), ax = std::fabs(x);
    double epsilon = Real(kRealFloatEpsilon);
    double cubic = Real(kArctangentCubic), quintic = Real(kArctangentQuintic);
    double angle;
    // Closer to the y axis than to the x axis: work out the angle from the y axis
    if (ay > ax)
    {
        // A small number added keeps it from dividing by 0
        double ratio = Single(ax / Single(ay + epsilon));
        double r2 = Single(ratio * ratio);
        double r3 = Single(r2 * ratio);
        // Two steps of the series for the arctangent. That is accurate enough for a ratio from 0 to 1
        angle = NegatedMultiplySubtract(r2, cubic, ratio);
        angle = NegatedMultiplySubtract(r3, quintic, angle);
        // The angle from the x axis is a quarter turn minus that
        angle = Single(Real(kRealHalfPi) - angle);
    }
    else
    {
        // Closer to the x axis: the same, straight away
        double ratio = Single(ay / Single(ax + epsilon));
        double r2 = Single(ratio * ratio);
        double r3 = Single(r2 * ratio);
        angle = NegatedMultiplySubtract(r2, cubic, ratio);
        angle = NegatedMultiplySubtract(r3, quintic, angle);
    }
    // Now put the signs back: left of the y axis, and below the x axis
    double zero = Real(kRealZeroB);
    if (x < zero)
        angle = Single(Real(kRealPi) - angle);
    double result = y < zero ? -angle : angle;
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// The opposite of matrix3x3_transform_vector: turns a direction back.
//   In:  r3 {forward, left, up}; r4 the direction
//   Out: r5 the result; r3 = r5
// (name unconfirmed)
H3_REPLACE_STORES(821ECF88, matrix3x3_transform_vector_transposed, {
    uint32_t m = ctx.r3.u32, v = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    // When the result goes over the direction itself, the original first makes a copy
    bool copied = v == out;
    double copy[3] = { Real(memory, v + 0), Real(memory, v + 4), Real(memory, v + 8) };
    auto component = [&](uint32_t i) { return copied ? copy[i] : Real(memory, v + i * 4); };
    // The terms in the original's order: (row element, vector component).
    static constexpr uint32_t kTerms[3][3] = { { 1, 2, 0 }, { 0, 2, 1 }, { 0, 2, 1 } };
    for (uint32_t row = 0; row < 3; row++)
    {
        uint32_t r = m + row * 12;
        // How far along each axis the direction goes (a dot product), added up in the original's order
        double f0 = Single(Real(memory, r + kTerms[row][0] * 4) * component(kTerms[row][0]));
        f0 = Single(Real(memory, r + kTerms[row][1] * 4) * component(kTerms[row][1]) + f0);
        f0 = Single(Real(memory, r + kTerms[row][2] * 4) * component(kTerms[row][2]) + f0);
        if (std::isnan(f0))
            return std::nullopt;
        StoreReal(memory, out + row * 4, f0);
    }
    return out;
})

// Makes the 3x3 matrix that undoes another one, of any kind (not only rotations).
//   In:  r3 matrix; f1 its determinant, which the caller has already worked out
//   Out: r5 the result; r3 = r5
// (name unconfirmed)
H3_REPLACE_STORES(821ECE48, matrix3x3_inverse_from_determinant, {
    uint32_t m = ctx.r3.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 36);
    StoreOverlay memory(stores);
    // When the result goes over the matrix itself, the original first makes a copy
    bool copied = m == out;
    double copy[9];
    for (uint32_t k = 0; k < 9; k++)
        copy[k] = Real(memory, m + k * 4);
    auto element = [&](uint32_t row, uint32_t column) {
        uint32_t k = row * 3 + column;
        return copied ? copy[k] : Real(memory, m + k * 4);
    };
    // Everything is divided by the determinant
    double scale = Single(Real(kRealOne) / ctx.f1.f64);
    for (uint32_t i = 0; i < 3; i++)
    {
        // The rows after and before this one; after the last comes the first
        uint32_t i1 = i < 2 ? i + 1 : 0, i0 = i > 0 ? i - 1 : 2;
        for (uint32_t j = 0; j < 3; j++)
        {
            uint32_t j1 = j < 2 ? j + 1 : 0, j0 = j > 0 ? j - 1 : 2;
            // Leave out this row and column. What is left is a 2x2 matrix, and its own determinant is the number we
            // need. It goes to the place with row and column swapped
            double product = Single(element(i1, j0) * element(i0, j1));
            double cofactor = Single(element(i1, j1) * element(i0, j0) - product);
            double value = Single(cofactor * scale);
            if (std::isnan(value))
                return std::nullopt;
            StoreReal(memory, out + (j * 3 + i) * 4, value);
        }
    }
    return out;
})

namespace
{
    // Makes a direction 1 long, like Normalize above, for callers that have just stored it
    std::optional<double> NormalizeThrough(StoreOverlay& memory, uint32_t v)
    {
        // The length, with Pythagoras
        double y = Real(memory, v + 4), x = Real(memory, v + 0), z = Real(memory, v + 8);
        double squared = Single(y * y);
        squared = Single(x * x + squared);
        squared = Single(z * z + squared);
        double length = Single(std::sqrt(squared));
        // Shorter than 0.0001: there is no useful direction
        if (std::fabs(length) < Real(kRealEpsilon))
            return Real(kRealZero);
        // Divide each number by the length
        double inverse = Single(Real(kRealOne) / length);
        double out[3] = { Single(x * inverse), Single(y * inverse), Single(z * inverse) };
        for (double value : out)
            if (std::isnan(value))
                return std::nullopt;
        if (std::isnan(length))
            return std::nullopt;
        for (uint32_t i = 0; i < 3; i++)
            StoreReal(memory, v + i * 4, out[i]);
        return length;
    }
}

// Repairs a rotation that has become a little crooked: all axes length 1 and square to each other again.
//   In:  r3 {forward, left, up}, changed in place. Forward keeps its direction
//   Out: r3 = 1, or 0 when an axis had no length
// (name unconfirmed)
H3_REPLACE_STORES(821ECBA0, matrix3x3_orthonormalize, {
    uint32_t m = ctx.r3.u32;
    uint32_t forward = m, left = m + 12, up = m + 24;
    Watch(stores, run, m, 36);
    StoreOverlay memory(stores);
    double zero = Real(kRealZero);
    // Make forward's length 1. If it had none, there is nothing to repair
    std::optional<double> length = NormalizeThrough(memory, forward);
    if (!length)
        return std::nullopt;
    bool degenerate = *length == zero;
    // The same for up
    if (!NormalizeThrough(memory, up))
        return std::nullopt;
    // Take the part of up that goes along forward off it, so that the two are square to each other
    double fz = Real(memory, forward + 8), fy = Real(memory, forward + 4), fx = Real(memory, forward + 0);
    double dot = Single(Real(memory, up + 8) * fz);
    dot = Single(Real(memory, up + 4) * fy + dot);
    double ux = Real(memory, up + 0);
    dot = Single(ux * fx + dot);
    double sx = Single(fx * dot), sy = Single(fy * dot), sz = Single(fz * dot);
    StoreReal(memory, up + 0, Single(ux - sx));
    StoreReal(memory, up + 4, Single(Real(memory, up + 4) - sy));
    StoreReal(memory, up + 8, Single(Real(memory, up + 8) - sz));
    // That made it shorter, so make its length 1 again
    length = NormalizeThrough(memory, up);
    if (!length)
        return std::nullopt;
    degenerate |= *length == zero;
    // Left is square to both: the cross product of up and forward
    fy = Real(memory, forward + 4), fx = Real(memory, forward + 0), fz = Real(memory, forward + 8);
    ux = Real(memory, up + 0);
    double uy = Real(memory, up + 4), uz = Real(memory, up + 8);
    double zx = Single(fz * ux), yx = Single(uy * fx), zy = Single(uz * fy);
    double ly = Single(uz * fx - zx), lz = Single(ux * fy - yx), lx = Single(fz * uy - zy);
    if (std::isnan(lx) || std::isnan(ly) || std::isnan(lz))
        return std::nullopt;
    StoreReal(memory, left + 4, ly);
    StoreReal(memory, left + 8, lz);
    StoreReal(memory, left + 0, lx);
    // Its length is nearly 1 already; make it exactly that
    length = NormalizeThrough(memory, left);
    if (!length)
        return std::nullopt;
    degenerate |= *length == zero;
    return degenerate ? 0u : 1u;
})

// Makes a matrix from a position and a rotation, with scale 1.
//   In:  r4 the position; r5 the quaternion
//   Out: r3 the matrix; r3 = its rotation part (+4)
// (name unconfirmed)
H3_REPLACE_STORES(8209D068, matrix4x3_from_point_and_quaternion, {
    uint32_t out = ctx.r3.u32, point = ctx.r4.u32, q = ctx.r5.u32;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    // The rotation goes at +4 of the matrix
    if (!Matrix3x3FromQuaternion(memory, out + 4, q))
        return std::nullopt;
    // Copy the three numbers
    for (uint32_t o = 0; o < 12; o += 4)
        // The original first sets the position to 0, and then writes the real one over it
        CopyReal(memory, out + 40 + o, kRealZero);
    CopyReal(memory, out + 0, kRealOne);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 40 + o, memory.Load32(point + o));
    return out + 4;
})

// Makes a matrix from an "orientation", the form animations keep: rotation, position and scale.
//   In:  r4 orientation {+0 quaternion, +16 position, +28 scale}
//   Out: r3 the matrix; r3 = its rotation part (+4)
// (name unconfirmed)
H3_REPLACE_STORES(820DBB28, matrix4x3_from_orientation, {
    uint32_t out = ctx.r3.u32, orientation = ctx.r4.u32;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    // The rotation goes at +4 of the matrix
    if (!Matrix3x3FromQuaternion(memory, out + 4, orientation))
        return std::nullopt;
    for (uint32_t o = 0; o < 12; o += 4)
        // Then the position, and the scale at the start
        memory.Store32(out + 40 + o, memory.Load32(orientation + 16 + o));
    CopyReal(memory, out + 0, orientation + 28);
    return out + 4;
})

// Gives an orientation somewhere between two others. This is how animations blend.
//   In:  r3 and r4 the orientations {+0 quaternion, +16 position, +28 scale}; f1 how far, 0 to 1
//   Out: r6 the result; r3 = r6
// (name unconfirmed)
H3_REPLACE_STORES(8210FC30, orientation_interpolate, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r6.u32;
    double t = ctx.f1.f64;
    Watch(stores, run, out, 32);
    StoreOverlay memory(stores);
    // The rotation: mix, then make its length 1 again
    if (!QuaternionInterpolate(memory, a, b, t, out) || !QuaternionNormalize(memory, out))
        return std::nullopt;
    // Position (+16 to +24) and scale (+28): go `t` of the way from the first to the second
    for (uint32_t o = 16; o <= 28; o += 4)
    {
        double from = Real(memory, a + o);
        double value = Single(Single(Real(memory, b + o) - from) * t + from);
        if (std::isnan(value))
            return std::nullopt;
        StoreReal(memory, out + o, value);
    }
    return out;
})

// Tells whether two vectors both have length 1 and are square to each other, as forward and up should be.
//   In:  r3 and r4 the vectors
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8212B7D0, vectors_are_perpendicular_units, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Both need length 1
    if (!VectorIsUnit(a) || !VectorIsUnit(b))
        return 0;
    // Their dot product is 0 when they are square to each other
    double dot = Single(Real(a + 4) * Real(b + 4));
    dot = Single(Real(a + 8) * Real(b + 8) + dot);
    dot = Single(Real(a + 0) * Real(b + 0) + dot);
    // These bits are all on for infinity and "not a number"
    if ((SingleBits(dot) & 0x7F800000u) == 0x7F800000u)
        return 0;
    return std::fabs(dot) < Real(kRealUnitTolerance) ? 1u : 0u;
})

// Gives the shortest rotation that turns one direction into another.
//   In:  r4 the first direction; r5 the second (both length 1)
//   Out: r3 the quaternion; r3 = r4, or unchanged when the two are opposite
// (name unconfirmed)
H3_REPLACE_STORES(820F82A8, quaternion_from_vectors, {
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    uint32_t out = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    Watch(stores, run, out, 16);
    StoreOverlay memory(stores);
    // How much the two point the same way (their dot product)
    double bx = Real(b + 0), by = Real(b + 4), bz = Real(b + 8);
    double ax = Real(a + 0), ay = Real(a + 4), az = Real(a + 8);
    double zero = Real(kRealZero);
    double dot = Single(bx * ax);
    dot = Single(ay * by + dot);
    dot = Single(bz * az + dot);
    // A formula that gives the quaternion without working out the angle itself
    double sum = Single(dot + Real(kRealOne));
    double two = Real(kRealTwo);
    double squared = Single(sum * two) > zero ? Single(sum * two) : zero;
    double s = Single(std::sqrt(squared));
    // They are opposite: a half turn about any axis that is square to the first will do
    if (s < Real(kRealThousandth))
    {
        Perpendicular(memory, a, out);
        StoreReal(memory, out + 12, zero);
        return out;
    }
    double inverse = Single(Real(kRealOne) / s);
    double w = Single(s * Real(kRealHalf));
    // The axis to turn about is square to both: their cross product
    double f5 = Single(az * by);
    double f9 = Single(ay * bx);
    double f6 = Single(bz * ax);
    double cx = Single(bz * ay - f5);
    double cz = Single(by * ax - f9);
    double cy = Single(az * bx - f6);
    double x = Single(cx * inverse), z = Single(cz * inverse), y = Single(cy * inverse);
    // Not a number: let the original function handle it
    if (std::isnan(w) || std::isnan(cx) || std::isnan(x) || std::isnan(y) || std::isnan(z))
        return std::nullopt;
    // The original writes x twice: first without the division by s, then with it
    StoreReal(memory, out + 12, w);
    StoreReal(memory, out + 0, cx);
    StoreReal(memory, out + 0, x);
    StoreReal(memory, out + 8, z);
    StoreReal(memory, out + 4, y);
    return a;
})

// Gives the direction square to another one that points up the most.
//   In:  r3 the vector
//   Out: r4 the answer; r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(8209AED0, vector3d_up_perpendicular, {
    constexpr uint32_t kFallback = 0x8203AACC;  // (1, 0, 0): forward
    uint32_t v = ctx.r3.u32, out = ctx.r4.u32;
    double vx = Real(v + 0), vy = Real(v + 4), vz = Real(v + 8);
    // Not a number: let the original function handle it
    if (std::isnan(vx) || std::isnan(vy) || std::isnan(vz))
        return std::nullopt;
    double zero = Real(kRealZero);
    // First a level direction at right angles to it: (y, -x, 0). Make that 1 long
    double sx = Single(-vx), sy = Single(vy), sz = zero;
    double squared = Single(sx * sx);
    squared = Single(sy * sy + squared);
    squared = Single(sz * sz + squared);
    double length = Single(std::sqrt(squared));
    double ux, uy, uz;
    // The vector goes straight up or down, so every horizontal direction will do: the game has a fixed one
    if (std::fabs(length) < Real(kRealEpsilon))
    {
        // f1 = 0.0 == 0.0: the fallback words.
        ux = Real(kFallback + 0);
        uy = Real(kFallback + 4);
        uz = Real(kFallback + 8);
    }
    else
    {
        // Divide by the length, and it is 1 long
        double inverse = Single(Real(kRealOne) / length);
        ux = Single(sy * inverse);
        uy = Single(sx * inverse);
        uz = Single(sz * inverse);
        if (std::isnan(ux) || std::isnan(uy) || std::isnan(uz) || std::isnan(length))
            return std::nullopt;
    }
    // The cross product of the vector and that is square to both, so it points as much up as it can
    double f9 = Single(vx * uy);
    double f8 = Single(vz * ux);
    double f7 = Single(vy * uz);
    double z = Single(vy * ux - f9);
    double y = Single(vx * uz - f8);
    double x = Single(vz * uy - f7);
    if (std::isnan(x) || std::isnan(y) || std::isnan(z))
        return std::nullopt;
    // Only for the tests: say which memory may change
    Watch(stores, run, out, 12);
    stores.Store32(out + 8, SingleBits(z));
    stores.Store32(out + 4, SingleBits(y));
    stores.Store32(out + 0, SingleBits(x));
    return out;
})

// Finds the place on a line (or the single point) that is closest to somebody who listens: a long thing, such as a river, sounds
// from its nearest place.
//   In:  r3 where the sound comes from {+2 kind: 0 point, 1 and 2 line, +12 start, +24 its rotation, +56 its length}; r4 which
//        listener (80 bytes each, at *0x827D1F10; the position is at +224)
//   Out: r5 the place; r3 = r3, or for a line an address on the original's stack
// (name after what it does)
H3_REPLACE_STORES(8213B830, sound_get_closest_place_to_listener, {
    constexpr uint32_t kRecords = 0x827D1F10;  // the sound system: the listeners (80 bytes each) and its time
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    uint32_t segment = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    // Only three kinds have a place
    uint32_t type = uint32_t(int32_t(objects::LoadS8(segment + 2)));
    if (type >= 3)
        return segment;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    // A single point: that is the answer
    if (type < 1)
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(out + o, memory.Load32(segment + 12 + o));
        return segment;
    }
    // A line. Its direction is the "up" axis of its rotation, which the original works out on its stack
    uint32_t matrix = ctx.r1.u32 - 128 + 80;
    GuestStores scratch;
    StoreOverlay stack(scratch);
    if (!Matrix3x3FromQuaternion(stack, matrix, segment + 24))
        return std::nullopt;
    double length = Real(segment + 56);
    double ux = Real(stack, matrix + 24), uy = Real(stack, matrix + 28), uz = Real(stack, matrix + 32);
    // The listener: 80 bytes each (index * 5 * 16)
    uint32_t listener = (index * 5) * 16 + objects::Load32(kRecords);
    double zero = Real(kRealZero);
    double t = zero;
    // How far along the line the closest place is, from 0 to 1. A line without a length stays at 0
    if (!(length < Real(kRealThousandth)))
    {
        // From the start of the line to the listener. How much of that goes along the line?
        double dx = Single(Real(listener + 224) - Real(segment + 12));
        double dz = Single(Real(listener + 232) - Real(segment + 20));
        double dy = Single(Real(listener + 228) - Real(segment + 16));
        dz = Single(uz * dz);
        double dot = Single(ux * dx + dz);
        dot = Single(uy * dy + dot);
        dot = Single(dot / length);
        // Not before the start, and not behind the end
        if (dot > zero)
        {
            double one = Real(kRealOne);
            t = dot < one ? dot : one;
        }
    }
    // Go that far from the start Start + direction * length * t, for x, y and z. A number that isn't valid is left to
    // the original
    double scaled = Single(length * t);
    double x = Single(ux * scaled + Real(memory, segment + 12));
    if (std::isnan(x))
        return std::nullopt;
    StoreReal(memory, out + 0, x);
    double y = Single(uy * scaled + Real(memory, segment + 16));
    if (std::isnan(y))
        return std::nullopt;
    StoreReal(memory, out + 4, y);
    double z = Single(uz * scaled + Real(memory, segment + 20));
    if (std::isnan(z))
        return std::nullopt;
    StoreReal(memory, out + 8, z);
    return matrix;
})

namespace
{
    constexpr uint32_t kRealShortScale = 0x820330B0;  // 32767.0
    constexpr uint32_t kRealShortInverse = 0x8203E1CC;  // 1 / 32767

    namespace ppc = h3::native::cseries::ppc;
}

// Makes a rotation small: four floats become four 16-bit numbers. See quaternion_shorts_to_matrix.
//   In:  r4 the quaternion, normalized in place
//   Out: r3 the four numbers, -32767 to 32767 for -1 to 1; r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(82336098, quaternion_normalize_pack_shorts, {
    // Graphics code uses another way of rounding very small numbers: let the original function handle that
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 96, out = ctx.r3.u32, q = ctx.r4.u32;
    StoreOverlay memory(stores);
    // What the original leaves on the stack; the check compares that too
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // Make the length 1, so every number is between -1 and 1
    if (!QuaternionNormalize(memory, q))
        return std::nullopt;
    double scale = Real(kRealShortScale);
    for (uint32_t i = 0; i < 4; i++)
    {
        // Times 32767, the largest 16-bit number, dropping what comes after the point. It goes over the stack as
        // well
        int32_t value = ppc::Fctiwz(Single(Real(memory, q + 4 * i) * scale));
        uint64_t bits = uint64_t(int64_t(value));
        memory.Store32(frame + 80, uint32_t(bits >> 32));
        memory.Store32(frame + 84, uint32_t(bits));
        memory.Store16(out + 2 * i, uint16_t(memory.Load16(frame + 86)));
    }
    return q;
})

// Makes a matrix from a rotation kept as four 16-bit numbers, at the origin and with scale 1.
//   In:  r3 the four numbers
//   Out: r4 the matrix; r3 = its rotation part (+4)
// (name unconfirmed)
H3_REPLACE_STORES(82336128, quaternion_shorts_to_matrix, {
    // Graphics code uses another way of rounding very small numbers: let the original function handle that
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 144, source = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    // What the original leaves on the stack; the check compares that too
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // Read the four 16-bit numbers. The original puts them on the stack to turn them into floats
    int64_t s[4];
    for (uint32_t i = 0; i < 4; i++)
        s[i] = int16_t(memory.Load16(source + 2 * i));
    const uint32_t spill[4] = { 80, 88, 96, 112 };
    for (uint32_t i = 0; i < 4; i++)
    {
        memory.Store32(frame + spill[i], uint32_t(uint64_t(s[i]) >> 32));
        memory.Store32(frame + spill[i] + 4, uint32_t(uint64_t(s[i])));
    }
    // Times 1/32767 gives -1 to 1 again
    double scale = Real(kRealShortInverse);
    uint32_t q = frame + 112;
    for (uint32_t i = 0; i < 4; i++)
        StoreReal(memory, q + 4 * i, Single(Single(double(s[i])) * scale));
    // The rounding changed the length a little: make it 1 again, then turn it into a rotation
    if (!QuaternionNormalize(memory, q) || !Matrix3x3FromQuaternion(memory, out + 4, q))
        return std::nullopt;
    // Position 0, 0, 0 and scale 1
    uint32_t zero = SingleBits(Real(kRealZero));
    StoreReal(memory, out + 40, Real(kRealZero));
    memory.Store32(out + 44, zero);
    memory.Store32(out + 48, zero);
    StoreReal(memory, out + 0, Real(kRealOne));
    return out + 4;
})
