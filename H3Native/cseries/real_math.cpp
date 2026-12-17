// Real math helpers: matrix4x3 transforms and construction, vector
// rotation, clamping and perpendiculars, bounds and approach
// (docs/ROADMAP.md 6.2, cseries math), decompiled as H3_REPLACE_STORES
// (replace.h). Float code replicates the recompiler's ops: every single-
// precision op rounds to float (Single), fmadds / fmsubs / fnmsubs are the
// double expression rounded once, compares use the recompiled branch sense
// (bgt / ble taken on NaN only for ble). Reads go through a StoreOverlay
// so outputs aliasing inputs read what the original reads. real_matrix4x3:
// +0 scale, +4 forward, +16 left, +28 up, +40 position. Names are guesses
// from Halo's real_math ("name unconfirmed").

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

    // lis -32254 = 0x82020000: + 9500 (0.0), + 8700 (1.0).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // stfs of a double register.
    void StoreReal(StoreOverlay& memory, uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }
    // lfs then stfs of the word at from (a signaling NaN comes back quiet).
    void CopyReal(StoreOverlay& memory, uint32_t address, uint32_t from)
    {
        memory.Store32(address, objects::FloatRegisterBits(memory.Load32(from)));
    }
    // lfs, fneg, stfs.
    void CopyNegatedReal(StoreOverlay& memory, uint32_t address, uint32_t from)
    {
        memory.Store32(address, objects::FloatRegisterBits(memory.Load32(from)) ^ 0x80000000u);
    }
    // lfs, fneg, stfs of a register loaded earlier (its bits).
    uint32_t NegatedBits(uint32_t bits) { return objects::FloatRegisterBits(bits) ^ 0x80000000u; }

    // fnmsubs: -(a * b - c) rounded to single. The inner value goes
    // through a volatile so clang can't rewrite the negation as c - a * b
    // (a NaN would come out with the other sign).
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

// matrix4x3_transform_point(r3 matrix, r4 point, r5 out) -> r5: out =
// position + forward * (x s) + left * (y s) + up * (z s), s = scale.
H3_REPLACE_STORES(820ADE58, matrix4x3_transform_point, {
    uint32_t m = ctx.r3.u32, p = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    double y = Real(memory, p + 4), z = Real(memory, p + 8), x = Real(memory, p + 0);
    double scale = Real(memory, m + 0);
    y = Single(y * scale);
    z = Single(z * scale);
    x = Single(x * scale);
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t o = axis * 4;
        double v = Single(Real(memory, m + 16 + o) * y);
        v = Single(Real(memory, m + 28 + o) * z + v);
        v = Single(Real(memory, m + 4 + o) * x + v);
        v = Single(v + Real(memory, m + 40 + o));
        StoreReal(memory, out + o, v);
    }
    return out;
})

// matrix4x3_transform_vector(r3 matrix, r4 vector, r5 out) -> r5: out =
// forward * x + left * y + up * z, the vector scaled first unless the
// scale is 1.
H3_REPLACE_STORES(820ED598, matrix4x3_transform_vector, {
    uint32_t m = ctx.r3.u32, v = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    double x = Real(memory, v + 0), y = Real(memory, v + 4), z = Real(memory, v + 8);
    double scale = Real(memory, m + 0);
    if (!(scale == Real(kRealOne)))
    {
        x = Single(scale * x);
        y = Single(scale * y);
        z = Single(scale * z);
    }
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t o = axis * 4;
        double r = Single(Real(memory, m + 16 + o) * y);
        r = Single(Real(memory, m + 28 + o) * z + r);
        r = Single(Real(memory, m + 4 + o) * x + r);
        StoreReal(memory, out + o, r);
    }
    return out;
})

// matrix4x3_from_forward_and_up(r3 out, r4 forward, r5 up) -> r3: scale
// 1, forward and up copied, left = up x forward, position 0.
H3_REPLACE_STORES(820F07D0, matrix4x3_from_forward_and_up, {
    uint32_t out = ctx.r3.u32, f = ctx.r4.u32, u = ctx.r5.u32;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    StoreReal(memory, out + 0, Real(kRealOne));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 4 + o, memory.Load32(f + o));
    double zero = Real(kRealZero);
    double uy = Real(memory, u + 4), fx = Real(memory, f + 0), ux = Real(memory, u + 0);
    double fy = Real(memory, f + 4), uz = Real(memory, u + 8), fz = Real(memory, f + 8);
    double fxuy = Single(fx * uy), uzfy = Single(uz * fy), fzux = Single(fz * ux);
    StoreReal(memory, out + 24, Single(ux * fy - fxuy));
    StoreReal(memory, out + 16, Single(fz * uy - uzfy));
    StoreReal(memory, out + 20, Single(uz * fx - fzux));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 28 + o, memory.Load32(u + o));
    for (uint32_t o = 0; o < 12; o += 4)
        StoreReal(memory, out + 40 + o, zero);
    return out;
})

// vector3d_clamp_length(r3 vector, f1 length) -> 1 when the vector was
// longer than f1 and is now scaled to it, else 0.
H3_REPLACE_STORES(820E83C0, vector3d_clamp_length, {
    uint32_t v = ctx.r3.u32;
    double length = ctx.f1.f64;
    double limit = Single(length * length);
    double y = Real(v + 4), x = Real(v + 0), z = Real(v + 8);
    double squared = Single(y * y);
    squared = Single(x * x + squared);
    squared = Single(z * z + squared);
    if (!(squared > limit))
        return 0;
    Watch(stores, run, v, 12);
    double scale = Single(length / Single(std::sqrt(squared)));
    stores.Store32(v + 0, SingleBits(Single(x * scale)));
    stores.Store32(v + 4, SingleBits(Single(y * scale)));
    stores.Store32(v + 8, SingleBits(Single(z * scale)));
    return 1;
})

