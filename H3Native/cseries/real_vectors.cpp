// Real math helpers, batch 16 (docs/ROADMAP.md 6.2, cseries math): dot
// and cross products, magnitudes, planes, bounds tests, matrix layout
// conversions and composition. Decompiled as H3_REPLACE_INT / FLOAT /
// STORES (replace.h); the float code replicates the recompiled ops as
// real_math.cpp does (Single for every single-precision result, fmadds /
// fmsubs as the double expression rounded once, compares in the
// recompiled branch sense). Stores go through a StoreOverlay so outputs
// aliasing inputs read what the original reads. A NaN result returns
// nullopt (its sign / payload depends on operand order). Names are
// guesses from Halo's real_math ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // stfs of a double register.
    void StoreReal(StoreOverlay& memory, uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }
    // lfs then stfs of the word at from (a signaling NaN comes back quiet).
    void CopyReal(StoreOverlay& memory, uint32_t address, uint32_t from)
    {
        memory.Store32(address, objects::FloatRegisterBits(memory.Load32(from)));
    }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // The exponent field of a real stored to the stack and reloaded as a
    // word (stfs / lwz, rlwinm 0,1,8): all ones for infinities and NaNs.
    bool NotFinite(uint32_t address) { return (objects::Load32(address) & 0x7F800000u) == 0x7F800000u; }
}

