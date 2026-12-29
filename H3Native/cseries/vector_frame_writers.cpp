// Two directions at right angles to each other, and the way from one point to another.
//
// The functions round after each step like the original, so that the results are the same to the last bit.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Single;
    using cseries::vectors::Cross;
    using cseries::vectors::ReadVector;
    using cseries::vectors::WriteVector;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kUpwards = 0x8203AAE4;  // (0, 0, 1): up
}

// Turns one direction so that it is at right angles to another. An object's "up" must always be at right angles to its "forward", and
// rounding makes that a bit wrong in time.
//   In:  r3 forward; r4 up, is changed
//   Out: f1 = how long it was before it was made 1 long (0 when both were the same direction)
// (name unconfirmed)
H3_REPLACE_FLOAT(823348F0, vector3d_orthonormalize_against, {
    const uint32_t forward = ctx.r3.u32, up = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // The direction at right angles to both, 1 long
    const uint32_t side = frame.Address(0);
    WriteVector(side, Cross(ReadVector(up), ReadVector(forward)));
    Call(ctx, base, vector3d_normalize, side);
    // And the one at right angles to that and to "forward" is the new "up"
    WriteVector(up, Cross(ReadVector(forward), ReadVector(side)));
    Call(ctx, base, vector3d_normalize, up);
    return ctx.f1.f64;
})

// Gives the direction from one point to another, and how far it is.
//   In:  r4 from; r5 to; r6 where to put the direction; f1 a distance to compare with; r7, r8 and r9 where to put f1, how far compared with
//          f1, and how far, or 0
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820C0B78, points_get_direction_and_distance, {
    const uint32_t from = ctx.r4.u32, to = ctx.r5.u32, directionOut = ctx.r6.u32, comparedOut = ctx.r7.u32, ratioOut = ctx.r8.u32,
                   distanceOut = ctx.r9.u32;
    const double compared = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    for (uint32_t o = 0; o < 12; o += 4)
        StoreFloat(frame.Address(0) + o, Single(Real(to + o) - Real(from + o)));
    // Make it 1 long. When both points are the same (0 far), it is straight up
    Call(ctx, base, vector3d_normalize, frame.Address(0));
    const double distance = ctx.f1.f64;
    const uint32_t direction = distance != Real(kZero) ? frame.Address(0) : kUpwards;
    // Never divide by 0
    const double ratio = compared > Real(kAlmostNothing) ? Single(distance / compared) : Real(kZero);
    // Hand out the direction, and each of the others only when the caller wants it
    Copy(directionOut, direction, 12);
    if (distanceOut != 0)
        StoreFloat(distanceOut, distance);
    if (comparedOut != 0)
        StoreFloat(comparedOut, compared);
    if (ratioOut != 0)
        StoreFloat(ratioOut, ratio);
    return 1u;
})