// vector3d_rotate_about_axis(r3 vector, r4 axis, f1 sine, f2 cosine) ->
// r3: Rodrigues' rotation in place, v cos + axis (axis . v)(1 - cos) -
// (v x axis) sin.
H3_REPLACE_STORES(8209B278, vector3d_rotate_about_axis, {
    uint32_t v = ctx.r3.u32, a = ctx.r4.u32;
    double sine = ctx.f1.f64, cosine = ctx.f2.f64;
    Watch(stores, run, v, 12);
    StoreOverlay memory(stores);
    double ay = Real(memory, a + 4), ax = Real(memory, a + 0);
    double vx = Real(memory, v + 0), vz = Real(memory, v + 8);
    double f4 = Single(vx * cosine);
    double az = Real(memory, a + 8);
    double f31 = Single(ay * vz);
    double f6 = Single(vx * az);
    double f7 = Single(Real(kRealOne) - cosine);
    double vy = Real(memory, v + 4);
    double f8 = Single(ay * vy);
    double f5 = Single(ax * vy);
    double f3 = Single(ax * vx + f8);
    double f10 = Single(vx * ay - f5);
    f8 = Single(ax * vz - f6);
    f6 = Single(vz * cosine);
    double f12 = Single(az * vz + f3);
    double f11 = Single(vy * az - f31);
    f12 = Single(f12 * f7);
    double r = Single(ax * f12 + f4);
    r = NegatedMultiplySubtract(f11, sine, r);
    // A NaN's sign and payload depend on which operand the host picks
    // (the compiler may commute operands): the original answers those.
    if (std::isnan(r))
        return std::nullopt;
    StoreReal(memory, v + 0, r);
    r = Single(f12 * Real(memory, a + 4));
    r = Single(vy * cosine + r);
    r = NegatedMultiplySubtract(f8, sine, r);
    if (std::isnan(r))
        return std::nullopt;
    StoreReal(memory, v + 4, r);
    r = Single(Real(memory, a + 8) * f12 + f6);
    r = NegatedMultiplySubtract(f10, sine, r);
    if (std::isnan(r))
        return std::nullopt;
    StoreReal(memory, v + 8, r);
    return v;
})

namespace
{
    // vector3d_perpendicular's body (sub_820F7D68), shared with
    // quaternion_from_vectors (820F82A8).
    void Perpendicular(StoreOverlay& memory, uint32_t v, uint32_t out)
    {
        uint32_t yBits = memory.Load32(v + 4), zBits = memory.Load32(v + 8);
        double ax = std::fabs(Real(memory, v + 0)), ay = std::fabs(Real(memory, v + 4)), az = std::fabs(Real(memory, v + 8));
        uint32_t zero = SingleBits(Real(kRealZero));
        if (!(ax > ay) && !(ax > az))
        {
            memory.Store32(out + 0, zero);
            CopyReal(memory, out + 4, v + 8);
            CopyNegatedReal(memory, out + 8, v + 4);
        }
        else if (!(ay > az))
        {
            memory.Store32(out + 0, NegatedBits(zBits));
            memory.Store32(out + 4, zero);
            CopyReal(memory, out + 8, v + 0);
        }
        else
        {
            memory.Store32(out + 0, objects::FloatRegisterBits(yBits));
            CopyNegatedReal(memory, out + 4, v + 0);
            memory.Store32(out + 8, zero);
        }
    }
}

// vector3d_perpendicular(r3 vector, r4 out) -> r4: a vector perpendicular
// to r3, zero in the component of r3's smallest magnitude: (0, z, -y),
// (-z, 0, x) or (y, -x, 0).
H3_REPLACE_STORES(820F7D68, vector3d_perpendicular, {
    uint32_t v = ctx.r3.u32, out = ctx.r4.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    Perpendicular(memory, v, out);
    return out;
})

// real_rectangle3d_enclose_point(r3 bounds, r4 point) -> r3: widens
// bounds (x0, x1, y0, y1, z0, z1) to contain the point.
H3_REPLACE_STORES(82112CC8, real_rectangle3d_enclose_point, {
    uint32_t bounds = ctx.r3.u32, point = ctx.r4.u32;
    Watch(stores, run, bounds, 24);
    StoreOverlay memory(stores);
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t lower = bounds + axis * 8, upper = lower + 4, p = point + axis * 4;
        if (Real(memory, lower) > Real(memory, p))
            CopyReal(memory, lower, p);
        if (Real(memory, upper) < Real(memory, p))
            CopyReal(memory, upper, p);
    }
    return bounds;
})

// real_approach(r3 value, f1 target, f2 step) -> r3: value moves toward
// the target by at most step (name unconfirmed).
H3_REPLACE_STORES(820F0608, real_approach, {
    uint32_t value = ctx.r3.u32;
    double target = ctx.f1.f64, step = ctx.f2.f64;
    Watch(stores, run, value, 4);
    double current = Real(value);
    double lowest = -step;
    double difference = Single(target - current);
    double clamped = difference > lowest ? difference : lowest;
    double result;
    if (!(clamped < step))
        result = Single(current + step);
    else if (!(difference > lowest))
        result = Single(current + lowest);
    else
        result = Single(current + difference);
    stores.Store32(value, SingleBits(result));
    return value;
})

// ---------------------------------------------------------------------------
// Batch 14: normalization (H3_REPLACE_STORES_FLOAT: length in f1, the unit
// vector stored), matrix4x3 inverses, quaternion to matrix, the view
// matrix. A NaN result (sign and payload depend on the host's operand
// order) makes the original run, as for vector3d_rotate_about_axis.

namespace
{
    // lis -32254 + 9500 + 9200: 1e-4, the smallest length / scale.
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    // lis -32140 - 24124: -1e-4.
    constexpr uint32_t kRealNegativeEpsilon = 0x8273A1C4;
    // 0x820221FC + 8412: 2.0.
    constexpr uint32_t kRealTwo = 0x820242D8;
    // lis -32116 + 18140: the current view (render camera) pointer; +332
    // its position, +344 forward, +356 up.
    constexpr uint32_t kCurrentView = 0x828C46DC;

    // The vector3d / vector2d normalize body: length (fsqrts of the sum of
    // squares, y first) in f1; below 1e-4 nothing is stored and f1 is 0.
    // With fallback (820D93F8), the short vector is replaced by the three
    // words at fallback.
    std::optional<float> Normalize(GuestStores& stores, Run run, uint32_t v, uint32_t components, std::optional<uint32_t> fallback)
    {
        double y = Real(v + 4), x = Real(v + 0);
        double z = components == 3 ? Real(v + 8) : 0.0;
        double squared = Single(y * y);
        squared = Single(x * x + squared);
        if (components == 3)
            squared = Single(z * z + squared);
        double length = Single(std::sqrt(squared));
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
        double inverse = Single(Real(kRealOne) / length);
        double out[3] = { Single(x * inverse), Single(y * inverse), Single(z * inverse) };
        for (uint32_t i = 0; i < components; i++)
            if (std::isnan(out[i]))
                return std::nullopt;
        if (std::isnan(length))
            return std::nullopt;
        Watch(stores, run, v, components * 4);
        for (uint32_t i = 0; i < components; i++)
            stores.Store32(v + i * 4, SingleBits(out[i]));
        return float(length);
    }

    // The scale a matrix inverse divides by: 1e-4 below 1e-4 (and for
    // NaN), -1e-4 between -1e-4 and 0.
    double ClampedScale(double scale)
    {
        if (scale < Real(kRealZero))
        {
            double low = Real(kRealNegativeEpsilon);
            return scale > low ? low : scale;
        }
        double high = Real(kRealEpsilon);
        return scale > high ? scale : high;
    }

