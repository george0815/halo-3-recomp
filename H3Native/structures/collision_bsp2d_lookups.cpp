// Finding which small piece of a wall or floor a point is on.
//
// A large flat surface is made of pieces. To find the right one quickly, there is a tree of lines (a "2D BSP"): is the
// point left or right of this line? Go on there, until only one piece is left.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealNegativeEpsilon = 0x8273A1C4;  // -0.0001
    constexpr uint32_t kAxisPairs = 0x8203AB30;  // which two axes are left when one is dropped, for each axis and side (6 bytes each)

    // A longer way can't be right: then the original function handles it
    constexpr uint32_t kMaxSteps = 0x10000;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // From a point in the level to one as seen from a matrix: take off its place, divide by its size, then see
    // how far it goes forward, left and up (dot products). False when a number isn't one (NaN)
    bool InverseTransformPoint(StoreOverlay& memory, uint32_t m, uint32_t p, uint32_t out)
    {
        // From where the matrix is to the point
        double dx = Single(Real(memory, p + 0) - Real(memory, m + 40));
        double dy = Single(Real(memory, p + 4) - Real(memory, m + 44));
        double dz = Single(Real(memory, p + 8) - Real(memory, m + 48));
        double scale = Real(memory, m + 0);
        // Undo that it is larger or smaller; never divide by 0
        if (!(scale == Real(memory, kRealOne)))
        {
            // A size of nearly 0 is replaced by the smallest number allowed, with the same sign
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
            // Now divide by it, for x, y and z
            double inverse = Single(Real(memory, kRealOne) / clamped);
            dx = Single(inverse * dx);
            dy = Single(inverse * dy);
            dz = Single(inverse * dz);
        }
        // Then the dot product with each direction: that undoes the turning
        double r[3];
        for (uint32_t axis = 0; axis < 3; axis++)
        {
            uint32_t row = m + 4 + axis * 12;
            // How much of it goes in each of the three directions?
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

// Finds the piece of a flat surface that a point is on.
//   In:  r3 tree {+36 how many lines, +40 lines}; r4 shape {+16 planes, +64 surfaces}; r5 surface; r6 where each
//        surface's tree begins; r7 point; r8 matrix of the object that the surface belongs to, or 0
//   Out: r3 = number of the piece, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(820B2258, collision_surface_bsp2d_find, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t tree = ctx.r3.u32, collision = ctx.r4.u32, roots = ctx.r6.u32, point = ctx.r7.u32, matrix = ctx.r8.u32;
    int32_t surface = ctx.r5.s32;
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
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
    // The surface's plane; it may face the other way (0x8000)
    int32_t index = int16_t(memory.Load16(memory.Load32(collision + 64) + uint32_t(surface) * 12));
    uint32_t plane = memory.Load32(collision + 16) + ((uint32_t(index) << 4) & 0x7FFF0);
    uint32_t vector = frame + 96;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t bits = memory.Load32(plane + 4 * i);
        memory.Store32(vector + 4 * i, (index & 0x8000) != 0 ? (FloatRegisterBits(bits) ^ 0x80000000u) : bits);
    }
    double ay = std::fabs(Real(memory, vector + 4)), az = std::fabs(Real(memory, vector + 8)), ax = std::fabs(Real(memory, vector + 0));
    // For looking at it flat, leave out one of x, y and z: the one in whose direction the surface faces the most
    uint32_t axis;
    if (!(az < ay) && !(az < ax))
        axis = 2;
    else
        axis = !(ay < ax) ? 1 : 0;
    // From which side do we look at it?
    uint32_t side = Real(memory, vector + axis * 4) > Real(memory, kRealZero) ? 1 : 0;
    // The point as the object sees it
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
    // Which two are left, and in which order? From a table
    uint32_t pair = kAxisPairs + (axis * 2 + side) * 6;
    int32_t first = int16_t(memory.Load16(pair)), second = int16_t(memory.Load16(pair + 2));
    memory.Store32(frame + 80, FloatRegisterBits(memory.Load32(vector + uint32_t(first) * 4)));
    memory.Store32(frame + 84, FloatRegisterBits(memory.Load32(vector + uint32_t(second) * 4)));
    uint32_t node = memory.Load32(rootAt);
    if (node == 0xFFFFFFFF)
        return node;
    double px = Real(memory, frame + 80), py = Real(memory, frame + 84), zero = Real(memory, kRealZero);
    // As long as the highest bit is set, it is a line and not yet a piece
    for (uint32_t steps = 0; (node & 0x80000000) != 0; steps++)
    {
        if (steps >= kMaxSteps)
            return std::nullopt;
        uint32_t i = node & 0x7FFFFFFF;
        if (int32_t(i) >= int32_t(memory.Load32(tree + 36)))
            return 0xFFFFFFFFu;
        uint32_t line = memory.Load32(tree + 40) + i * 20;
        // On which side of the line is the point?
        double d = Single(Real(memory, line + 0) * px);
        d = Single(Real(memory, line + 4) * py + d);
        d = Single(d - Real(memory, line + 8));
        node = d > zero ? memory.Load32(line + 12) : memory.Load32(line + 16);
        if (node == 0xFFFFFFFF)
            return node;
    }
    return node;
})
