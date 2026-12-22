// Geometry for moving about: the way around something round, and a velocity that isn't too fast.
//
// These versions keep what they want to change in "stores", and it is written at the end. They round after each step like
// the original, so that the results are the same to the last bit.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealMargin = 0x82000A7C;  // 0.0039 (1 / 256)
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kZeroVector = 0x8203AA90;  // (0, 0, 0)

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    bool Finite(std::initializer_list<double> values)
    {
        for (double v : values)
            if (!std::isfinite(v))
                return false;
        return true;
    }

    // Whether at most one of the numbers isn't one (NaN), and all others are of an ordinary size
    bool Bounded(std::initializer_list<double> values)
    {
        int nans = 0;
        for (double v : values)
        {
            // NaN: "not a number"
            if (std::isnan(v))
                nans++;
            else if (!(ppc::Abs(v) <= 1e4))
                return false;
        }
        return nans <= 1;
    }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }
}

// Gives the two directions from a point that just touch a circle: to go past it on the left or on the right.
//   In:  r3 record {+12 circles of 20 bytes: +8 center, +16 radius}; r4 which; r5 point; f1 how much larger; r7 and
//        r8 where to put the directions (x, y); r9 where to put how far it is to where they touch
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820D0980, circle_tangent_directions, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t circle = ctx.r3.u32 + uint32_t(int32_t(int16_t(ctx.r4.u32))) * 20 + 12;
    uint32_t point = ctx.r5.u32;
    uint32_t left = ctx.r7.u32, right = ctx.r8.u32, distance = ctx.r9.u32;
    double px = Real(point + 0), py = Real(point + 4);
    double cx = Real(circle + 8), cy = Real(circle + 12), radius = Real(circle + 16);
    if (!Finite({ px, py, cx, cy, radius, ctx.f1.f64 }))
        return std::nullopt;
    // The vector from the point to the center, and by Pythagoras how long it is
    double f10 = Single(cy - py);
    double f11 = Single(cx - px);
    double zero = Real(kRealZero);
    double f0 = Single(f10 * f10);
    f0 = Single(f11 * f11 + f0);
    double f12 = Single(std::sqrt(f0));
    double one = Real(kRealOne);
    bool degenerate = ppc::Abs(f12) < Real(kRealEpsilon);
    // Make it 1 long
    if (!degenerate)
    {
        f0 = Single(one / f12);
        f11 = Single(f0 * f11);
        f10 = Single(f0 * f10);
        degenerate = !(f12 > zero);
    }
    // The point is right in the center: straight left and right
    if (degenerate)
    {
        stores.Store32(left + 0, SingleBits(zero));
        stores.Store32(distance, SingleBits(zero));
        stores.Store32(left + 4, SingleBits(Real(kRealMinusOne)));
        stores.Store32(right + 0, SingleBits(zero));
        stores.Store32(right + 4, SingleBits(one));
        return ctx.r3.u32;
    }
    // The radius, a bit larger. Divided by the distance it is the sine of the angle between the center and the
    // tangent
    double f8 = Single(radius + ctx.f1.f64);
    double f9 = Single(f8 + Real(kRealMargin));
    f0 = Single(f9 * f0);
    // Inside the circle: at most a right angle
    if (f0 > one)
        f0 = one;
    // And the cosine: by Pythagoras, as sine and cosine squared make 1
    double f13 = Single(ppc::Fnmsub(f0, f0, one));
    f9 = ppc::Neg(f0);
    f13 = Single(std::sqrt(f13));
    // Turn the direction to the center by this angle, once to each side
    f8 = Single(f13 * f11);
    double f7 = Single(f13 * f10);
    f13 = Single(f13 * f12);
    // How far it is to the point where the line touches the circle
    stores.Store32(distance, SingleBits(f13));
    stores.Store32(left + 0, SingleBits(Single(ppc::Fnmsub(f9, f10, f8))));
    stores.Store32(left + 4, SingleBits(Single(f9 * f11 + f7)));
    stores.Store32(right + 0, SingleBits(Single(ppc::Fnmsub(f0, f10, f8))));
    stores.Store32(right + 4, SingleBits(Single(f0 * f11 + f7)));
    return ctx.r3.u32;
})