    // matrix4x3 inverse rotation applied to d (already translated) for
    // 8209FB10 / 8209FBF0: scaled by 1 / scale unless the scale is 1, then
    // dotted with forward, left and up (y, z, x order).
    std::optional<uint32_t> InverseRotate(GuestStores& stores, Run run, uint32_t m, double dx, double dy, double dz, uint32_t out)
    {
        StoreOverlay memory(stores);
        double scale = Real(memory, m + 0);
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
            uint32_t row = m + 4 + axis * 12;
            double v = Single(Real(memory, row + 4) * dy);
            v = Single(Real(memory, row + 8) * dz + v);
            v = Single(Real(memory, row + 0) * dx + v);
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

// vector3d_normalize(r3 vector) -> f1 its length; scales it to unit
// length unless the length is below 1e-4 (then f1 = 0, nothing stored)
// (name unconfirmed).
H3_REPLACE_STORES_FLOAT(8209B308, vector3d_normalize, {
    return Normalize(stores, run, ctx.r3.u32, 3, std::nullopt);
})

// vector2d_normalize(r3 vector) -> f1 its length, as vector3d_normalize
// for two components (name unconfirmed).
H3_REPLACE_STORES_FLOAT(820AE678, vector2d_normalize, {
    return Normalize(stores, run, ctx.r3.u32, 2, std::nullopt);
})

// vector3d_normalize_with_fallback(r3 vector, r4 fallback) -> f1 its
// length; a vector shorter than 1e-4 is replaced by the fallback's words
// (name unconfirmed).
H3_REPLACE_STORES_FLOAT(820D93F8, vector3d_normalize_with_fallback, {
    return Normalize(stores, run, ctx.r3.u32, 3, ctx.r4.u32);
})

// matrix4x3_inverse_transform_point(r3 matrix, r4 point, r5 out) -> r5:
// (point - position) in the matrix's frame, divided by its scale (name
// unconfirmed).
H3_REPLACE_STORES(8209FB10, matrix4x3_inverse_transform_point, {
    uint32_t m = ctx.r3.u32, p = ctx.r4.u32;
    double dx = Single(Real(p + 0) - Real(m + 40));
    double dy = Single(Real(p + 4) - Real(m + 44));
    double dz = Single(Real(p + 8) - Real(m + 48));
    return InverseRotate(stores, run, m, dx, dy, dz, ctx.r5.u32);
})

// matrix4x3_inverse_transform_vector(r3 matrix, r4 vector, r5 out) -> r5
// (name unconfirmed).
H3_REPLACE_STORES(8209FBF0, matrix4x3_inverse_transform_vector, {
    uint32_t m = ctx.r3.u32, v = ctx.r4.u32;
    return InverseRotate(stores, run, m, Real(v + 0), Real(v + 4), Real(v + 8), ctx.r5.u32);
})

// matrix4x3_inverse(r3 matrix, r4 out) -> r3 as it came: out = the
// inverse of a scaled rigid transform (scale 1 / s, rotation transposed,
// position -R^T p / s). Transcribed load for load and store for store:
// out may be the matrix itself (name unconfirmed).
H3_REPLACE_STORES(820F25A0, matrix4x3_inverse, {
    uint32_t in = ctx.r3.u32, out = ctx.r4.u32;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    // A register loaded with lfs: its bits (stfs stores them quieted) and
    // its value.
    auto load = [&](uint32_t address) { return memory.Load32(address); };
    auto value = [](uint32_t b) {
        float f;
        std::memcpy(&f, &b, sizeof(f));
        return double(f);
    };
    auto store = [&](uint32_t address, uint32_t b) { memory.Store32(address, objects::FloatRegisterBits(b)); };
    double scale = Real(memory, in + 0);
    double tx = -Real(memory, in + 40), ty = -Real(memory, in + 44), tz = -Real(memory, in + 48);
    double one = Real(kRealOne);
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
    store(out + 4, load(in + 4));
    store(out + 20, load(in + 20));
    store(out + 36, load(in + 36));
    uint32_t in16 = load(in + 16), in8 = load(in + 8);
    store(out + 16, in8);
    store(out + 8, in16);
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
    uint32_t in24 = load(in + 24);
    store(out + 32, in24);
    f8 = Single(value(in24) * tz + f5);
    store(out + 24, in32);
    f13 = Single(f9 * tz + f13);
    double f11 = Single(f7 * ty + f8);
    double f0 = Single(value(in32) * ty + f13);
    if (std::isnan(f10) || std::isnan(f11) || std::isnan(f0))
        return std::nullopt;
    StoreReal(memory, out + 40, f10);
    StoreReal(memory, out + 44, f11);
    StoreReal(memory, out + 48, f0);
    return in;
})

namespace
{
    // matrix3x3_from_quaternion's body (sub_8209D0D0) through a StoreOverlay
    // (callers store around it and read back); false on a NaN element
    // (nothing stored).
    bool Matrix3x3FromQuaternion(StoreOverlay& memory, uint32_t out, uint32_t q)
    {
        double qy = Real(memory, q + 4);
        double f0 = Single(qy * qy);
        double qx = Real(memory, q + 0), qz = Real(memory, q + 8), qw = Real(memory, q + 12);
        f0 = Single(qx * qx + f0);
        f0 = Single(qz * qz + f0);
        f0 = Single(qw * qw + f0);
        double s = f0 > Real(kRealEpsilon) ? Single(Real(kRealTwo) / f0) : Real(kRealZero);
        double sz = Single(qz * s), sy = Single(qy * s), sx = Single(qx * s);
        double zz = Single(qz * sz), yy = Single(qy * sy), xx = Single(qx * sx);
        double wy = Single(qw * sy), wx = Single(qw * sx), wz = Single(qw * sz);
        double xy = Single(qx * sy), xz = Single(qx * sz), yz = Single(qy * sz);
        double zzyy = Single(zz + yy), zzxx = Single(zz + xx), yyxx = Single(yy + xx);
        double one = Real(kRealOne);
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
            if (std::isnan(v))
                return false;
        for (const auto& [offset, v] : results)
            StoreReal(memory, out + offset, v);
        return true;
    }
}

// matrix3x3_from_quaternion(r3 out, r4 quaternion i j k w) -> r3: the
// rotation matrix of the quaternion scaled by 2 / |q|^2 (0 when |q|^2 is
// at most 1e-4): forward (1 - (yy + zz), xy + wz, xz - wy), left (xy - wz,
// 1 - (xx + zz), yz + wx), up (xz + wy, yz - wx, 1 - (xx + yy)) (name
// unconfirmed).
H3_REPLACE_STORES(8209D0D0, matrix3x3_from_quaternion, {
    uint32_t out = ctx.r3.u32, q = ctx.r4.u32;
    Watch(stores, run, out, 36);
    StoreOverlay memory(stores);
    if (!Matrix3x3FromQuaternion(memory, out, q))
        return std::nullopt;
    return out;
})

// matrix4x3_from_current_view(r3 out) -> r3: scale 1, the current view's
// position (+332), forward (+344) and up (+356) copied as words, left = up
// x forward (name unconfirmed).
H3_REPLACE_STORES(82153830, matrix4x3_from_current_view, {
    uint32_t out = ctx.r3.u32;
    uint32_t camera = objects::Load32(kCurrentView) + 332;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 40 + o, memory.Load32(camera + o));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 4 + o, memory.Load32(camera + 12 + o));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 28 + o, memory.Load32(camera + 24 + o));
    double uy = Real(memory, out + 32), fx = Real(memory, out + 4), ux = Real(memory, out + 28);
    double fxuy = Single(fx * uy);
    double fy = Real(memory, out + 8), uz = Real(memory, out + 36), fz = Real(memory, out + 12);
    double uzfy = Single(uz * fy), fzux = Single(fz * ux);
    double l24 = Single(ux * fy - fxuy), l16 = Single(fz * uy - uzfy), l20 = Single(uz * fx - fzux);
    if (std::isnan(l24) || std::isnan(l16) || std::isnan(l20))
        return std::nullopt;
    StoreReal(memory, out + 24, l24);
    StoreReal(memory, out + 16, l16);
    StoreReal(memory, out + 20, l20);
    StoreReal(memory, out + 0, Real(kRealOne));
    return out;
})

