// Object motion solvers (docs/ROADMAP.md 6.4 simulation, objects): the
// motion profile catch-up solve (823243D8's neighbour), an object's
// velocity integration from its definition's rate, a stepped approach to a
// target inside a range, a definition-gated real reset and a timed value
// raise, decompiled as H3_REPLACE_STORES (replace.h). Float steps follow
// the listings one single-precision rounding at a time (fmadds / fmsubs as
// the recompiler writes them: the double expression, then rounded); NaN
// per `fcmpu` + branch sense; operand order kept. None of them calls
// anything. Float natives with arithmetic decline when the host is in
// flush mode (ppc::FlushModeOn): the originals turn it off first. Reads
// that follow a store go through a StoreOverlay; known stack writes are
// recorded. Names are guesses ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 8700: 1.0; + 9500: 0.0; + 11712: 0.5;
    // + 18700: 1e-4; 0x8202490C - 1588: 2.0, + 22680: 4.0.
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kRealFour = 0x8202A1A4;
    // lis -32253 (0x82030000) + 10552: -1.0; + 14428: 0.2.
    constexpr uint32_t kRealMinusOne = 0x82032938;
    constexpr uint32_t kRealFifth = 0x8203385C;
    // lis -32140 (0x82740000) - 12244: a runtime real (1.3 in the image).
    constexpr uint32_t kRaiseScale = 0x8273D02C;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
}

// motion_profile_catch_up(r3 a, r4 b, f2 speed) -> r3 as it came: both
// profiles' byte +0 clear, and one of them behind the other (sums +16 +
// +20 + +28, a's taken when a's +16 is above 0.0 and its sum is below
// b's, else b's when b's +16 is above 0.0 and b's sum is below a's;
// nothing otherwise, NaN included): the behind one's accelerating phase is re-solved for the
// difference d. With duration t = +16, acceleration a = +12, start speed
// v0 = +8: v1 = |a t + v0|, cruise = (+20 + d) x speed; the root x =
// (sqrt(cruise^2 - 4 (-(v1 d) speed)) - cruise) / (2 speed), capped at
// +28 when t is above +28, else at t. x not above 0.0: nothing; else t' =
// t - x, v = t' a + v0; |v| below 1e-4 ->
// +16 / +28 / +20 = 0.0 and byte +0 = 1; else +16 = t', +28 = +28 - x, +20
// = ((a x + 2 v) x) / v (name unconfirmed).
H3_REPLACE_STORES(82324270, motion_profile_catch_up, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (objects::Load8(a) != 0 || objects::Load8(b) != 0)
        return ctx.r3.u32;
    double f13 = Single(Real(a + 28) + Real(a + 20));
    double f12 = Single(Real(b + 28) + Real(b + 20));
    double f0 = Real(a + 16);
    double f11 = Real(b + 16);
    double f7 = Real(kRealZero);
    f13 = Single(f13 + f0);
    f12 = Single(f12 + f11);
    uint32_t profile;
    if (f0 > f7 && f13 < f12)
    {
        profile = a;
        f12 = Single(f12 - f13);
    }
    else
    {
        if (!(f11 > f7))
            return ctx.r3.u32;
        if (!(f12 < f13))
            return ctx.r3.u32;
        profile = b;
        f12 = Single(f13 - f12);
    }
    if (profile == 0)
        return ctx.r3.u32;
    double speed = ctx.f2.f64;
    f13 = Real(profile + 16);
    f11 = Real(profile + 12);
    double f9 = Real(profile + 8);
    double f5 = Single(f11 * f13 + f9);
    f0 = Single(Real(profile + 20) + f12);
    double f8 = Real(kRealTwo);
    double f6 = Single(speed * f8);
    double f10 = Real(profile + 28);
    bool longer = f13 > f10;
    f0 = Single(f0 * speed);
    f5 = ppc::Abs(f5);
    f12 = Single(f5 * f12);
    f12 = ppc::Neg(f12);
    f5 = Single(f12 * speed);
    f12 = Single(f5 * Real(kRealFour));
    f12 = Single(f0 * f0 - f12);
    f12 = Single(std::sqrt(f12));
    f0 = Single(f12 - f0);
    f0 = Single(f0 / f6);
    f12 = longer ? f10 : f13;
    if (f0 > f12)
        f0 = longer ? f10 : f13;
    if (!(f0 > f7))
        return ctx.r3.u32;
    f12 = Single(f13 - f0);
    f13 = Single(f12 * f11 + f9);
    if (ppc::Abs(f13) < Real(kRealEpsilon))
    {
        uint32_t zero = SingleBits(f7);
        stores.Store32(profile + 16, zero);
        stores.Store32(profile + 28, zero);
        stores.Store32(profile + 20, zero);
        stores.Store8(profile + 0, 1);
        return ctx.r3.u32;
    }
    f9 = Single(f13 * f8);
    stores.Store32(profile + 16, SingleBits(f12));
    f12 = Single(f10 - f0);
    stores.Store32(profile + 28, SingleBits(f12));
    f12 = Single(f11 * f0 + f9);
    f0 = Single(f12 * f0);
    f0 = Single(f0 / f13);
    stores.Store32(profile + 20, SingleBits(f0));
    return ctx.r3.u32;
})

