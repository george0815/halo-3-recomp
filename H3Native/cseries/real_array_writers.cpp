// Work on whole rows of floats: mixing screen effects, and a loudness curve (docs/ROADMAP.md 6.4).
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
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
}

// Adds a screen effect to the ones already there: of each value, the stronger of the two stays.
//   In:  r3 14 values; r4 the new effect's 14; f1 how strong it is, 0 to 1
//   Out: r3 unchanged
// Values 8 to 10 do nothing at 1 and get stronger toward 0, so for those the lower one stays.
// (name unconfirmed)
H3_REPLACE_STORES(8223D820, screen_effect_values_merge, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // Not a number: let the original function handle it
    if (std::isnan(ctx.f1.f64))
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t values = ctx.r3.u32, other = ctx.r4.u32;
    // Keep the strength between 0 and 1
    double zero = real(kRealZero), one = real(kRealOne), scale = ctx.f1.f64;
    scale = !(scale > zero) ? zero : scale < one ? scale : one;
    // For the values that rest at 1: how much of that 1 is left at this strength
    double rest = Single(one - scale);
    for (uint32_t i = 0; i < 14; i++)
    {
        // The new effect's value at this strength, and the one that is there
        double value = Single(real(other + i * 4) * scale), own = real(values + i * 4);
        bool least = i >= 8 && i <= 10;
        // 8 to 10: move from 1 toward the new value instead of from 0
        if (least)
            value = Single(rest + value);
        if (std::isnan(value))
            return std::nullopt;
        // Keep the stronger one: the higher, or for 8 to 10 the lower. "Not a number" (NaN) loses, except among
        // those where the lower wins
        memory.Store32(values + i * 4, SingleBits((own > value) != least ? own : value));
    }
    return values;
})

// Works out how much to change the loudness of each of 256 numbers, from a curve.
//   In:  r3 curve {+1176 to +1188 its four factors}; r4 the numbers; r6 settings {+11 where the curve starts,
//        +27 the most, +23 extra gain}
//   Out: r5 the 256 factors; r3 unchanged
// (name unconfirmed: it looks like part of a sound effect)
H3_REPLACE_STORES(822F9AB8, sample_gains_get, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t curve = ctx.r3.u32, samples = ctx.r4.u32, out = ctx.r5.u32, settings = ctx.r6.u32, sp = ctx.r1.u32;
    double zero = real(kRealZero), one = real(kRealOne);
    // The settings: where the curve starts, the most it may give, and the extra gain on top
    double least = double(objects::LoadFloat(settings + 11)), most = double(objects::LoadFloat(settings + 27));
    double gain = Single(double(objects::LoadFloat(settings + 23)) + one);
    // The curve's four factors
    const double c[4] = { real(curve + 1176), real(curve + 1180), real(curve + 1184), real(curve + 1188) };
    // Not a number: let the original function handle it
    if (std::isnan(least) || std::isnan(most) || std::isnan(gain) || std::isnan(c[0]) || std::isnan(c[1]) || std::isnan(c[2])
        || std::isnan(c[3]))
        return std::nullopt;
    // The original leaves copies of the settings on the stack; the check compares that
    for (uint32_t i = 0; i < 4; i++)
    {
        memory.Store32(sp - 48 + i * 12, objects::Load32(settings + 11));
        memory.Store32(sp - 44 + i * 12, objects::Load32(settings + 27));
        memory.Store32(sp - 40 + i * 12, objects::Load32(settings + 23));
    }
    // Now the 256 numbers. Only their size counts, not their sign
    for (uint32_t i = 0; i < 256; i++)
    {
        double size = ppc::Abs(real(samples + i * 4)), value = size;
        // Above the start of the curve: c0 * x^4 + c1 * x^3 + c2 * x^2 + c3 * x
        if (size > least)
        {
            double square = Single(size * size), cube = Single(square * size), fourth = Single(square * square);
            value = Single(fourth * c[0] + Single(cube * c[1]));
            value = Single(c[2] * square + value);
            value = Single(c[3] * size + value);
        }
        // Not more than the most, then the extra gain
        if (value > most)
            value = most;  // "Not a number" (NaN) has to go the same way here as on the console
        value = Single(gain * value);
        // Divide by the size: the caller gets a factor to multiply with, not the new value
        if (size != zero)
            value = Single(value / size);
        memory.Store32(out + i * 4, SingleBits(value));
    }
    return curve;
})
