// Movements that have to be done at a certain time, values that go to a goal, and two small things.
//
// The functions round after each step like the original, so that the results are the same to the last bit.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::FloatRegisterBits;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kRaiseScale = 0x8273D02C;  // how much higher is "clearly higher" (1.3)
}

// Two movements shall end at the same time; let the one that would be done sooner take longer. Each has three
// phases: getting faster, going evenly, getting slower.
//   In:  r3 and r4 the two {+0 done, +8 speed at first, +12 how fast it gets faster, +16 how long, +20 how long
//        evenly, +28 how long it gets slower}; f2 how fast at most
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82324270, motion_profile_catch_up, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (Load8(a) != 0 || Load8(b) != 0)
        return ctx.r3.u32;
    // How long does each take in all?
    double f13 = Single(Real(a + 28) + Real(a + 20));
    double f12 = Single(Real(b + 28) + Real(b + 20));
    double f0 = Real(a + 16);
    double f11 = Real(b + 16);
    const double f7 = Real(kZero);
    f13 = Single(f13 + f0);
    f12 = Single(f12 + f11);
    uint32_t profile;
    // The one that is done sooner; f12 = by how much
    if (f0 > f7 && f13 < f12)
    {
        profile = a;
        f12 = Single(f12 - f13);
    }
    else
    {
        // The other way round: is the second one done sooner?
        if (!(f11 > f7))
            return ctx.r3.u32;
        if (!(f12 < f13))
            return ctx.r3.u32;
        profile = b;
        f12 = Single(f13 - f12);
    }
    if (profile == 0)
        return ctx.r3.u32;
    // By how much less must it get faster? That gives an equation with x^2, solved with the formula from school:
    // (sqrt(b^2 - 4ac) - b) / 2a
    const double speed = ctx.f2.f64;
    f13 = Real(profile + 16);
    f11 = Real(profile + 12);
    double f9 = Real(profile + 8);
    // Put a, b and c together from the profile's numbers. The order of the steps is the original's
    double f5 = Single(f11 * f13 + f9);
    f0 = Single(Real(profile + 20) + f12);
    const double f8 = Real(kRealTwo);
    const double f6 = Single(speed * f8);
    const double f10 = Real(profile + 28);
    // The result can't be more than the smaller one of these two
    const bool longer = f13 > f10;
    f0 = Single(f0 * speed);
    f5 = ppc::Abs(f5);
    f12 = Single(f5 * f12);
    f12 = ppc::Neg(f12);
    f5 = Single(f12 * speed);
    f12 = Single(f5 * Real(kRealFour));
    // b * b - 4 * a * c, its root, minus b, divided by 2 * a
    f12 = Single(f0 * f0 - f12);
    f12 = Single(std::sqrt(f12));
    f0 = Single(f12 - f0);
    f0 = Single(f0 / f6);
    f12 = longer ? f10 : f13;
    // Not more than there is of the phase
    if (f0 > f12)
        f0 = longer ? f10 : f13;
    // Nothing to change
    if (!(f0 > f7))
        return ctx.r3.u32;
    // Get faster for a shorter time; how fast is it then?
    f12 = Single(f13 - f0);
    f13 = Single(f12 * f11 + f9);
    // It doesn't move at all: done
    if (ppc::Abs(f13) < Real(kAlmostNothing))
    {
        const uint32_t zero = SingleBits(f7);
        Store32(profile + 16, zero);
        Store32(profile + 28, zero);
        Store32(profile + 20, zero);
        Store8(profile + 0, 1);
        return ctx.r3.u32;
    }
    // And with this speed: how long must it go evenly to get just as far?
    f9 = Single(f13 * f8);
    StoreFloat(profile + 16, f12);
    // What is left for the last phase
    f12 = Single(f10 - f0);
    StoreFloat(profile + 28, f12);
    f12 = Single(f11 * f0 + f9);
    f0 = Single(f12 * f0);
    f0 = Single(f0 / f13);
    StoreFloat(profile + 20, f0);
    return ctx.r3.u32;
})

