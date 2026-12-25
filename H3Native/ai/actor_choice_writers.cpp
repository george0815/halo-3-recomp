// How an actor fights by how far away its target is, and a list of points that are used often.
//
// These versions keep what they want to change in "stores", and it is written at the end.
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
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kActors = 92;      // TLS 92: 2700-byte actors
    constexpr uint32_t kPropReferences = 104;  // TLS 104: 60-byte prop references
    constexpr uint32_t kObjects = 168;    // TLS 168: 16-byte headers, the object at +12
    constexpr uint32_t kActorBytes = 2700;

    constexpr uint32_t kRealSix = 0x820397E4;  // 6.0
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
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
H3_REPLACE_STORES(82572978, behavior_stealth_stalk_act, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t state = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, kActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    // Whom does it fight now? Without a target there is nothing to choose
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == 0xFFFFFFFF)
        return ctx.r3.u32;
    uint8_t previous = memory.Load8(state + 48);
    uint32_t prop = memory.Load32(objects::TlsSlot(ctx, kPropReferences) + kDataOffset) + (reference & 0xFFFF) * 60;
    // "Near" begins at 4, but only ends at 6: so it doesn't change all the time
    double limit = double(memory.LoadFloat(previous != 0 ? kRealSix : kRealFour));
    double range = double(memory.LoadFloat(prop + 52));
    memory.Store8(state + 48, range < limit ? 1 : 0);
    // In which state is its unit?
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, kObjects) + kDataOffset) + ((memory.Load32(actor + 20) << 4) & 0x000FFFF0);
    uint32_t unit = memory.Load32(header + 12);
    int32_t offset = int16_t(memory.Load16(unit + 358));
    auto pick = [&](uint32_t mode, uint16_t kind) {
        memory.Store32(actor + 1516, mode);
        memory.Store16(actor + 1512, kind);
    };
    // Its body is in another state than 7: look straight ahead
    if (memory.Load32(uint32_t(offset) + unit) != 7)
    {
        pick(0, 3);
        return previous;
    }
    // Near: look at the target
    if (memory.Load8(state + 48) != 0)
    {
        memory.Store16(actor + 1512, 4);
        memory.Store32(actor + 1516, 2);
        return previous;
    }
    uint32_t again = memory.Load32(objects::TlsSlot(ctx, kActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    // On its way somewhere: look where it goes
    if (memory.Load8(again + 1836) != 0 && memory.Load16(again + 1828) == 1)
        pick(0, 3);
    else
        pick(2, 2);
    return previous;
})

// Notes a point in a list of at most 32. If one is near enough, counts that one once more; else adds it.
//   In:  r3 list {+0 how many, +4 entries of 20 bytes: how often, point, radius}; r4 point; f1 radius
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(825059D8, weighted_point_add, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t table = ctx.r3.u32, point = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 4, uint32_t(ctx.r31.u64));
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    // The table begins with how many points it has
    uint16_t countBits = memory.Load16(table);
    int32_t count = int16_t(countBits);
    if (count > kPointCapacity)
        return std::nullopt;
    double zero = real(kRealZero), best = zero;
    int32_t chosen = -1;
    // A point nearer than its radius counts; the best of them is taken
    if (count > 0)
    {
        double x = real(point + 0), y = real(point + 4), z = real(point + 8);
        double one = real(kRealOne), ten = real(kRealTen);
        if (std::isnan(x) || std::isnan(y) || std::isnan(z))
            return std::nullopt;
        // Go over all points (20 bytes each), and keep the best
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = table + 4 + uint32_t(i) * 20;
            // How far is it? By Pythagoras
            double dy = Single(real(entry + 8) - y);
            double dx = Single(real(entry + 4) - x);
            double dz = Single(real(entry + 12) - z);
            // (y, x, z: the original adds in this order, and that matters for the last digit)
            double sum = Single(dy * dy);
            sum = Single(dx * dx + sum);
            sum = Single(dz * dz + sum);
            double distance = Single(std::sqrt(sum));
            if (std::isnan(dx) || std::isnan(dy) || std::isnan(dz) || std::isnan(distance))
                return std::nullopt;
            double weight = zero;
            // Very near: that's it
            if (distance < one)
                weight = one;
            else
            {
                double radius = real(entry + 16);
                if (std::isnan(radius))
                    return std::nullopt;
                // Within its radius: the more often it was used and the nearer, the better
                if (distance < radius)
                {
                    // (The original goes through the stack to turn a whole number into a float; so do we)
                    int64_t hits = int16_t(memory.Load16(entry));
                    memory.Store32(sp - 16, uint32_t(uint64_t(hits) >> 32));
                    memory.Store32(sp - 12, uint32_t(hits));
                    double ratio = Single(Single(double(hits)) / distance);
                    weight = Single(ratio * ten);
                    if (std::isnan(ratio) || std::isnan(weight))
                        return std::nullopt;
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
        memory.Store16(entry + 4, uint16_t(memory.Load16(entry + 4) + 1));
        return table;
    }
    // The list is full
    if (countBits >= uint32_t(kPointCapacity))
        return table;
    // A new one: its radius is twice as large, but at most 3
    double scaled = Single(ctx.f1.f64 * real(kRealTwo));
    if (std::isnan(scaled))
        return std::nullopt;
    // One point more, at the end of the table (20 bytes each)
    memory.Store16(table, uint16_t(count + 1));
    uint32_t entry = table + uint32_t(count) * 20;
    // It has been used once, and here is its place
    memory.Store16(entry + 4, 1);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(entry + 8 + o, memory.Load32(point + o));
    // And the radius
    uint32_t bits = scaled > real(kRealThree) ? FloatRegisterBits(memory.Load32(kRealThree)) : SingleBits(scaled);
    memory.Store32(entry + 20, bits);
    return table;
})
