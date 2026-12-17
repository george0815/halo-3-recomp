// Writers of arrays of reals (docs/ROADMAP.md 6.4; addresses 8223-822F):
// screen effect values mixed into a block and gains from a curve over 256
// samples, decompiled as H3_REPLACE_STORES (replace.h). They call nothing.
// They are called
// in flush mode, which they turn off (ppc::FlushModeOff), and decline on
// NaN inputs where the result would depend on which NaN wins.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 9500: 0.0, + 8700: 1.0.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
}

// screen_effect_values_merge(r3 values, r4 other, f1 scale held in [0, 1])
// -> values: each of the 14 reals the larger of its own and the other's x
// the scale; 8 to 10, which rest at 1.0, the smaller of their own and the
// other's x the scale + 1.0 - scale (name unconfirmed).
H3_REPLACE_STORES(8223D820, screen_effect_values_merge, {
    ppc::FlushModeOff flushModeOff(ctx);
    if (std::isnan(ctx.f1.f64))
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t values = ctx.r3.u32, other = ctx.r4.u32;
    double zero = real(kRealZero), one = real(kRealOne), scale = ctx.f1.f64;
    scale = !(scale > zero) ? zero : scale < one ? scale : one;
    double rest = Single(one - scale);
    for (uint32_t i = 0; i < 14; i++)
    {
        double value = Single(real(other + i * 4) * scale), own = real(values + i * 4);
        bool least = i >= 8 && i <= 10;
        if (least)
            value = Single(rest + value);
        if (std::isnan(value))
            return std::nullopt;
        // An own NaN loses to the other value, but stays among the least.
        memory.Store32(values + i * 4, SingleBits((own > value) != least ? own : value));
    }
    return values;
})

// sample_gains_get(r3 curve, r4 samples, r5 out, r6 settings (packed)) ->
// r3 as it came: for 256 samples the gain of their size: above the
// settings' +11 the curve's (+1176 .. +1188: x^4, x^3, x^2, x), at most
// their +27, x (+23 + 1.0), over the size. The last four samples' locals
// (sp - 48 .. - 4) recorded, no frame (name unconfirmed).
H3_REPLACE_STORES(822F9AB8, sample_gains_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t curve = ctx.r3.u32, samples = ctx.r4.u32, out = ctx.r5.u32, settings = ctx.r6.u32, sp = ctx.r1.u32;
    double zero = real(kRealZero), one = real(kRealOne);
    double least = double(objects::LoadFloat(settings + 11)), most = double(objects::LoadFloat(settings + 27));
    double gain = Single(double(objects::LoadFloat(settings + 23)) + one);
    const double c[4] = { real(curve + 1176), real(curve + 1180), real(curve + 1184), real(curve + 1188) };
    if (std::isnan(least) || std::isnan(most) || std::isnan(gain) || std::isnan(c[0]) || std::isnan(c[1]) || std::isnan(c[2])
        || std::isnan(c[3]))
        return std::nullopt;
    for (uint32_t i = 0; i < 4; i++)
    {
        memory.Store32(sp - 48 + i * 12, objects::Load32(settings + 11));
        memory.Store32(sp - 44 + i * 12, objects::Load32(settings + 27));
        memory.Store32(sp - 40 + i * 12, objects::Load32(settings + 23));
    }
    for (uint32_t i = 0; i < 256; i++)
    {
        double size = ppc::Abs(real(samples + i * 4)), value = size;
        if (size > least)
        {
            double square = Single(size * size), cube = Single(square * size), fourth = Single(square * square);
            value = Single(fourth * c[0] + Single(cube * c[1]));
            value = Single(c[2] * square + value);
            value = Single(c[3] * size + value);
        }
        if (value > most)
            value = most;  // a NaN stays
        value = Single(gain * value);
        if (size != zero)
            value = Single(value / size);
        memory.Store32(out + i * 4, SingleBits(value));
    }
    return curve;
})
