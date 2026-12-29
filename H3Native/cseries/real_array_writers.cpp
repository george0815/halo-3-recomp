// Work on whole rows of floats: mixing screen effects, and a loudness curve.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Single;
    namespace ppc = cseries::ppc;
}

// Adds a screen effect to the ones already there: of each value, the stronger of the two stays.
//   In:  r3 14 values; r4 the new effect's 14; f1 how strong it is, 0 to 1
//   Out: r3 unchanged
// Values 8 to 10 do nothing at 1 and get stronger toward 0, so for those the lower one stays.
// (name unconfirmed)
H3_REPLACE_INT(8223D820, screen_effect_values_merge, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t values = ctx.r3.u32, other = ctx.r4.u32;
    // Keep the strength between 0 and 1
    double zero = Real(kZero), one = Real(kOne), scale = ctx.f1.f64;
    scale = !(scale > zero) ? zero : scale < one ? scale : one;
    // For the values that rest at 1: how much of that 1 is left at this strength
    const double rest = Single(one - scale);
    for (uint32_t i = 0; i < 14; i++)
    {
        // The new effect's value at this strength, and the one that is there
        double value = Single(Real(other + i * 4) * scale), own = Real(values + i * 4);
        const bool least = i >= 8 && i <= 10;
        // 8 to 10: move from 1 toward the new value instead of from 0
        if (least)
            value = Single(rest + value);
        // Keep the stronger one: the higher, or for 8 to 10 the lower. "Not a number" (NaN) loses, except among
        // those where the lower wins
        StoreFloat(values + i * 4, (own > value) != least ? own : value);
    }
    return values;
})

// Works out how much to change the loudness of each of 256 numbers, from a curve.
//   In:  r3 curve {+1176 to +1188 its four factors}; r4 the numbers; r5 where to put the 256 factors; r6 settings {+11 where the curve starts,
//          +23 extra gain, +27 the most}
//   Out: r3 unchanged
// (name unconfirmed: it looks like part of a sound effect)
H3_REPLACE_INT(822F9AB8, sample_gains_get, {
    const uint32_t curve = ctx.r3.u32, numbers = ctx.r4.u32, out = ctx.r5.u32, settings = ctx.r6.u32;
    const uint32_t sp = ctx.r1.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    for (uint32_t i = 0; i < 256; i++)
    {
        // The settings aren't at even addresses, so the original copies them to the stack first; so do we
        const uint32_t kept = sp - 48 + i % 4 * 12;
        Store32(kept, Load32(settings + 11));
        Store32(kept + 4, Load32(settings + 27));
        Store32(kept + 8, Load32(settings + 23));
        const double start = Real(kept), most = Real(kept + 4), gain = Single(Real(kept + 8) + one);
        // Only the size of a number counts, not its sign
        const double size = ppc::Abs(Real(numbers + i * 4));
        double value = size;
        if (size > start)
        {
            // Above the start of the curve: a * x^4 + b * x^3 + c * x^2 + d * x
            const double square = Single(size * size), cube = Single(square * size), fourth = Single(square * square);
            value = Single(fourth * Real(curve + 1176) + Single(cube * Real(curve + 1180)));
            value = Single(Real(curve + 1184) * square + value);
            value = Single(Real(curve + 1188) * size + value);
        }
        // Not more than the most, then the extra gain
        value = Single(gain * (most < value ? most : value));
        // Divide by the size: the caller gets a factor to multiply with, not the new value
        StoreFloat(out + i * 4, size != zero ? Single(value / size) : value);
    }
    return curve;
})