// object_integrate_rate_vector(r3 object) -> r3 as it came: the
// definition (tag of word +0) with +908 bit 0 set and bit 4 clear: the
// three reals +28 / +32 / +36 += +52 / +56 / +60 x the definition's +920
// (fmadds each) (name unconfirmed).
H3_REPLACE_STORES(823451D8, object_integrate_rate_vector, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t object = ctx.r3.u32;
    uint32_t definition = objects::RawTagAddress(objects::Load32(object + 0));
    uint32_t flags = objects::Load32(definition + 908);
    if ((flags & 1) == 0 || (flags & 0x10) != 0)
        return ctx.r3.u32;
    StoreOverlay memory(stores);
    double rate = Real(memory, definition + 920);
    for (uint32_t o = 0; o < 12; o += 4)
    {
        double value = Single(Real(memory, object + 52 + o) * rate + Real(memory, object + 28 + o));
        memory.Store32(object + 28 + o, SingleBits(value));
    }
    return ctx.r3.u32;
})

// value_step_toward_target(r3 value, r4 range (+0 high, +4 low), f1
// target, f2 rate, f3 dt) -> r3: 1 when the value already equals the
// target. Else direction s = 1.0 when target - value is above 0.0 (else
// -1.0, NaN included); value += s x rate x dt, stored, then clamped to the
// range (below low -> low; else above high -> high; NaN stays). If the
// direction toward the target is still s (0.0 counts as different) r3 =
// 0; else value = target and r3 = 1 (name unconfirmed).
H3_REPLACE_STORES(82577F38, value_step_toward_target, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t value = ctx.r3.u32, range = ctx.r4.u32;
    double target = ctx.f1.f64;
    StoreOverlay memory(stores);
    double f0 = Single(target - Real(memory, value));
    double f12 = Real(kRealZero);
    if (f0 == f12)
        return 1;
    double f9 = Real(kRealOne), f10 = Real(kRealMinusOne);
    double f11 = f0 > f12 ? f9 : f10;
    f0 = Single(f11 * ctx.f2.f64);
    f0 = Single(f0 * ctx.f3.f64 + Real(memory, value));
    memory.Store32(value, SingleBits(f0));
    uint32_t low = memory.Load32(range + 4);
    if (f0 < double(memory.LoadFloat(range + 4)))
        memory.Store32(value, objects::FloatRegisterBits(low));
    else
    {
        uint32_t high = memory.Load32(range + 0);
        if (f0 > double(memory.LoadFloat(range + 0)))
            memory.Store32(value, objects::FloatRegisterBits(high));
    }
    f0 = Single(target - Real(memory, value));
    if (f0 != f12)
        f0 = f0 > f12 ? f9 : f10;
    if (f11 == f0)
        return 0;
    memory.Store32(value, SingleBits(target));
    return 1;
})

// object_reset_real_88_if_defined(r3 object) -> r3 as it came: the
// definition (tag of word +0) whose +64 tag's +60 is not NONE (each step
// stopping at NONE): +88 = 1.0 (name unconfirmed).
H3_REPLACE_STORES(82320998, object_reset_real_88_if_defined, {
    uint32_t object = ctx.r3.u32;
    uint32_t tag = objects::Load32(object + 0);
    if (tag == objects::kNone)
        return ctx.r3.u32;
    uint32_t child = objects::Load32(objects::RawTagAddress(tag) + 64);
    if (child == objects::kNone)
        return ctx.r3.u32;
    if (objects::Load32(objects::RawTagAddress(child) + 60) == objects::kNone)
        return ctx.r3.u32;
    stores.Store32(object + 88, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    return ctx.r3.u32;
})

// timed_value_raise(r3 record, f1 value) -> r3 as it came: f1 == 0.0 does
// nothing; with byte +25 set, f1 not above +32 (NaN too) does nothing.
// Otherwise,
// when the record's start tick +168 is NONE, or the ticks since it (game
// time TLS 188 +12 - +168) are above fctiwz(single(ticks per second) x 0.2
// + 0.5), or f1 is above +172 x the runtime real 0x8273D02C (`blelr`:
// NaN returns): +32 = f1,
// byte +25 = 1. The s16 ticks per second (std) and the fctiwz word
// (stfiwx) go through -16(r1): recorded (name unconfirmed).
H3_REPLACE_STORES(82249E28, timed_value_raise, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32;
    double value = ctx.f1.f64;
    if (value == Real(kRealZero))
        return ctx.r3.u32;
    if (objects::Load8(record + 25) != 0 && !(value > Real(record + 32)))
        return ctx.r3.u32;
    uint32_t start = objects::Load32(record + 168);
    if (start != objects::kNone)
    {
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        int32_t ticksPerSecond = objects::LoadS16(time + 4);
        int32_t elapsed = int32_t(objects::Load32(time + 12) - start);
        stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticksPerSecond)));
        double f12 = Single(double(int64_t(ticksPerSecond)));
        double f0 = Single(f12 * Real(kRealFifth) + Real(kRealHalf));
        int32_t ticks = ppc::Fctiwz(f0);
        stores.Store32(ctx.r1.u32 - 16, uint32_t(ticks));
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
