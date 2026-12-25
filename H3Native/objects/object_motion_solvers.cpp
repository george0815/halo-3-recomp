// Movements that have to be done at a certain time, values that go to a goal, and two small things.
//
// These versions keep what they want to change in "stores", and it is written at the end. They round after each step like
// the original, so that the results are the same to the last bit.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kRaiseScale = 0x8273D02C;  // how much higher is "clearly higher" (1.3)

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
}

// Two movements shall end at the same time; let the one that would be done sooner take longer. Each has three
// phases: getting faster, going evenly, getting slower.
//   In:  r3 and r4 the two {+0 done, +8 speed at first, +12 how fast it gets faster, +16 how long, +20 how long
//        evenly, +28 how long it gets slower}; f2 how fast at most
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82324270, motion_profile_catch_up, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (objects::Load8(a) != 0 || objects::Load8(b) != 0)
        return ctx.r3.u32;
    // How long does each take in all?
    double f13 = Single(Real(a + 28) + Real(a + 20));
    double f12 = Single(Real(b + 28) + Real(b + 20));
    double f0 = Real(a + 16);
    double f11 = Real(b + 16);
    double f7 = Real(kRealZero);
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
    double speed = ctx.f2.f64;
    f13 = Real(profile + 16);
    f11 = Real(profile + 12);
    double f9 = Real(profile + 8);
    // Put a, b and c together from the profile's numbers. The order of the steps is the original's
    double f5 = Single(f11 * f13 + f9);
    f0 = Single(Real(profile + 20) + f12);
    double f8 = Real(kRealTwo);
    double f6 = Single(speed * f8);
    double f10 = Real(profile + 28);
    // The result can't be more than the smaller one of these two
    bool longer = f13 > f10;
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
    if (ppc::Abs(f13) < Real(kRealEpsilon))
    {
        uint32_t zero = SingleBits(f7);
        stores.Store32(profile + 16, zero);
        stores.Store32(profile + 28, zero);
        stores.Store32(profile + 20, zero);
        stores.Store8(profile + 0, 1);
        return ctx.r3.u32;
    }
    // And with this speed: how long must it go evenly to get just as far?
    f9 = Single(f13 * f8);
    stores.Store32(profile + 16, SingleBits(f12));
    // What is left for the last phase
    f12 = Single(f10 - f0);
    stores.Store32(profile + 28, SingleBits(f12));
    f12 = Single(f11 * f0 + f9);
    f0 = Single(f12 * f0);
    f0 = Single(f0 / f13);
    stores.Store32(profile + 20, SingleBits(f0));
    return ctx.r3.u32;
})

// Before a biped is made: a place is where its feet are, but some have their origin in the middle of their body. Lifts the place
// for those.
//   In:  r3 what the biped is made from {+0 its tag, +28 the place, +52 up}
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(823451D8, biped_adjust_placement, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t placement = ctx.r3.u32;
    uint32_t definition = objects::RawTagAddress(objects::Load32(placement + 0));
    uint32_t flags = objects::Load32(definition + 908);
    // 1 its origin is in the middle; 0x10 it flies, and doesn't need a floor
    if ((flags & 1) == 0 || (flags & 0x10) != 0)
        return ctx.r3.u32;
    StoreOverlay memory(stores);
    double height = Real(memory, definition + 920);
    for (uint32_t o = 0; o < 12; o += 4)
    {
        // Up from the place by its height
        double value = Single(Real(memory, placement + 52 + o) * height + Real(memory, placement + 28 + o));
        memory.Store32(placement + 28 + o, SingleBits(value));
    }
    return ctx.r3.u32;
})

// Moves a value a bit nearer to a goal, and keeps it between two limits.
//   In:  r3 value; r4 {greatest, least}; f1 goal; f2 how fast; f3 how much time
//   Out: r3 = 1 when it is there, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82577F38, value_step_toward_target, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t value = ctx.r3.u32, range = ctx.r4.u32;
    double target = ctx.f1.f64;
    StoreOverlay memory(stores);
    double f0 = Single(target - Real(memory, value));
    double f12 = Real(kRealZero);
    // It is there already
    if (f0 == f12)
        return 1;
    // Up or down?
    double f9 = Real(kRealOne), f10 = Real(kRealMinusOne);
    double f11 = f0 > f12 ? f9 : f10;
    f0 = Single(f11 * ctx.f2.f64);
    f0 = Single(f0 * ctx.f3.f64 + Real(memory, value));
    memory.Store32(value, SingleBits(f0));
    // Keep it between the limits
    uint32_t low = memory.Load32(range + 4);
    if (f0 < double(memory.LoadFloat(range + 4)))
        memory.Store32(value, objects::FloatRegisterBits(low));
    else
    {
        uint32_t high = memory.Load32(range + 0);
        if (f0 > double(memory.LoadFloat(range + 0)))
            memory.Store32(value, objects::FloatRegisterBits(high));
    }
    // Is the goal on the other side now? Then it went too far: stop right there
    f0 = Single(target - Real(memory, value));
    if (f0 != f12)
        f0 = f0 > f12 ? f9 : f10;
    if (f11 == f0)
        return 0;
    memory.Store32(value, SingleBits(target));
    return 1;
})

// Before any object is made: one with animations can't be larger or smaller than usual, so its size is 1.
//   In:  r3 what it is made from {+0 its tag, +88 the size}
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(82320998, object_base_adjust_placement, {
    uint32_t placement = ctx.r3.u32;
    uint32_t tag = objects::Load32(placement + 0);
    if (tag == objects::kNone)
        return ctx.r3.u32;
    // Its tag names a model, and that names the animations
    uint32_t model = objects::Load32(objects::RawTagAddress(tag) + 64);
    if (model == objects::kNone)
        return ctx.r3.u32;
    // It has none: any size is fine
    if (objects::Load32(objects::RawTagAddress(model) + 60) == objects::kNone)
        return ctx.r3.u32;
    stores.Store32(placement + 88, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    return ctx.r3.u32;
})

// Notes a value (how strong a hit was, for example), if it is a good deal higher than the last or the last one is
// long ago.
//   In:  r3 {+25 there is one, +32 the value, +168 since when, +172 the last one}; f1 value
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82249E28, timed_value_raise, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32;
    double value = ctx.f1.f64;
    if (value == Real(kRealZero))
        return ctx.r3.u32;
    // There is a higher one already
    if (objects::Load8(record + 25) != 0 && !(value > Real(record + 32)))
        return ctx.r3.u32;
    uint32_t start = objects::Load32(record + 168);
    if (start != objects::kNone)
    {
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        int32_t ticksPerSecond = objects::LoadS16(time + 4);
        int32_t elapsed = int32_t(objects::Load32(time + 12) - start);
        // The original leaves its numbers on the stack; so do we
        stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticksPerSecond)));
        // A fifth of a second in ticks. Plus a half to round to the nearest
        double f12 = Single(double(int64_t(ticksPerSecond)));
        double f0 = Single(f12 * Real(kRealFifth) + Real(kRealHalf));
        int32_t ticks = ppc::Fctiwz(f0);
        stores.Store32(ctx.r1.u32 - 16, uint32_t(ticks));
        // Not long ago: it has to be clearly higher
        if (!(elapsed > ticks))
        {
            double limit = Single(Real(record + 172) * Real(kRaiseScale));
            if (!(value > limit))
                return ctx.r3.u32;
        }
    }
    stores.Store32(record + 32, SingleBits(value));
    stores.Store8(record + 25, 1);
    return ctx.r3.u32;
})
