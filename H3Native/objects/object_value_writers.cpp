// Object value writers (docs/ROADMAP.md 6.4 simulation, objects): a real
// driven toward its limits at a rate scaled by |f1| and a time step,
// decompiled as H3_REPLACE_STORES (replace.h). Float steps follow the
// listing one single-precision rounding at a time; NaN per `fcmpu` +
// branch sense. Declines when the host is in flush mode
// (ppc::FlushModeOn). It calls nothing. Names are guesses ("name
// unconfirmed").

#include "cseries/ppc_float.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 8700: 1.0; + 800 more: 0.0.
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// real_drive_toward_limit(r3 value, r4 parameters, f1 input, f2 seconds)
// -> r3 as it came: rate a = +8 x |f1| x f2, b = +12 x |f1| x f2. For f1
// above 0.0 (NaN excluded) the value rises: v <= -b -> v + b; else v >=
// 0 -> v + a; else (v / b + 1) x a; stored, then clamped to the maximum
// +0 (`ble`: NaN stays NaN) and stored again. Otherwise it falls:
// v >= b -> v - b; v <= 0 -> v - a; else (v / b - 1) x a; stored, then
// clamped to -+4 (`bgt`: NaN takes it) and stored again (name
// unconfirmed).
H3_REPLACE_STORES(820F11C8, real_drive_toward_limit, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t value = ctx.r3.u32, parameters = ctx.r4.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    double f0 = ppc::Abs(f1);
    double f12 = Real(kRealZero);
    double f13 = Single(Real(parameters + 8) * f0);
    f0 = Single(Real(parameters + 12) * f0);
    double f11 = Single(f13 * f2);
    f13 = Real(value);
    f0 = Single(f0 * f2);
    if (f1 > f12)
    {
        double f10 = ppc::Neg(f0);
        if (!(f13 > f10))
            f0 = Single(f13 + f0);
        else if (!(f13 < f12))
            f0 = Single(f13 + f11);
        else
        {
            f13 = Single(f13 / f0);
            f0 = Single(f13 + Real(kRealOne));
            f0 = Single(f0 * f11);
        }
        stores.Store32(value, SingleBits(f0));
        double maximum = Real(parameters + 0);
        if (f0 > maximum)
            f0 = maximum;
        stores.Store32(value, SingleBits(f0));
        return ctx.r3.u32;
    }
    if (!(f13 < f0))
        f0 = Single(f13 - f0);
    else if (!(f13 > f12))
        f0 = Single(f13 - f11);
    else
    {
        f13 = Single(f13 / f0);
        f0 = Single(f13 - Real(kRealOne));
        f0 = Single(f0 * f11);
    }
    stores.Store32(value, SingleBits(f0));
    double minimum = ppc::Neg(Real(parameters + 4));
    if (!(f0 > minimum))
        f0 = minimum;
    stores.Store32(value, SingleBits(f0));
    return ctx.r3.u32;
})