// ---------------------------------------------------------------------------
// Batch 15: vector difference and projection, unit-length test, point to
// segment distance, ray / sphere test, matrix3x3 transform, quaternion
// lerp and normalize, a fast arctangent. Same conventions as above: the
// recompiled ops transcribed in order, a NaN result (operand order of a
// product decides its payload) makes the original run.

namespace
{
    // lis -32252 - 21896: 0.001, the unit-length tolerance.
    constexpr uint32_t kRealUnitTolerance = 0x8203AA78;
    // lis -32256 + 2744: 2^-23 (FLT_EPSILON), + 2704: pi / 2, + 2808: 0.0,
    // + 2904: pi. lis -32255 + 19928 / + 19924: the arctangent series'
    // cubic and quintic coefficients.
    constexpr uint32_t kRealFloatEpsilon = 0x82000AB8;
    constexpr uint32_t kRealHalfPi = 0x82000A90;
    constexpr uint32_t kRealZeroB = 0x82000AF8;
    constexpr uint32_t kRealPi = 0x82000B58;
    constexpr uint32_t kArctangentCubic = 0x82014DD8;
    constexpr uint32_t kArctangentQuintic = 0x82014DD4;
}

// vector3d_subtract(r3 a, r4 b, r5 out) -> r3: out = a - b, component by
// component (x, y, z: out may alias either) (name unconfirmed).
H3_REPLACE_STORES(8213BE28, vector3d_subtract, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    for (uint32_t o = 0; o < 12; o += 4)
    {
        double bv = Real(memory, b + o), av = Real(memory, a + o);
        StoreReal(memory, out + o, Single(av - bv));
    }
    return a;
})

// vector3d_is_unit(r3 vector) -> whether |v|^2 - 1 is finite and within
// 0.001 of 0 (name unconfirmed).
namespace
{
    // vector3d_is_unit's body (sub_8212B898).
    bool VectorIsUnit(uint32_t v)
    {
        double y = Real(v + 4);
        double squared = Single(y * y);
        double x = Real(v + 0), z = Real(v + 8);
        squared = Single(x * x + squared);
        squared = Single(z * z + squared);
        double difference = Single(squared - Real(kRealOne));
        if ((SingleBits(difference) & 0x7F800000u) == 0x7F800000u)
            return false;
        return std::fabs(difference) < Real(kRealUnitTolerance);
    }
}

H3_REPLACE_INT(8212B898, vector3d_is_unit, {
    return VectorIsUnit(ctx.r3.u32) ? 1u : 0u;
})

// point_segment_distance_squared(r3 point, r4 start, r5 delta) -> f1: the
// squared distance from the point to start + t delta, t clamped to
// [0, 1] (to start itself when |delta|^2 is at most 1e-4) (name
// unconfirmed).
H3_REPLACE_FLOAT(820D1230, point_segment_distance_squared, {
    uint32_t p = ctx.r3.u32, s = ctx.r4.u32, d = ctx.r5.u32;
    double dz = Real(d + 8), dx = Real(d + 0), dy = Real(d + 4);
    double dzz = Single(dz * dz);
    double dxx = Single(dx * dx);
    double length = Single(dy * dy + dzz);
    length = Single(length + dxx);
    double result;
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
        double my = Single(Real(p + 4) - Real(s + 4));
        double mz = Single(Real(p + 8) - Real(s + 8));
        double mx = Single(Real(p + 0) - Real(s + 0));
        double dot = Single(dz * mz);
        double dd = Single(dz * dz);
        dot = Single(dy * my + dot);
        dd = Single(dy * dy + dd);
        dot = Single(dx * mx + dot);
        dd = Single(dd + dxx);
        double t = Single(dot / dd);
        double zero = Real(kRealZero), one = Real(kRealOne);
        if (!(t > zero))
            t = zero;
        else if (!(t < one))
            t = one;
        t = -t;
        double rx = Single(dx * t + mx);
        double rz = Single(t * dz + mz);
        double ry = Single(t * dy + my);
        rz = Single(rz * rz);
        rx = Single(rx * rx + rz);
        result = Single(ry * ry + rx);
    }
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// matrix3x3_transform_vector(r3 matrix (forward, left, up), r4 vector, r5
// out) -> r5: forward x + left y + up z (the vector copied first when it
// is out itself) (name unconfirmed).
H3_REPLACE_STORES(820F3050, matrix3x3_transform_vector, {
    uint32_t m = ctx.r3.u32, v = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    // r4 == r5: the original reads a copy on its stack (below r1, never
    // stored to again).
    bool copied = v == out;
    double copy[3] = { Real(memory, v + 0), Real(memory, v + 4), Real(memory, v + 8) };
    auto component = [&](uint32_t i) { return copied ? copy[i] : Real(memory, v + i * 4); };
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t o = axis * 4;
        double first = axis == 0 ? component(1) : component(0);
        double f0 = Single(Real(memory, m + (axis == 0 ? 12 : o)) * first);
        double z = component(2);
        f0 = Single(Real(memory, m + 24 + o) * z + f0);
        double last = axis == 0 ? component(0) : component(1);
        f0 = Single(Real(memory, m + (axis == 0 ? 0 : 12 + o)) * last + f0);
        if (std::isnan(f0))
            return std::nullopt;
        StoreReal(memory, out + o, f0);
    }
    return out;
})

