// Two directions at right angles to each other, and the way from one point to another.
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
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kDefaultDirection = 0x8203AAE4;  // (0, 0, 1): up

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // Makes a direction 1 long, and returns how long it was. If it is nearly 0, it stays as it is, and the result is
    // 0. (The code of vector3d_normalize.) No value when a number isn't one (NaN)
    std::optional<double> Normalize3(StoreOverlay& memory, uint32_t v)
    {
        double y = Real(memory, v + 4), x = Real(memory, v + 0), z = Real(memory, v + 8);
        // By Pythagoras
        double squared = Single(y * y);
        squared = Single(x * x + squared);
        squared = Single(z * z + squared);
        double length = Single(std::sqrt(squared));
        // As good as 0 long: it has no direction
        if (std::fabs(length) < Real(kRealEpsilon))
            return Real(kRealZero);
        // Divide by the length: now it is 1 long
        double inverse = Single(Real(kRealOne) / length);
        double out[3] = { Single(x * inverse), Single(y * inverse), Single(z * inverse) };
        for (double value : out)
            if (std::isnan(value))
                return std::nullopt;
        if (std::isnan(length))
            return std::nullopt;
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(v + 4 * i, SingleBits(out[i]));
        return length;
    }
}

// Turns one direction so that it is at right angles to another. An object's "up" must always be at right angles to
// its
// "forward", and rounding makes that a bit wrong in time.
//   In:  r3 forward; r4 up, is changed
//   Out: f1 = how long it was before it was made 1 long (0 when both were the same direction)
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(823348F0, vector3d_orthonormalize_against, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, sp = ctx.r1.u32;
    // What the original function leaves on the stack
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store64(sp - 24, ctx.r30.u64);
    stores.Store64(sp - 16, ctx.r31.u64);
    stores.Store64(sp - 32, ctx.f31.u64);
    stores.Store32(sp - 128, sp);
    uint32_t c = sp - 128 + 80;
    StoreOverlay memory(stores);
    // The cross product gives the axis: at right angles to both
    double ay = Real(memory, a + 4), bz = Real(memory, b + 8), bx = Real(memory, b + 0);
    double f9 = Single(bz * ay);
    double az = Real(memory, a + 8), by = Real(memory, b + 4);
    double f8 = Single(bx * az);
    double ax = Real(memory, a + 0);
    double f7 = Single(ax * by);
    memory.Store32(c + 0, SingleBits(Single(by * az - f9)));
    memory.Store32(c + 4, SingleBits(Single(ax * bz - f8)));
    memory.Store32(c + 8, SingleBits(Single(bx * ay - f7)));
    // Make it 1 long
    if (!Normalize3(memory, c))
        return std::nullopt;
    // And another one with that axis gives the new "up"
    double f0 = Real(memory, a + 4), f13 = Real(memory, a + 8);
    double cx = Real(memory, c + 0), cz = Real(memory, c + 8);
    f8 = Single(f0 * cx);
    double cy = Real(memory, c + 4);
    f9 = Single(ax * cz);
    f7 = Single(f13 * cy);
    memory.Store32(b + 8, SingleBits(Single(ax * cy - f8)));
    memory.Store32(b + 4, SingleBits(Single(f13 * cx - f9)));
    memory.Store32(b + 0, SingleBits(Single(f0 * cz - f7)));
    // Make it 1 long too; its length before that is the result
    std::optional<double> length = Normalize3(memory, b);
    if (!length)
        return std::nullopt;
    return float(*length);
})

// Gives the direction from one point to another, and how far it is.
//   In:  r4 from; r5 to; r6 where to put the direction; r7, r8 and r9 where to put f1, how far compared with f1, and
//        how far, or 0; f1 a distance to compare with
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(820C0B78, points_get_direction_and_distance, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t from = ctx.r4.u32, to = ctx.r5.u32, sp = ctx.r1.u32;
    uint32_t direction = ctx.r6.u32, distanceOut = ctx.r7.u32, ratioOut = ctx.r8.u32, lengthOut = ctx.r9.u32;
    double distance = ctx.f1.f64;
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 28);
    stores.Store64(sp - 48, ctx.f31.u64);
    stores.Store32(sp - 144, sp);
    uint32_t d = sp - 144 + 80;
    StoreOverlay memory(stores);
    // The way from the one point to the other: x, y and z
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(d + o, SingleBits(Single(Real(memory, to + o) - Real(memory, from + o))));
    // Make it 1 long, and keep how long it was
    std::optional<double> normalized = Normalize3(memory, d);
    if (!normalized)
        return std::nullopt;
    double length = *normalized;
    double f0 = Real(kRealZero);
    // Both points are the same: straight up
    uint32_t words = length != f0 ? d : kDefaultDirection;
    uint32_t w0 = memory.Load32(words + 0), w1 = memory.Load32(words + 4), w2 = memory.Load32(words + 8);
    // Never divide by 0
    if (distance > Real(kRealEpsilon))
        f0 = Single(length / distance);
    // Hand out the direction, and each of the others only when the caller wants it
    memory.Store32(direction + 0, w0);
    memory.Store32(direction + 4, w1);
    memory.Store32(direction + 8, w2);
    if (lengthOut != 0)
        memory.Store32(lengthOut, SingleBits(length));
    if (distanceOut != 0)
        memory.Store32(distanceOut, SingleBits(distance));
    if (ratioOut != 0)
        memory.Store32(ratioOut, SingleBits(f0));
    return 1;
})
