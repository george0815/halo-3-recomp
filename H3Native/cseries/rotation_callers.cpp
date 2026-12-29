// Turning a vector toward another, but only so far.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Single;
    using cseries::vectors::Cross;
    using cseries::vectors::ReadVector;
    using cseries::vectors::WriteVector;
    namespace ppc = cseries::ppc;
}

// Turns one direction toward another, but at most by an angle.
//   In:  r3 where it should look; r4 where it looks now; r7 where to put the new one; f1 sine and f2 cosine of the greatest angle
//   Out: r3 = 1, or 0 when it is there (nearer than the angle)
// (name unconfirmed)
H3_REPLACE_INT(8210AA60, vector3d_turn_toward, {
    const uint32_t goal = ctx.r3.u32, now = ctx.r4.u32, out = ctx.r7.u32;
    const double sine = ctx.f1.f64, cosine = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The cosine of the angle between the two: the larger, the nearer. Near enough: just look there
    double between = Single(Real(now) * Real(goal));
    between = Single(Real(goal + 4) * Real(now + 4) + between);
    between = Single(Real(now + 8) * Real(goal + 8) + between);
    if (!(between < cosine))
    {
        Copy(out, goal, 12);
        return 0u;
    }
    // It turns about the axis that is at right angles to both
    const uint32_t axis = frame.Address(0);
    WriteVector(axis, Cross(ReadVector(now), ReadVector(goal)));
    Call(ctx, base, vector3d_normalize, axis);
    if (ctx.f1.f64 == Real(kZero))
    {
        // It looks exactly the other way: then any axis at right angles will do
        Call(ctx, base, vector3d_perpendicular, now, axis);
        Call(ctx, base, vector3d_normalize, axis);
    }
    Copy(out, now, 12);
    ctx.f1.f64 = sine;
    ctx.f2.f64 = cosine;
    Call(ctx, base, vector3d_rotate_about_axis, out, axis);
    return 1u;
})