// plane3d_distance_to_point(r3 plane (normal, d), r4 point) -> f1: normal .
// point - d (name unconfirmed).
H3_REPLACE_FLOAT(8209BCB8, plane3d_distance_to_point, {
    uint32_t plane = ctx.r3.u32, p = ctx.r4.u32;
    double f0 = Single(Real(plane + 4) * Real(p + 4));
    f0 = Single(Real(plane + 8) * Real(p + 8) + f0);
    f0 = Single(Real(plane + 0) * Real(p + 0) + f0);
    double result = Single(f0 - Real(plane + 12));
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// dot_product3d(r3 a, r4 b) -> f1 (name unconfirmed).
H3_REPLACE_FLOAT(8213D010, dot_product3d, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    double f0 = Single(Real(a + 4) * Real(b + 4));
    f0 = Single(Real(a + 8) * Real(b + 8) + f0);
    double result = Single(Real(a + 0) * Real(b + 0) + f0);
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// cross_product3d(r3 a, r4 b, r5 out): out = a x b, one component at a
// time (the inputs are reread after each store) (name unconfirmed).
H3_REPLACE_STORES(8213C7F8, cross_product3d, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    StoreOverlay memory(stores);
    // (i, j, k): out[i] = a[j] b[k] - a[k] b[j].
    const uint32_t axes[3][3] = { { 0, 4, 8 }, { 4, 8, 0 }, { 8, 0, 4 } };
    for (const auto& axis : axes)
    {
        uint32_t j = axis[1], k = axis[2];
        double product = Single(Real(memory, b + j) * Real(memory, a + k));
        double value = Single(Real(memory, a + j) * Real(memory, b + k) - product);
        if (std::isnan(value))
            return std::nullopt;
        StoreReal(memory, out + axis[0], value);
    }
    return ctx.r3.u32;
})

// magnitude3d(r3 vector) -> f1: the length, summed in double (fmul /
// fmadd) and rounded by fsqrts (name unconfirmed).
H3_REPLACE_FLOAT(8213BE60, magnitude3d, {
    uint32_t v = ctx.r3.u32;
    double y = Real(v + 4), z = Real(v + 8), x = Real(v + 0);
    double squared = y * y;
    squared = z * z + squared;
    squared = x * x + squared;
    double result = Single(std::sqrt(squared));
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// real_rectangle3d_contains_point(r3 point, r4 bounds x0 x1 y0 y1 z0 z1)
// -> whether each component is within its bounds (NaN passes: blt / bgt)
// (name unconfirmed).
H3_REPLACE_INT(8209E400, real_rectangle3d_contains_point, {
    uint32_t p = ctx.r3.u32, bounds = ctx.r4.u32;
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        double value = Real(p + axis * 4);
        if (value < Real(bounds + axis * 8))
            return 0;
        if (value > Real(bounds + axis * 8 + 4))
            return 0;
    }
    return 1;
})

// matrix3x4_transpose_rotation(r3 out, r4 matrix): the 3x3 in rows of
// four reals transposed, each row's fourth real 0 (name unconfirmed).
H3_REPLACE_STORES(82611CE8, matrix3x4_transpose_rotation, {
    // lis -32256 + 2808: 0.0.
    constexpr uint32_t kRealZero = 0x82000AF8;
    uint32_t out = ctx.r3.u32, m = ctx.r4.u32;
    Watch(stores, run, out, 48);
    StoreOverlay memory(stores);
    CopyReal(memory, out + 0, m + 0);
    CopyReal(memory, out + 20, m + 20);
    uint32_t diagonal = objects::FloatRegisterBits(memory.Load32(m + 40));
    uint32_t zero = objects::FloatRegisterBits(memory.Load32(kRealZero));
    memory.Store32(out + 40, diagonal);
    memory.Store32(out + 12, zero);
    memory.Store32(out + 28, zero);
    memory.Store32(out + 44, zero);
    const uint32_t pairs[6][2] = { { 4, 16 }, { 16, 4 }, { 8, 32 }, { 32, 8 }, { 24, 36 }, { 36, 24 } };
    for (const auto& pair : pairs)
        CopyReal(memory, out + pair[0], m + pair[1]);
    return ctx.r3.u32;
})

// matrix4x3_transform_plane(r3 matrix, r4 plane, r5 out) -> r5: the
// normal rotated (forward, left, up), d = d scale + position . normal'
// (the rotated normal reread from out) (name unconfirmed).
H3_REPLACE_STORES(820BAAE8, matrix4x3_transform_plane, {
    uint32_t m = ctx.r3.u32, plane = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 16);
    StoreOverlay memory(stores);
    double ny = Real(memory, plane + 4), nz = Real(memory, plane + 8), nx = Real(memory, plane + 0);
    double rotated[3];
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t o = axis * 4;
        double value = Single(Real(memory, m + 16 + o) * ny);
        value = Single(Real(memory, m + 28 + o) * nz + value);
        value = Single(Real(memory, m + 4 + o) * nx + value);
        if (std::isnan(value))
            return std::nullopt;
        StoreReal(memory, out + o, value);
        rotated[axis] = value;
    }
    double x = Real(memory, out + 0), y = Real(memory, out + 4);
    double d = Single(Real(memory, m + 44) * y);
    d = Single(Real(memory, plane + 12) * Real(memory, m + 0) + d);
    d = Single(Real(memory, m + 48) * rotated[2] + d);
    d = Single(Real(memory, m + 40) * x + d);
    if (std::isnan(d))
        return std::nullopt;
    StoreReal(memory, out + 12, d);
    return out;
})

// vector3d_is_finite(r3 vector) -> whether no component is an infinity or
// NaN (name unconfirmed).
H3_REPLACE_INT(82205AF8, vector3d_is_finite, {
    uint32_t v = ctx.r3.u32;
    for (uint32_t o = 0; o < 12; o += 4)
        if (NotFinite(v + o))
            return 0;
    return 1;
})

// vector3d_in_world_bounds(r3 vector) -> whether every component is
// finite and within -50000 .. 50000 (name unconfirmed).
H3_REPLACE_INT(8212B8F8, vector3d_in_world_bounds, {
    // lis -32253 + 23952 - 4: -50000.0; + 0: 50000.0.
    constexpr uint32_t kLow = 0x82035D8C;
    constexpr uint32_t kHigh = 0x82035D90;
    uint32_t v = ctx.r3.u32;
    for (uint32_t o = 0; o < 12; o += 4)
    {
        if (NotFinite(v + o))
            return 0;
        double value = Real(v + o);
        if (value < Real(kLow) || value > Real(kHigh))
            return 0;
    }
    return 1;
})

// matrix4x3_to_float4x3_transposed(r3 out, r4 matrix): rows (forward.x,
// left.x, up.x) scaled, then position.x; the same for y and z (a shader
// constant layout) (name unconfirmed).
H3_REPLACE_STORES(82175898, matrix4x3_to_float4x3_transposed, {
    uint32_t out = ctx.r3.u32, m = ctx.r4.u32;
    Watch(stores, run, out, 48);
    StoreOverlay memory(stores);
    for (uint32_t row = 0; row < 3; row++)
    {
        uint32_t o = row * 4;
        for (uint32_t column = 0; column < 3; column++)
        {
            double value = Single(Real(memory, m + 4 + column * 12 + o) * Real(memory, m + 0));
            if (std::isnan(value))
                return std::nullopt;
            StoreReal(memory, out + row * 16 + column * 4, value);
        }
        CopyReal(memory, out + row * 16 + 12, m + 40 + o);
    }
    return ctx.r3.u32;
})

// matrix4x4_multiply_matrix4x3(r3 matrix4x3, r4 4x4, r5 out 4x4): for
// each column i of r4 (a b c d down its rows), out row i = (forward, left,
// up, position) . (a b c), d added to the last (the scale is not used)
// (name unconfirmed).
H3_REPLACE_STORES(82152520, matrix4x4_multiply_matrix4x3, {
    uint32_t m = ctx.r3.u32 + 4, r = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 64);
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t column = r + 16 + i * 4;  // r11: b; -16: a, +16: c, +32: d
        uint32_t row = out + i * 16;
        // forward, up, position: a m0 + c m2 + m1 b; left: c m2 + m1 b + a
        // m0 in the listing's order.
        for (uint32_t axis = 0; axis < 4; axis++)
        {
            uint32_t base = m + axis * 12;
            double value;
            if (axis == 1)
            {
                value = Single(Real(memory, column + 16) * Real(memory, base + 8));
                value = Single(Real(memory, base + 4) * Real(memory, column + 0) + value);
                value = Single(Real(memory, column - 16) * Real(memory, base + 0) + value);
            }
            else
            {
                value = Single(Real(memory, column - 16) * Real(memory, base + 0));
                value = Single(Real(memory, column + 16) * Real(memory, base + 8) + value);
                value = Single(Real(memory, base + 4) * Real(memory, column + 0) + value);
            }
            if (std::isnan(value))
                return std::nullopt;
            StoreReal(memory, row + axis * 4, value);
        }
        double last = Single(Real(memory, column + 32) + Real(memory, row + 12));
        if (std::isnan(last))
            return std::nullopt;
        StoreReal(memory, row + 12, last);
    }
    return ctx.r3.u32;
})

