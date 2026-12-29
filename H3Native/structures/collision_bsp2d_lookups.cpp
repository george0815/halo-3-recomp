// Finding which small piece of a wall or floor a point is on.
//
// A large flat surface is made of pieces. To find the right one quickly, there is a tree of lines (a "2D BSP"): is the
// point left or right of this line? Go on there, until only one piece is left.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820B2420, bsp2d_find_leaf_large);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kAxisPairs = 0x8203AB30;  // which two axes are left when one is dropped, for each axis and side (6 bytes each)
}

// Finds the piece of a flat surface that a point is on.
//   In:  r3 tree {+36 how many lines, +40 lines}; r4 shape {+16 planes, +64 surfaces}; r5 surface; r6 {+0 how many surfaces, +4 where each
//          one's tree begins}; r7 point; r8 matrix of the object that the surface belongs to, or 0
//   Out: r3 = number of the piece, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820B2258, collision_surface_bsp2d_find, {
    const uint32_t tree = ctx.r3.u32, shape = ctx.r4.u32, surface = ctx.r5.u32, roots = ctx.r6.u32, point = ctx.r7.u32, matrix = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kPlaneBytes = 16, kSurfaceBytes = 12, kOtherWay = 0x8000;
    if (int32_t(surface) < 0 || int32_t(surface) >= int32_t(Load32(roots)))
        return kNone;
    // The direction in which the surface faces: its plane's, or the other way round
    const uint32_t vector = frame.Address(16), number = Load16(Load32(shape + 64) + surface * kSurfaceBytes),
                   plane = Load32(shape + 16) + (number & 0x7FFF) * kPlaneBytes;
    Copy(vector, plane, 12);
    if ((number & kOtherWay) != 0)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(vector + i, -Real(vector + i));
    }
    // For looking at it flat, leave out one of x, y and z: the one in whose direction it faces the most
    const double x = ppc::Abs(Real(vector)), y = ppc::Abs(Real(vector + 4)), z = ppc::Abs(Real(vector + 8));
    const uint32_t axis = !(z < y) && !(z < x) ? 2 : !(y < x) ? 1 : 0;
    // From which side do we look at it? The other two are in the table for this axis and side (6 bytes each)
    const uint32_t axes = kAxisPairs + (axis * 2 + (Real(vector + axis * 4) > Real(kZero) ? 1 : 0)) * 6;
    // The point as the object sees it
    if (matrix != 0)
        Call(ctx, base, matrix4x3_inverse_transform_point, matrix, point, vector);
    else
        Copy(vector, point, 12);
    const uint32_t flatPoint = frame.Address(0);
    StoreFloat(flatPoint, Real(vector + SignedShort(axes) * 4));
    StoreFloat(flatPoint + 4, Real(vector + SignedShort(axes + 2) * 4));
    return Call(ctx, base, bsp2d_find_leaf_large, tree, Load32(Load32(roots + 4) + surface * 4), flatPoint);
})