// ray_intersects_sphere(r3 origin, r4 direction, r5 center, f1 radius) ->
// whether the origin is inside the sphere, or the ray points at it and
// its nearer hit is within the direction's length (|d|^2 t^2 test) (name
// unconfirmed).
H3_REPLACE_INT(8209F098, ray_intersects_sphere, {
    uint32_t o = ctx.r3.u32, d = ctx.r4.u32, c = ctx.r5.u32;
    double radius = ctx.f1.f64;
    double my = Single(Real(o + 4) - Real(c + 4));
    double mz = Single(Real(o + 8) - Real(c + 8));
    double mx = Single(Real(o + 0) - Real(c + 0));
    double m2 = Single(my * my);
    m2 = Single(mz * mz + m2);
    m2 = Single(mx * mx + m2);
    double outside = NegatedMultiplySubtract(radius, radius, m2);
    double zero = Real(kRealZero);
    if (outside < zero)
        return 1;
    double dy = Real(d + 4), dz = Real(d + 8), dx = Real(d + 0);
    double b = Single(dy * my);
    b = Single(dz * mz + b);
    b = Single(dx * mx + b);
    if (!(b < zero))
        return 0;
    double a = Single(dy * dy);
    a = Single(dz * dz + a);
    a = Single(dx * dx + a);
    double ac = Single(a * outside);
    double discriminant = Single(b * b - ac);
    if (!(discriminant > zero))
        return 0;
    double near = Single(-a - b);
    if (near < zero)
        return 1;
    near = Single(near * near);
    return near < discriminant ? 1u : 0u;
})