// Gives the velocity that brings something from one point to another in a time, but not faster than allowed.
//   In:  r3 from; r4 to; r7 where to put it; f1 and f2 greatest speed straight ahead, and else; f3 how many seconds
//   Out: r3 = r7
// (name unconfirmed)
H3_REPLACE_STORES(82366700, vector_toward_point_clamped, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r7.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    // The game itself sometimes comes here with a number that isn't one (NaN). One of them comes out just as on
    // the console. With two of them, or with infinity, that isn't certain: let the original function handle it
    if (!(ppc::Abs(f3) >= 1e-4) || !(ppc::Abs(f3) <= 1e4) || !Bounded({ f1, f2, Real(from + 0), Real(from + 4), Real(from + 8),
                                                                  Real(to + 0), Real(to + 4), Real(to + 8) }))
        return std::nullopt;
    StoreOverlay memory(stores);
    double f12 = Real(memory, from + 0);
    // Way divided by time
    double f13 = Single(Real(kRealOne) / f3);
    // From the one place to the other: x, y and z
    for (uint32_t o = 0; o < 12; o += 4)
    {
        if (o != 0)
            f12 = Real(memory, from + o);
        memory.Store32(out + o, SingleBits(Single(Real(memory, to + o) - f12)));
    }
    // Divided by the time, that is a speed. The order of the steps is the original's
    double f0 = Real(memory, out + 0);
    double f11 = Real(memory, out + 4);
    f12 = Single(f0 * f13);
    double f10 = Real(memory, out + 8);
    f0 = Single(f11 * f13);
    memory.Store32(out + 0, SingleBits(f12));
    f13 = Single(f10 * f13);
    memory.Store32(out + 4, SingleBits(f0));
    memory.Store32(out + 8, SingleBits(f13));
    // How much do the two go the same way?
    f11 = Real(memory, to + 0);
    f10 = Real(memory, to + 4);
    double f9 = Real(memory, to + 8);
    double f8 = Single(f12 * f11);
    f10 = Single(f10 * f0 + f8);
    f10 = Single(f9 * f13 + f10);
    // The square of the cosine between the two, 0 to 1: that part of the way from one greatest speed to the other
    if (f10 > Real(kRealEpsilon))
    {
        // The dot product squared, divided by both lengths squared. That needs no square root
        double f7 = Single(f0 * f0);
        f8 = Real(memory, to + 8);
        f10 = Single(f10 * f10);
        f9 = Real(memory, to + 4);
        double f6 = Single(f1 - f2);
        // The speed's length squared
        f7 = Single(f13 * f13 + f7);
        f12 = Single(f12 * f12 + f7);
        // The dot product squared divided by it
        f12 = Single(f10 / f12);
        // The other direction's length squared, and divide by that as well
        f10 = Single(f8 * f8);
        f10 = Single(f9 * f9 + f10);
        f11 = Single(f11 * f11 + f10);
        f12 = Single(f12 / f11);
        // Mix the two greatest speeds by that
        f2 = Single(f12 * f6 + f2);
    }
    // Compare the squares: that saves a square root
    f12 = Single(f0 * f0);
    f11 = Real(memory, out + 0);
    f10 = Single(f2 * f2);
    f12 = Single(f13 * f13 + f12);
    f12 = Single(f11 * f11 + f12);
    if (!(f12 > f10))
        return out;
    // Too fast: make it shorter, in the same direction
    f12 = Single(std::sqrt(f12));
    f12 = Single(f2 / f12);
    memory.Store32(out + 4, SingleBits(Single(f0 * f12)));
    memory.Store32(out + 0, SingleBits(Single(f11 * f12)));
    memory.Store32(out + 8, SingleBits(Single(f13 * f12)));
    return out;
})

// Gives a point from a list in an animation's data, and how far it is from there to the next one.
//   In:  r3 {+0 data, +4 header, +10 how many}; r4 which; r5 where to put the point; r6 where to put how far
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822FCF70, keyframe_position_and_delta, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t track = ctx.r3.u32, position = ctx.r5.u32, delta = ctx.r6.u32;
    int32_t index = ctx.r4.s32;
    SaveGprLr(stores, ctx, 29);
    StoreOverlay memory(stores);
    // Without data both are 0
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(position + o, memory.Load32(kZeroVector + o));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(delta + o, memory.Load32(kZeroVector + o));
    uint32_t header = memory.Load32(track + 4);
    if (memory.Load16(header + 4) == 0)
        return track;
    // Where does the list begin? The parts of the data follow each other: add up how long those before it are
    uint32_t key = uint32_t(int32_t(int16_t(memory.Load16(header + 6)))) + uint32_t(int32_t(int16_t(memory.Load16(header + 2))));
    key += uint32_t(int32_t(int8_t(memory.Load8(header + 1))));
    key += memory.Load32(header + 12);
    key += uint32_t(int32_t(int8_t(memory.Load8(header + 0))));
    key += memory.Load32(track + 0);
    key += uint32_t(index) * 12;
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(position + o, memory.Load32(key + o));
    // The last one: there is no next
    if (!(int32_t(uint32_t(index) + 1) < int32_t(int16_t(memory.Load16(track + 10)))))
        return track;
    double values[6];
    for (int i = 0; i < 6; i++)
        values[i] = Real(memory, key + 4 * uint32_t(i));
    if (!Finite({ values[0], values[1], values[2], values[3], values[4], values[5] }))
        return std::nullopt;
    // Next minus this. The keys have 12 bytes each: x, y and z
    double f13 = Real(memory, key + 0);
    double f0 = Real(memory, key + 12);
    memory.Store32(delta + 0, SingleBits(Single(f0 - f13)));
    f13 = Real(memory, key + 4);
    f0 = Real(memory, key + 16);
    memory.Store32(delta + 4, SingleBits(Single(f0 - f13)));
    f0 = Real(memory, key + 20);
    f13 = Real(memory, key + 8);
    memory.Store32(delta + 8, SingleBits(Single(f0 - f13)));
    return track;
})
