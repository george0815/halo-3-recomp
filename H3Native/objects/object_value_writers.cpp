// A value that is driven up or down, like the steering wheel of a vehicle.
//
// These versions keep what they want to change in "stores", and it is written at the end. They round after each step like
// the original, so that the results are the same to the last bit.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// Moves a value on in the direction that somebody steers. If it still points the other way, it goes back faster
// first.
//   In:  r3 value, is changed; r4 settings {+0 greatest, +4 least (without the sign), +8 how fast, +12 how fast
//        back}; f1 how much is steered, below 0 down; f2 how much time
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820F11C8, real_drive_toward_limit, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t value = ctx.r3.u32, parameters = ctx.r4.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    // How much in this time, both ways?
    double f0 = ppc::Abs(f1);
    double f12 = Real(kRealZero);
    double f13 = Single(Real(parameters + 8) * f0);
    f0 = Single(Real(parameters + 12) * f0);
    double f11 = Single(f13 * f2);
    f13 = Real(value);
    f0 = Single(f0 * f2);
    // Up
    if (f1 > f12)
    {
        double f10 = ppc::Neg(f0);
        // Far on the other side: go back
        if (!(f13 > f10))
            f0 = Single(f13 + f0);
        // On this side: go on
        else if (!(f13 < f12))
            f0 = Single(f13 + f11);
        else
        {
            // It would go over 0 now: use the rest of the time to go on
            f13 = Single(f13 / f0);
            f0 = Single(f13 + Real(kRealOne));
            f0 = Single(f0 * f11);
        }
        stores.Store32(value, SingleBits(f0));
        // Not more than the greatest
        double maximum = Real(parameters + 0);
        if (f0 > maximum)
            f0 = maximum;
        stores.Store32(value, SingleBits(f0));
        return ctx.r3.u32;
    }
    // Down: just the same with the other sign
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
    // Not less than the least
    double minimum = ppc::Neg(Real(parameters + 4));
    if (!(f0 > minimum))
        f0 = minimum;
    stores.Store32(value, SingleBits(f0));
    return ctx.r3.u32;
})