namespace
{
    // quaternion_interpolate's body (sub_8210FCB0) through a StoreOverlay;
    // false on a NaN component (stores before it stay recorded: the
    // caller declines).
    bool QuaternionInterpolate(StoreOverlay& memory, uint32_t a, uint32_t b, double t, uint32_t out)
    {
        double ay = Real(memory, a + 4), by = Real(memory, b + 4);
        double dot = Single(by * ay);
        double bz = Real(memory, b + 8), az = Real(memory, a + 8);
        double ax = Real(memory, a + 0), bx = Real(memory, b + 0);
        double aw = Real(memory, a + 12), bw = Real(memory, b + 12);
        double s = Single(Real(kRealOne) - t);
        dot = Single(bz * az + dot);
        dot = Single(bx * ax + dot);
        dot = Single(aw * bw + dot);
        if (dot < Real(kRealZero))
            t = -t;
        double x = Single(ax * s + Single(bx * t));
        if (std::isnan(x))
            return false;
        StoreReal(memory, out + 0, x);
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

    // quaternion_normalize's body (sub_8210FD50) through a StoreOverlay;
    // false on a NaN component (nothing stored).
    bool QuaternionNormalize(StoreOverlay& memory, uint32_t q)
    {
        double y = Real(memory, q + 4);
        double squared = Single(y * y);
        double x = Real(memory, q + 0), z = Real(memory, q + 8), w = Real(memory, q + 12);
        double zero = Real(kRealZero);
        squared = Single(x * x + squared);
        squared = Single(z * z + squared);
        squared = Single(w * w + squared);
        if (!(squared > zero))
        {
            uint32_t zeroBits = SingleBits(zero);
            memory.Store32(q + 0, zeroBits);
            memory.Store32(q + 4, zeroBits);
            memory.Store32(q + 8, zeroBits);
            memory.Store32(q + 12, SingleBits(Real(kRealOne)));
            return true;
        }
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

// quaternion_interpolate(r3 a, r4 b, f1 t, r6 out): out = a (1 - t) + b t
// componentwise, t negated when a . b < 0 (not normalized) (name
// unconfirmed).
H3_REPLACE_STORES(8210FCB0, quaternion_interpolate, {
    uint32_t out = ctx.r6.u32;
    Watch(stores, run, out, 16);
    StoreOverlay memory(stores);
    if (!QuaternionInterpolate(memory, ctx.r3.u32, ctx.r4.u32, ctx.f1.f64, out))
        return std::nullopt;
    return ctx.r3.u32;
})

// quaternion_normalize(r3 quaternion) -> r3: scaled to unit length, or (0,
// 0, 0, 1) when |q|^2 is not above 0 (name unconfirmed).
H3_REPLACE_STORES(8210FD50, quaternion_normalize, {
    uint32_t q = ctx.r3.u32;
    Watch(stores, run, q, 16);
    StoreOverlay memory(stores);
    if (!QuaternionNormalize(memory, q))
        return std::nullopt;
    return q;
})

// vector3d_project(r3 vector, r4 normal, r5 parallel or 0, r6
// perpendicular or 0): parallel = normal (v . normal) (to the stack when
// r5 is 0), perpendicular = v - parallel when r6 is set (name
// unconfirmed).
H3_REPLACE_STORES(82127D60, vector3d_project, {
    uint32_t v = ctx.r3.u32, n = ctx.r4.u32, parallel = ctx.r5.u32, perpendicular = ctx.r6.u32;
    if (parallel != 0)
        Watch(stores, run, parallel, 12);
    if (perpendicular != 0)
        Watch(stores, run, perpendicular, 12);
    StoreOverlay memory(stores);
    // r5 = 0: the original's stack (r1 - 16, below r1: not recorded).
    double local[3] = {};
    auto storeParallel = [&](uint32_t i, double value) {
        if (parallel != 0)
            StoreReal(memory, parallel + i * 4, value);
        else
            local[i] = double(float(value));
    };
    auto loadParallel = [&](uint32_t i) { return parallel != 0 ? Real(memory, parallel + i * 4) : local[i]; };
    double ny = Real(memory, n + 4), vy = Real(memory, v + 4);
    double dot = Single(vy * ny);
    double nx = Real(memory, n + 0), vx = Real(memory, v + 0);
    double nz = Real(memory, n + 8), vz = Real(memory, v + 8);
    dot = Single(vx * nx + dot);
    dot = Single(nz * vz + dot);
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
    if (perpendicular == 0)
        return v;
    for (uint32_t i = 0; i < 3; i++)
    {
        double p = loadParallel(i);
        StoreReal(memory, perpendicular + i * 4, Single(Real(memory, v + i * 4) - p));
    }
    return v;
})

// arctangent2(f1 y, f2 x) -> f1: atan2 from the two-term series on the
// smaller over the larger magnitude (name unconfirmed).
H3_REPLACE_FLOAT(82612A88, arctangent2, {
    double y = ctx.f1.f64, x = ctx.f2.f64;
    double ay = std::fabs(y), ax = std::fabs(x);
    double epsilon = Real(kRealFloatEpsilon);
    double cubic = Real(kArctangentCubic), quintic = Real(kArctangentQuintic);
    double angle;
    if (ay > ax)
    {
        double ratio = Single(ax / Single(ay + epsilon));
        double r2 = Single(ratio * ratio);
        double r3 = Single(r2 * ratio);
        angle = NegatedMultiplySubtract(r2, cubic, ratio);
        angle = NegatedMultiplySubtract(r3, quintic, angle);
        angle = Single(Real(kRealHalfPi) - angle);
    }
    else
    {
        double ratio = Single(ay / Single(ax + epsilon));
        double r2 = Single(ratio * ratio);
        double r3 = Single(r2 * ratio);
        angle = NegatedMultiplySubtract(r2, cubic, ratio);
        angle = NegatedMultiplySubtract(r3, quintic, angle);
    }
    double zero = Real(kRealZeroB);
    if (x < zero)
        angle = Single(Real(kRealPi) - angle);
    double result = y < zero ? -angle : angle;
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// ---------------------------------------------------------------------------
// Batch 17: the transposed 3x3 transform.

// matrix3x3_transform_vector_transposed(r3 matrix (3 rows of 3), r4 vector,
// r5 out) -> r5: out[i] = row i . vector (the inverse rotation of
// matrix3x3_transform_vector); per row the products are summed middle,
// last, then first term (fmuls, fmadds, fmadds). r4 == r5 reads a stack
// copy of the vector, as the original (name unconfirmed).
H3_REPLACE_STORES(821ECF88, matrix3x3_transform_vector_transposed, {
    uint32_t m = ctx.r3.u32, v = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    bool copied = v == out;
    double copy[3] = { Real(memory, v + 0), Real(memory, v + 4), Real(memory, v + 8) };
    auto component = [&](uint32_t i) { return copied ? copy[i] : Real(memory, v + i * 4); };
    // The terms in the original's order: (row element, vector component).
    static constexpr uint32_t kTerms[3][3] = { { 1, 2, 0 }, { 0, 2, 1 }, { 0, 2, 1 } };
    for (uint32_t row = 0; row < 3; row++)
    {
        uint32_t r = m + row * 12;
        double f0 = Single(Real(memory, r + kTerms[row][0] * 4) * component(kTerms[row][0]));
        f0 = Single(Real(memory, r + kTerms[row][1] * 4) * component(kTerms[row][1]) + f0);
        f0 = Single(Real(memory, r + kTerms[row][2] * 4) * component(kTerms[row][2]) + f0);
        if (std::isnan(f0))
            return std::nullopt;
        StoreReal(memory, out + row * 4, f0);
    }
    return out;
})

// matrix3x3_inverse_from_determinant(r3 matrix, f1 determinant, r5 out) ->
// r5: out = the adjugate (transposed cofactors, each m[i-1][j-1] m[i+1][j+1]
// - m[i+1][j-1] m[i-1][j+1] with wrapping indexes) times 1 / f1 (fdivs of
// the caller's double), stored column by column. r3 == r5 reads a stack
// copy of the matrix, as the original (name unconfirmed).
H3_REPLACE_STORES(821ECE48, matrix3x3_inverse_from_determinant, {
    uint32_t m = ctx.r3.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 36);
    StoreOverlay memory(stores);
    bool copied = m == out;
    double copy[9];
    for (uint32_t k = 0; k < 9; k++)
        copy[k] = Real(memory, m + k * 4);
    auto element = [&](uint32_t row, uint32_t column) {
        uint32_t k = row * 3 + column;
        return copied ? copy[k] : Real(memory, m + k * 4);
    };
    double scale = Single(Real(kRealOne) / ctx.f1.f64);
    for (uint32_t i = 0; i < 3; i++)
    {
        uint32_t i1 = i < 2 ? i + 1 : 0, i0 = i > 0 ? i - 1 : 2;
        for (uint32_t j = 0; j < 3; j++)
        {
            uint32_t j1 = j < 2 ? j + 1 : 0, j0 = j > 0 ? j - 1 : 2;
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
    // vector3d_normalize (sub_8209B308) through a StoreOverlay, for callers
    // that normalize what they stored: the length (0.0 and nothing stored
    // below 1e-4), nullopt on a NaN result (as Normalize above).
    std::optional<double> NormalizeThrough(StoreOverlay& memory, uint32_t v)
    {
        double y = Real(memory, v + 4), x = Real(memory, v + 0), z = Real(memory, v + 8);
        double squared = Single(y * y);
        squared = Single(x * x + squared);
        squared = Single(z * z + squared);
        double length = Single(std::sqrt(squared));
        if (std::fabs(length) < Real(kRealEpsilon))
            return Real(kRealZero);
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

// matrix3x3_orthonormalize(r3 matrix: forward +0, left +12, up +24) ->
// whether forward, the re-orthogonalized up and the rebuilt left all had
// a nonzero length: normalizes forward and up, removes up's forward
// component (up -= (up . forward) forward), normalizes up, sets left = up
// x forward and normalizes it (vector3d_normalize each time) (name
// unconfirmed).
H3_REPLACE_STORES(821ECBA0, matrix3x3_orthonormalize, {
    uint32_t m = ctx.r3.u32;
    uint32_t forward = m, left = m + 12, up = m + 24;
    Watch(stores, run, m, 36);
    StoreOverlay memory(stores);
    double zero = Real(kRealZero);
    std::optional<double> length = NormalizeThrough(memory, forward);
    if (!length)
        return std::nullopt;
    bool degenerate = *length == zero;
    if (!NormalizeThrough(memory, up))
        return std::nullopt;
    double fz = Real(memory, forward + 8), fy = Real(memory, forward + 4), fx = Real(memory, forward + 0);
    double dot = Single(Real(memory, up + 8) * fz);
    dot = Single(Real(memory, up + 4) * fy + dot);
    double ux = Real(memory, up + 0);
    dot = Single(ux * fx + dot);
    double sx = Single(fx * dot), sy = Single(fy * dot), sz = Single(fz * dot);
    StoreReal(memory, up + 0, Single(ux - sx));
    StoreReal(memory, up + 4, Single(Real(memory, up + 4) - sy));
    StoreReal(memory, up + 8, Single(Real(memory, up + 8) - sz));
    length = NormalizeThrough(memory, up);
    if (!length)
        return std::nullopt;
    degenerate |= *length == zero;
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
    length = NormalizeThrough(memory, left);
    if (!length)
        return std::nullopt;
    degenerate |= *length == zero;
    return degenerate ? 0u : 1u;
})

// matrix4x3_from_point_and_quaternion(r3 out, r4 point, r5 quaternion) ->
// r3 + 4 (what matrix3x3_from_quaternion leaves in r3): out +4 the
// quaternion's rotation (matrix3x3_from_quaternion), +0 scale 1.0, +40
// position 0.0 then the point's words (name unconfirmed).
H3_REPLACE_STORES(8209D068, matrix4x3_from_point_and_quaternion, {
    uint32_t out = ctx.r3.u32, point = ctx.r4.u32, q = ctx.r5.u32;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    if (!Matrix3x3FromQuaternion(memory, out + 4, q))
        return std::nullopt;
    // lis -32254 + 8700 (1.0), + 800 (0.0).
    for (uint32_t o = 0; o < 12; o += 4)
        CopyReal(memory, out + 40 + o, kRealZero);
    CopyReal(memory, out + 0, kRealOne);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 40 + o, memory.Load32(point + o));
    return out + 4;
})

// matrix4x3_from_orientation(r3 out, r4 orientation: quaternion +0,
// position +16, scale +28) -> r3 + 4: out +4 the rotation
// (matrix3x3_from_quaternion), +40 the position's words, +0 the scale
// (name unconfirmed).
H3_REPLACE_STORES(820DBB28, matrix4x3_from_orientation, {
    uint32_t out = ctx.r3.u32, orientation = ctx.r4.u32;
    Watch(stores, run, out, 52);
    StoreOverlay memory(stores);
    if (!Matrix3x3FromQuaternion(memory, out + 4, orientation))
        return std::nullopt;
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 40 + o, memory.Load32(orientation + 16 + o));
    CopyReal(memory, out + 0, orientation + 28);
    return out + 4;
})

// orientation_interpolate(r3 a, r4 b, f1 t, r6 out; orientations:
// quaternion +0, position +16, scale +28) -> r6: the quaternions
// interpolated (quaternion_interpolate) and normalized
// (quaternion_normalize), position and scale lerped a + (b - a) t (name
// unconfirmed).
H3_REPLACE_STORES(8210FC30, orientation_interpolate, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r6.u32;
    double t = ctx.f1.f64;
    Watch(stores, run, out, 32);
    StoreOverlay memory(stores);
    if (!QuaternionInterpolate(memory, a, b, t, out) || !QuaternionNormalize(memory, out))
        return std::nullopt;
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

// vectors_are_perpendicular_units(r3 a, r4 b) -> whether both are unit
// vectors (vector3d_is_unit) and a . b (summed y, z, x) is finite and
// within 0.001 of 0 (name unconfirmed).
H3_REPLACE_INT(8212B7D0, vectors_are_perpendicular_units, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (!VectorIsUnit(a) || !VectorIsUnit(b))
        return 0;
    double dot = Single(Real(a + 4) * Real(b + 4));
    dot = Single(Real(a + 8) * Real(b + 8) + dot);
    dot = Single(Real(a + 0) * Real(b + 0) + dot);
    if ((SingleBits(dot) & 0x7F800000u) == 0x7F800000u)  // stfs / lwz exponent test
        return 0;
    return std::fabs(dot) < Real(kRealUnitTolerance) ? 1u : 0u;
})

// ---------------------------------------------------------------------------
// Batch 18: the math helpers batch 17 left (a quaternion between two
// vectors, a perpendicular through a stack normalize, a closest point on a
// segment).

// quaternion_from_vectors(r3 quaternion out, r4 a, r5 b) -> r3: the
// rotation taking unit a to unit b: s = sqrt(2 (1 + a.b)) (0 below 0),
// out = ((a x b) / s, s / 2) in singles; when s < 0.001 (opposite
// vectors) out.xyz = vector3d_perpendicular(a) and w = 0 (r3 = out, the
// callee's r3); else r3 = a (mr r3,r4) (name unconfirmed).
H3_REPLACE_STORES(820F82A8, quaternion_from_vectors, {
    // lis -32254 + 11712 = 0x82022DC0 (0.5): - 2212 0.0, - 3012 1.0, + 5400
    // 2.0; lis -32252 - 21896 = 0x8203AA78: 0.001.
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    uint32_t out = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    Watch(stores, run, out, 16);
    StoreOverlay memory(stores);
    double bx = Real(b + 0), by = Real(b + 4), bz = Real(b + 8);
    double ax = Real(a + 0), ay = Real(a + 4), az = Real(a + 8);
    double zero = Real(kRealZero);
    double dot = Single(bx * ax);
    dot = Single(ay * by + dot);
    dot = Single(bz * az + dot);
    double sum = Single(dot + Real(kRealOne));
    double two = Real(kRealTwo);
    double squared = Single(sum * two) > zero ? Single(sum * two) : zero;
    double s = Single(std::sqrt(squared));
    if (s < Real(kRealThousandth))
    {
        Perpendicular(memory, a, out);
        StoreReal(memory, out + 12, zero);
        return out;
    }
    double inverse = Single(Real(kRealOne) / s);
    double w = Single(s * Real(kRealHalf));
    double f5 = Single(az * by);
    double f9 = Single(ay * bx);
    double f6 = Single(bz * ax);
    double cx = Single(bz * ay - f5);
    double cz = Single(by * ax - f9);
    double cy = Single(az * bx - f6);
    double x = Single(cx * inverse), z = Single(cz * inverse), y = Single(cy * inverse);
    if (std::isnan(w) || std::isnan(cx) || std::isnan(x) || std::isnan(y) || std::isnan(z))
        return std::nullopt;
    StoreReal(memory, out + 12, w);
    StoreReal(memory, out + 0, cx);
    StoreReal(memory, out + 0, x);
    StoreReal(memory, out + 8, z);
    StoreReal(memory, out + 4, y);
    return a;
})

// vector3d_up_perpendicular(r3 vector, r4 out) -> r4: u =
// normalize(v.y, -v.x, 0) on the stack (vector3d_normalize; the three
// words at 0x8203AACC when v is vertical, length 0), then out = v x u
// stored z, y, x (fmuls / fmsubs): perpendicular to v in its vertical
// plane (name unconfirmed).
H3_REPLACE_STORES(8209AED0, vector3d_up_perpendicular, {
    // lis -32252 - 21816 + 4: the fallback vector.
    constexpr uint32_t kFallback = 0x8203AACC;
    uint32_t v = ctx.r3.u32, out = ctx.r4.u32;
    double vx = Real(v + 0), vy = Real(v + 4), vz = Real(v + 8);
    if (std::isnan(vx) || std::isnan(vy) || std::isnan(vz))
        return std::nullopt;
    double zero = Real(kRealZero);
    // The stack vector (stfs of v.y, -v.x, 0.0), normalized as Normalize does.
    // Stack +0 = v.y, +4 = -v.x: Normalize squares +4 first.
    double sx = Single(-vx), sy = Single(vy), sz = zero;
    double squared = Single(sx * sx);
    squared = Single(sy * sy + squared);
    squared = Single(sz * sz + squared);
    double length = Single(std::sqrt(squared));
    double ux, uy, uz;
    if (std::fabs(length) < Real(kRealEpsilon))
    {
        // f1 = 0.0 == 0.0: the fallback words.
        ux = Real(kFallback + 0);
        uy = Real(kFallback + 4);
        uz = Real(kFallback + 8);
    }
    else
    {
        double inverse = Single(Real(kRealOne) / length);
        ux = Single(sy * inverse);
        uy = Single(sx * inverse);
        uz = Single(sz * inverse);
        if (std::isnan(ux) || std::isnan(uy) || std::isnan(uz) || std::isnan(length))
            return std::nullopt;
    }
    double f9 = Single(vx * uy);
    double f8 = Single(vz * ux);
    double f7 = Single(vy * uz);
    double z = Single(vy * ux - f9);
    double y = Single(vx * uz - f8);
    double x = Single(vz * uy - f7);
    if (std::isnan(x) || std::isnan(y) || std::isnan(z))
        return std::nullopt;
    Watch(stores, run, out, 12);
    stores.Store32(out + 8, SingleBits(z));
    stores.Store32(out + 4, SingleBits(y));
    stores.Store32(out + 0, SingleBits(x));
    return out;
})

// segment_closest_point_to_record(r3 segment, r4 index, r5 out) -> r3:
// segment type (s8 +2, unsigned): 0 copies the origin (+12) to out, 3 and
// up do nothing; 1 / 2 project the point at +224 of the index'th 80-byte
// record (array pointer 0x827D1F10) on the segment from +12 along the
// up column of matrix3x3_from_quaternion(+24) (stack, entry r1 - 48: the
// returned r3), length +56: out = origin + up * length * clamp(t, 0, 1)
// (0 when the length is below 0.001) (name unconfirmed).
H3_REPLACE_STORES(8213B830, segment_closest_point_to_record, {
    // lis -32131 + 7952: the records' array pointer; lis -32252 - 21896:
    // 0.001.
    constexpr uint32_t kRecords = 0x827D1F10;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    uint32_t segment = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t type = uint32_t(int32_t(objects::LoadS8(segment + 2)));
    if (type >= 3)
        return segment;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    if (type < 1)
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(out + o, memory.Load32(segment + 12 + o));
        return segment;
    }
    uint32_t matrix = ctx.r1.u32 - 128 + 80;
    GuestStores scratch;
    StoreOverlay stack(scratch);
    if (!Matrix3x3FromQuaternion(stack, matrix, segment + 24))
        return std::nullopt;
    double length = Real(segment + 56);
    double ux = Real(stack, matrix + 24), uy = Real(stack, matrix + 28), uz = Real(stack, matrix + 32);
    uint32_t record = (index * 5) * 16 + objects::Load32(kRecords);
    double zero = Real(kRealZero);
    double t = zero;
    if (!(length < Real(kRealThousandth)))
    {
        double dx = Single(Real(record + 224) - Real(segment + 12));
        double dz = Single(Real(record + 232) - Real(segment + 20));
        double dy = Single(Real(record + 228) - Real(segment + 16));
        dz = Single(uz * dz);
        double dot = Single(ux * dx + dz);
        dot = Single(uy * dy + dot);
        dot = Single(dot / length);
        if (dot > zero)
        {
            double one = Real(kRealOne);
            t = dot < one ? dot : one;
        }
    }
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

// ---------------------------------------------------------------------------
// Batch 36: quaternion_normalize / matrix3x3_from_quaternion callers (their
// bodies above, inlined: both frameless). Decline in flush mode.

namespace
{
    // lis -32253 + 12464 = 0x820330B0 (32767.0); lis -32252 - 7732 =
    // 0x8203E1CC (1 / 32767).
    constexpr uint32_t kRealShortScale = 0x820330B0;
    constexpr uint32_t kRealShortInverse = 0x8203E1CC;

    namespace ppc = h3::native::cseries::ppc;
}

// quaternion_normalize_pack_shorts(r3 out, r4 quaternion) -> r4: LR and
// the 96-byte frame recorded; quaternion_normalize(r4) in place, then u16
// out +0 .. +6 = the low halves of fctiwz(single(q[i] x 32767.0)), each
// through stfd at the frame +80 (name unconfirmed).
H3_REPLACE_STORES(82336098, quaternion_normalize_pack_shorts, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 96, out = ctx.r3.u32, q = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    if (!QuaternionNormalize(memory, q))
        return std::nullopt;
    double scale = Real(kRealShortScale);
    for (uint32_t i = 0; i < 4; i++)
    {
        int32_t value = ppc::Fctiwz(Single(Real(memory, q + 4 * i) * scale));
        uint64_t bits = uint64_t(int64_t(value));
        memory.Store32(frame + 80, uint32_t(bits >> 32));
        memory.Store32(frame + 84, uint32_t(bits));
        memory.Store16(out + 2 * i, uint16_t(memory.Load16(frame + 86)));
    }
    return q;
})

// quaternion_shorts_to_matrix(r3 shorts, r4 out) -> out + 4: LR and the
// 144-byte frame recorded; the four s16 (std as 64-bit words at the frame
// +88 / +80 / +96 / +112) x 1/32767 (fcfid, frsp, fmuls) to the frame
// quaternion +112 .. +124, quaternion_normalize, then
// matrix3x3_from_quaternion(out +4); out +40 .. +48 = 0.0, out +0 = 1.0
// (name unconfirmed).
H3_REPLACE_STORES(82336128, quaternion_shorts_to_matrix, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 144, source = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    int64_t s[4];
    for (uint32_t i = 0; i < 4; i++)
        s[i] = int16_t(memory.Load16(source + 2 * i));
    const uint32_t spill[4] = { 80, 88, 96, 112 };
    for (uint32_t i = 0; i < 4; i++)
    {
        memory.Store32(frame + spill[i], uint32_t(uint64_t(s[i]) >> 32));
        memory.Store32(frame + spill[i] + 4, uint32_t(uint64_t(s[i])));
    }
    double scale = Real(kRealShortInverse);
    uint32_t q = frame + 112;
    for (uint32_t i = 0; i < 4; i++)
        StoreReal(memory, q + 4 * i, Single(Single(double(s[i])) * scale));
    if (!QuaternionNormalize(memory, q) || !Matrix3x3FromQuaternion(memory, out + 4, q))
        return std::nullopt;
    uint32_t zero = SingleBits(Real(kRealZero));
    StoreReal(memory, out + 40, Real(kRealZero));
    memory.Store32(out + 44, zero);
    memory.Store32(out + 48, zero);
    StoreReal(memory, out + 0, Real(kRealOne));
    return out + 4;
})
