// How an actor fights by how far away its target is, and a list of points that are used often.
//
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
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::SingleBits;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kRealSix = 0x820397E4;  // 6.0
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0

    // How many points the list can hold: +0 how many there are, +4 the points (20 bytes each: how often, where,
    // how large)
    constexpr int32_t kPointCapacity = 32;
}

// Where a flood creature looks that sneaks up to its enemy: at the enemy when that one is near, else where it goes.
//   In:  r3 actor {+1196 target, +1512 and +1516 where to look}; r4 the behavior's state {+48 it is near}
//   Out: r3 is what the original leaves there
// (name from the game's own list of behaviors: "stealth_stalk")
H3_REPLACE_INT(82572978, behavior_stealth_stalk_act, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r4.u32;
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    // Whom does it fight now? Without a target there is nothing to choose
    const uint32_t reference = Load32(actor + 1196);
    if (reference == 0xFFFFFFFF)
        return ctx.r3.u32;
    const uint8_t previous = Load8(state + 48);
    const uint32_t prop = TlsElement(ctx, tls::kPropReferences, reference, 60);
    // "Near" begins at 4, but only ends at 6: so it doesn't change all the time
    const double limit = Real(previous != 0 ? kRealSix : kRealFour);
    const double range = Real(prop + 52);
    Store8(state + 48, range < limit ? 1 : 0);
    // In which state is its unit?
    const uint32_t header = ObjectEntry(ctx, Load32(actor + 20));
    const uint32_t unit = Load32(header + 12);
    const int32_t offset = int16_t(Load16(unit + 358));
    auto pick = [&](uint32_t mode, uint16_t kind) {
        Store32(actor + 1516, mode);
        Store16(actor + 1512, kind);
    };
    // Its body is in another state than 7: look straight ahead
    if (Load32(uint32_t(offset) + unit) != 7)
    {
        pick(0, 3);
        return previous;
    }
    // Near: look at the target
    if (Load8(state + 48) != 0)
    {
        Store16(actor + 1512, 4);
        Store32(actor + 1516, 2);
        return previous;
    }
    const uint32_t again = Actor(ctx, ctx.r3.u32);
    // On its way somewhere: look where it goes
    if (Load8(again + 1836) != 0 && Load16(again + 1828) == 1)
        pick(0, 3);
    else
        pick(2, 2);
    return previous;
})

// Notes a point in a list of at most 32. If one is near enough, counts that one once more; else adds it.
//   In:  r3 list {+0 how many, +4 entries of 20 bytes: how often, point, radius}; r4 point; f1 radius
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(825059D8, weighted_point_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t table = ctx.r3.u32, point = ctx.r4.u32, sp = ctx.r1.u32;
    // The original leaves this on the stack too
    Store64(sp - 8, ctx.r31.u64);
    // The table begins with how many points it has
    const uint16_t countBits = Load16(table);
    const int32_t count = int16_t(countBits);
    double zero = Real(kZero), best = zero;
    int32_t chosen = -1;
    // A point nearer than its radius counts; the best of them is taken
    if (count > 0)
    {
        const double x = Real(point + 0), y = Real(point + 4), z = Real(point + 8);
        const double one = Real(kOne), ten = Real(kRealTen);
        // Go over all points (20 bytes each), and keep the best
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = table + 4 + uint32_t(i) * 20;
            // How far is it? By Pythagoras
            const double dy = Single(Real(entry + 8) - y);
            const double dx = Single(Real(entry + 4) - x);
            const double dz = Single(Real(entry + 12) - z);
            // (y, x, z: the original adds in this order, and that matters for the last digit)
            double sum = Single(dy * dy);
            sum = Single(dx * dx + sum);
            sum = Single(dz * dz + sum);
            const double distance = Single(std::sqrt(sum));
            double weight = zero;
            // Very near: that's it
            if (distance < one)
                weight = one;
            else
            {
                const double radius = Real(entry + 16);
                // Within its radius: the more often it was used and the nearer, the better
                if (distance < radius)
                {
                    // (The original goes through the stack to turn a whole number into a float; so do we)
                    const int64_t hits = int16_t(Load16(entry));
                    Store32(sp - 16, uint32_t(uint64_t(hits) >> 32));
                    Store32(sp - 12, uint32_t(hits));
                    const double ratio = Single(Single(double(hits)) / distance);
                    weight = Single(ratio * ten);
                    // Keep it between 0 and 1
                    if (weight > zero && !(weight < one))
                        weight = one;
                    else if (!(weight > zero))
                        weight = zero;
                }
            }
            // The best so far
            if (weight > best)
            {
                chosen = i;
                best = weight;
            }
        }
    }
    // Once more
    if (chosen != -1)
    {
        uint32_t entry = table + uint32_t(chosen) * 20;
        Store16(entry + 4, uint16_t(Load16(entry + 4) + 1));
        return table;
    }
    // The list is full
    if (countBits >= uint32_t(kPointCapacity))
        return table;
    // A new one: its radius is twice as large, but at most 3
    const double scaled = Single(ctx.f1.f64 * Real(kRealTwo));
    // One point more, at the end of the table (20 bytes each)
    Store16(table, uint16_t(count + 1));
    uint32_t entry = table + uint32_t(count) * 20;
    // It has been used once, and here is its place
    Store16(entry + 4, 1);
    Copy(entry + 8, point, 12);
    // And the radius
    const uint32_t bits = scaled > Real(kRealThree) ? FloatRegisterBits(Load32(kRealThree)) : SingleBits(scaled);
    Store32(entry + 20, bits);
    return table;
})