// ---------------------------------------------------------------------------
// Batch 17: a 2D convex polygon test.

// polygon2d_contains_point(r3 count (s16), r4 points (real_point2d[]), r5
// point, f1 tolerance) -> 1 when for every edge (point i to point i + 1,
// wrapping) the cross product of the edge with (point - point i) is not
// below -tolerance (NaN passes: blt), else 0; 1 for count <= 0 (name
// unconfirmed).
H3_REPLACE_INT(822202A0, polygon2d_contains_point, {
    int32_t count = int16_t(ctx.r3.u32 & 0xFFFF);
    uint32_t points = ctx.r4.u32, p = ctx.r5.u32;
    if (count <= 0)
        return 1;
    double px = Real(p + 0), py = Real(p + 4);
    double bound = -ctx.f1.f64;  // fneg of the caller's double, not rounded
    for (int32_t i = 0; i < count; i++)
    {
        int32_t next = i + 1 < count ? i + 1 : 0;
        uint32_t a = points + uint32_t(i) * 8, b = points + uint32_t(next) * 8;
        double ax = Real(a + 0), ay = Real(a + 4);
        double toX = Single(px - ax), toY = Single(py - ay);
        double edgeY = Single(Real(b + 4) - ay), edgeX = Single(Real(b + 0) - ax);
        double cross = Single(edgeX * toY - Single(toX * edgeY));
        if (cross < bound)
            return 0;
    }
    return 1;
})