// Before a biped is made: a place is where its feet are, but some have their origin in the middle of their body. Lifts the place
// for those.
//   In:  r3 what the biped is made from {+0 its tag, +28 the place, +52 up}
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(823451D8, biped_adjust_placement, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t placement = ctx.r3.u32;
    const uint32_t definition = RawTagAddress(Load32(placement + 0));
    const uint32_t flags = Load32(definition + 908);
    // 1 its origin is in the middle; 0x10 it flies, and doesn't need a floor
    if ((flags & 1) == 0 || (flags & 0x10) != 0)
        return ctx.r3.u32;
    const double height = Real(definition + 920);
    for (uint32_t o = 0; o < 12; o += 4)
    {
        // Up from the place by its height
        const double value = Single(Real(placement + 52 + o) * height + Real(placement + 28 + o));
        StoreFloat(placement + 28 + o, value);
    }
    return ctx.r3.u32;
})

// Moves a value a bit nearer to a goal, and keeps it between two limits.
//   In:  r3 value; r4 {greatest, least}; f1 goal; f2 how fast; f3 how much time
//   Out: r3 = 1 when it is there, else 0
// (name unconfirmed)
H3_REPLACE_INT(82577F38, value_step_toward_target, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t value = ctx.r3.u32, range = ctx.r4.u32;
    const double target = ctx.f1.f64;
    double f0 = Single(target - Real(value));
    const double f12 = Real(kZero);
    // It is there already
    if (f0 == f12)
        return 1;
    // Up or down?
    const double f9 = Real(kOne), f10 = Real(kRealMinusOne);
    const double f11 = f0 > f12 ? f9 : f10;
    f0 = Single(f11 * ctx.f2.f64);
    f0 = Single(f0 * ctx.f3.f64 + Real(value));
    StoreFloat(value, f0);
    // Keep it between the limits
    const uint32_t low = Load32(range + 4);
    if (f0 < Real(range + 4))
        Store32(value, FloatRegisterBits(low));
    else
    {
        const uint32_t high = Load32(range + 0);
        if (f0 > Real(range + 0))
            Store32(value, FloatRegisterBits(high));
    }
    // Is the goal on the other side now? Then it went too far: stop right there
    f0 = Single(target - Real(value));
    if (f0 != f12)
        f0 = f0 > f12 ? f9 : f10;
    if (f11 == f0)
        return 0;
    StoreFloat(value, target);
    return 1;
})

// Before any object is made: one with animations can't be larger or smaller than usual, so its size is 1.
//   In:  r3 what it is made from {+0 its tag, +88 the size}
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(82320998, object_base_adjust_placement, {
    const uint32_t placement = ctx.r3.u32;
    const uint32_t tag = Load32(placement + 0);
    if (tag == kNone)
        return ctx.r3.u32;
    // Its tag names a model, and that names the animations
    const uint32_t model = Load32(RawTagAddress(tag) + 64);
    if (model == kNone)
        return ctx.r3.u32;
    // It has none: any size is fine
    if (Load32(RawTagAddress(model) + 60) == kNone)
        return ctx.r3.u32;
    StoreFloat(placement + 88, Real(kOne));
    return ctx.r3.u32;
})

// Notes a value (how strong a hit was, for example), if it is a good deal higher than the last or the last one is
// long ago.
//   In:  r3 {+25 there is one, +32 the value, +168 since when, +172 the last one}; f1 value
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82249E28, timed_value_raise, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = ctx.r3.u32;
    const double value = ctx.f1.f64;
    if (value == Real(kZero))
        return ctx.r3.u32;
    // There is a higher one already
    if (Load8(record + 25) != 0 && !(value > Real(record + 32)))
        return ctx.r3.u32;
    const uint32_t start = Load32(record + 168);
    if (start != kNone)
    {
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
        const int32_t ticksPerSecond = LoadS16(time + 4);
        const int32_t elapsed = int32_t(Load32(time + 12) - start);
        // The original leaves its numbers on the stack; so do we
        Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticksPerSecond)));
        // A fifth of a second in ticks. Plus a half to round to the nearest
        const double f12 = Single(double(int64_t(ticksPerSecond)));
        const double f0 = Single(f12 * Real(kRealFifth) + Real(kHalf));
        const int32_t ticks = ppc::Fctiwz(f0);
        Store32(ctx.r1.u32 - 16, uint32_t(ticks));
        // Not long ago: it has to be clearly higher
        if (!(elapsed > ticks))
        {
            const double limit = Single(Real(record + 172) * Real(kRaiseScale));
            if (!(value > limit))
                return ctx.r3.u32;
        }
    }
    StoreFloat(record + 32, value);
    Store8(record + 25, 1);
    return ctx.r3.u32;
})
