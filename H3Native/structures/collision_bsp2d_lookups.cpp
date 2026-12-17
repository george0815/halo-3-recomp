// Collision BSP 2D lookups (docs/ROADMAP.md 6.4 simulation; address
// 820B2258): a point projected onto a collision surface's plane and
// looked up in that surface's 2D BSP, decompiled as H3_REPLACE_STORES
// (replace.h). Collision BSP layout as the original reads it: +16 planes
// (16 bytes: normal, distance), +36 / +40 the 2D BSP nodes (s32 count,
// 20 bytes: a line's x / y / offset, then the two children; a child with
// the top bit clear is a leaf), +64 surfaces (12 bytes, s16 +0 the plane,
// 0x8000 = flipped). The matrix inverse transform (8209FB10, frameless,
// verified native in real_math.cpp) and the 2D BSP walk (820B2420,
// frameless leaf) are inlined; the original's __savegprlr_29, frame and
// frame vectors are recorded. NaN in the transform declines (as the
// 8209FB10 native does); the other compares follow the recompiled
// branches (NaN as there); declines in flush mode (ppc::FlushModeOn).
// Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0), - 800 =
    // 0x820221FC (1.0), + 9200 = 0x8202490C (1e-4); lis -32140 - 24124 =
    // 0x8273A1C4 (-1e-4); lis -32252 - 21712 = 0x8203AB30: s16 pairs (6
    // bytes per entry) of the two axes kept for each dropped axis and side.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kRealNegativeEpsilon = 0x8273A1C4;
    constexpr uint32_t kAxisPairs = 0x8203AB30;

    // A 2D BSP walk longer than this is stale (declined).
    constexpr uint32_t kMaxSteps = 0x10000;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // matrix4x3_inverse_transform_point (8209FB10) of p into out, through
    // memory: (p - position) x 1 / scale (unless the scale is 1.0; the scale
    // clamped away from 0 by 1e-4), dotted with the three rows (y, z, x
    // order). false on any NaN result (the native declines there).
    bool InverseTransformPoint(StoreOverlay& memory, uint32_t m, uint32_t p, uint32_t out)
    {
        double dx = Single(Real(memory, p + 0) - Real(memory, m + 40));
        double dy = Single(Real(memory, p + 4) - Real(memory, m + 44));
        double dz = Single(Real(memory, p + 8) - Real(memory, m + 48));
        double scale = Real(memory, m + 0);
        if (!(scale == Real(memory, kRealOne)))
        {
            double clamped;
            if (scale < Real(memory, kRealZero))
            {
                double low = Real(memory, kRealNegativeEpsilon);
                clamped = scale > low ? low : scale;
            }
            else
            {
                double high = Real(memory, kRealEpsilon);
                clamped = scale > high ? scale : high;
            }
            double inverse = Single(Real(memory, kRealOne) / clamped);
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
                return false;
            r[axis] = v;
        }
        for (uint32_t axis = 0; axis < 3; axis++)
            memory.Store32(out + axis * 4, SingleBits(r[axis]));
        return true;
    }
}

// collision_surface_bsp2d_find(r3 collision bsp (2D BSP nodes), r4
// collision bsp (planes / surfaces), r5 surface, r6 roots (s32 count,
// +4 the root node per surface), r7 point, r8 matrix or 0) -> the leaf
// or -1: __savegprlr_29 and the 144-byte frame recorded. r5 negative or
// not below the count -> -1. The surface's plane (s16 +0 of the r5th
// 12-byte surface: index (h << 4) & 0x7FFF0 into +16; 0x8000 -> negated,
// fneg) at frame +96 .. +108; dropped axis = z when |z| is not below |y|
// nor |x|, else y when |y| is not below |x|, else x (NaN as the
// branches); side = that component above 0.0 (`bgt`). The point (through
// the matrix inverse when r8 is set, else copied) at frame +96 .. +104;
// the kept axes (0x8203AB30 s16 pair of axis x 2 + side) to frame +80 /
// +84; then the 2D BSP walk from the surface's root (r6 +4 word r5):
// NONE -> -1; while the top bit is set: index (low 31 bits) not below
// +36 -> -1, else node (+40, 20 bytes) x * px + y * py - offset (fmuls,
// fmadds, fsubs) above 0.0 (`ble`: NaN takes +16) -> +12, else +16; NONE
// -> -1; a clear top bit ends the walk with that child (name
// unconfirmed).
H3_REPLACE_STORES(820B2258, collision_surface_bsp2d_find, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t tree = ctx.r3.u32, collision = ctx.r4.u32, roots = ctx.r6.u32, point = ctx.r7.u32, matrix = ctx.r8.u32;
    int32_t surface = ctx.r5.s32;
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 3; i++)
    {
        memory.Store32(sp - 32 + 8 * i, uint32_t(saved[i]->u64 >> 32));
        memory.Store32(sp - 28 + 8 * i, uint32_t(saved[i]->u64));
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    if (surface < 0 || surface >= int32_t(memory.Load32(roots)))
        return 0xFFFFFFFFu;
    uint32_t rootAt = memory.Load32(roots + 4) + uint32_t(surface) * 4;
    int32_t index = int16_t(memory.Load16(memory.Load32(collision + 64) + uint32_t(surface) * 12));
    uint32_t plane = memory.Load32(collision + 16) + ((uint32_t(index) << 4) & 0x7FFF0);
    uint32_t vector = frame + 96;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t bits = memory.Load32(plane + 4 * i);
        memory.Store32(vector + 4 * i, (index & 0x8000) != 0 ? (FloatRegisterBits(bits) ^ 0x80000000u) : bits);
    }
    double ay = std::fabs(Real(memory, vector + 4)), az = std::fabs(Real(memory, vector + 8)), ax = std::fabs(Real(memory, vector + 0));
    uint32_t axis;
    if (!(az < ay) && !(az < ax))
        axis = 2;
    else
        axis = !(ay < ax) ? 1 : 0;
    uint32_t side = Real(memory, vector + axis * 4) > Real(memory, kRealZero) ? 1 : 0;
    if (matrix != 0)
    {
        if (!InverseTransformPoint(memory, matrix, point, vector))
            return std::nullopt;
    }
    else
    {
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(vector + 4 * i, memory.Load32(point + 4 * i));
    }
    uint32_t pair = kAxisPairs + (axis * 2 + side) * 6;
    int32_t first = int16_t(memory.Load16(pair)), second = int16_t(memory.Load16(pair + 2));
    memory.Store32(frame + 80, FloatRegisterBits(memory.Load32(vector + uint32_t(first) * 4)));
    memory.Store32(frame + 84, FloatRegisterBits(memory.Load32(vector + uint32_t(second) * 4)));
    uint32_t node = memory.Load32(rootAt);
    if (node == 0xFFFFFFFF)
        return node;
    double px = Real(memory, frame + 80), py = Real(memory, frame + 84), zero = Real(memory, kRealZero);
    for (uint32_t steps = 0; (node & 0x80000000) != 0; steps++)
    {
        if (steps >= kMaxSteps)
            return std::nullopt;
        uint32_t i = node & 0x7FFFFFFF;
        if (int32_t(i) >= int32_t(memory.Load32(tree + 36)))
            return 0xFFFFFFFFu;
        uint32_t line = memory.Load32(tree + 40) + i * 20;
        double d = Single(Real(memory, line + 0) * px);
        d = Single(Real(memory, line + 4) * py + d);
        d = Single(d - Real(memory, line + 8));
        node = d > zero ? memory.Load32(line + 12) : memory.Load32(line + 16);
        if (node == 0xFFFFFFFF)
            return node;
    }
    return node;
})
