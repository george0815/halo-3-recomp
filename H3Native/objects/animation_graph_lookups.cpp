// Looking things up in an animation graph: the file with all animations of a character or weapon. A graph can build on
// others; what it doesn't have itself is searched there.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;
}

// Finds something by its name in a graph, or in those it builds on.
//   In:  r3 where to put {which graph, NONE = this one; number}; r4 graph; r5 name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822FC740, animation_graph_find_keyed_entry, {
    uint32_t out = ctx.r3.u32, graph = ctx.r4.u32, key = ctx.r5.u32;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    // Unless it is found
    stores.Store16(out, 0xFFFF);
    stores.Store16(out + 2, 0xFFFF);
    if (graph == 0)
        return out;
    uint16_t found = 0xFFFF;
    int32_t level = -1;
    uint32_t tag = graph;
    while (tag != 0)
    {
        if (found < 0x8000)
            break;
        // Is it in this one?
        int32_t count = int32_t(objects::Load32(tag + 80));
        for (int32_t i = 0; i < count; i++)
        {
            if (objects::Load32(objects::Load32(tag + 84) + uint32_t(i) * 136) == key)
            {
                stores.Store16(out, uint16_t(level));
                stores.Store16(out + 2, uint16_t(i));
                found = uint16_t(i);
                break;
            }
        }
        if (found < 0x8000)
            break;
        // No: on to the next graph it builds on
        level++;
        if (level >= int32_t(objects::Load32(graph + 128)))
            break;
        uint32_t datum = objects::Load32(objects::Load32(graph + 132) + uint32_t(level) * 48 + 12);
        tag = datum != objects::kNone ? objects::RawTagAddress(datum) : 0;
    }
    return out;
})

// Finds for each node (bone) of one skeleton the one with the same name in another, so that an animation can be used
// for both.
//   In:  r3 {+124 the other}; r4 the one; r5 where to put how many; r6 where to put the list (NONE: there is none)
//   Out: r3 = 1 when all are found, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8228EBC8, animation_build_node_map, {
    uint32_t outCount = ctx.r5.u32, outMap = ctx.r6.u32;
    uint32_t from = objects::RawTagAddress(ctx.r4.u32);
    uint32_t to = objects::RawTagAddress(objects::Load32(ctx.r3.u32 + 124));
    uint32_t countWord = objects::Load32(from + 48);
    int32_t count = int32_t(countWord);
    // Can't be right: let the original function handle it
    if (count > 65536)
        return std::nullopt;
    // While checking, note what is going to be written, so that the original's stores can be compared
    if (run == Run::Check)
    {
        if (outCount >= 0x10000)
            stores.Watch(outCount, 4);
        if (count > 0 && outMap >= 0x10000)
            stores.Watch(outMap, uint32_t(count) * 4);
    }
    stores.Store32(outCount, countWord);
    uint32_t result = 1;
    // For each entry of the one graph look for the same one in the other
    for (int32_t i = 0; i < count; i++)
    {
        int32_t targets = int32_t(objects::Load32(to + 20));
        int32_t match = -1;
        if (targets > 0)
        {
            // Look for the same name
            uint32_t name = objects::Load32(objects::Load32(from + 52) + uint32_t(i) * 96);
            uint32_t element = objects::Load32(to + 24);
            for (int32_t j = 0; j < targets; j++, element += 32)
                if (objects::Load32(element) == name)
                {
                    match = j;
                    break;
                }
        }
        stores.Store32(outMap + uint32_t(i) * 4, uint32_t(match));
        // Not there: note that one is missing
        if (match == -1)
            result = 0;
    }
    return result;
})

PPC_EXTERN_FUNC(sub_822FC408);  // animation_graph_get_animation

namespace
{
    constexpr uint32_t kRealOneTwo = 0x8202B128;  // 1.2
    constexpr uint32_t kRealThirty = 0x8202AF7C;  // 30.0
    constexpr uint32_t kRealTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealFifteenHundredths = 0x8202B10C;  // 0.15
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kDoubleOneTwo = 0x82058880;  // 1.2 (64 bits)
    constexpr uint32_t kDoubleQuarter = 0x82058878;  // 0.25 (64 bits)
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    constexpr uint32_t kDoubleZero = 0x82000CA0;  // 0 (64 bits)

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Double(uint32_t address)
    {
        // A number with 8 bytes
        uint64_t bits = (uint64_t(objects::Load32(address)) << 32) | objects::Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

// For somebody who walks or runs: works out how fast the animation has to play so that the feet don't slide, and how
// much of the slower and the faster one is mixed.
//   In:  r3 graph; r4 number of the faster one, r5 of the slower one; r6 velocity; r7 1 no faster than the slower
//        one; r8 where to put how much of the slower one, 0 to 1; r9 where to put how fast to play it, 1 = as it was
//        made
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820E9830, animation_get_blend_rate_and_weight, {
    uint32_t graph = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32, vector = ctx.r6.u32;
    uint32_t outWeight = ctx.r8.u32, outRate = ctx.r9.u32;
    bool bounded = (ctx.r7.u32 & 0xFF) != 0;
    uint32_t parameters = ctx.r1.u32;
    // In check mode: remember what is in the two results now, to compare later
    if (run == Run::Check)
    {
        if (outWeight >= 0x10000)
            stores.Watch(outWeight, 4);
        if (outRate >= 0x10000)
            stores.Watch(outRate, 4);
    }
    // The original leaves these on the stack; so do we
    stores.Store32(parameters + 28, from);
    stores.Store32(parameters + 36, to);
    double zero = Real(kRealZero), one = Real(kRealOne);
    stores.Store32(outWeight, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    stores.Store32(outRate, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    // Both are needed
    if (int16_t(uint16_t(from)) < 0 || int16_t(uint16_t(to)) < 0)
        return graph;
    uint32_t source = h3::native::Call(ctx, base, sub_822FC408, graph, from);
    uint32_t target = h3::native::Call(ctx, base, sub_822FC408, graph, to);
    if (objects::Load8(source + 19) == 0 || objects::Load8(target + 19) == 0)
        return target;
    // How fast does each one go? In units per second: 30 frames a second
    double thirty = Real(kRealThirty);
    double targetSpeed = Single(Real(target + 128) * thirty);
    double sourceSpeed = Single(Real(source + 128) * thirty);
    double epsilon = Real(kRealTenThousandth);
    if (!(targetSpeed > epsilon))
        return target;
    // The one has to be faster than the other, or there is nothing to mix
    if (!(sourceSpeed > Single(targetSpeed + epsilon)))
        return target;
    // How fast does the object move in the direction of the animation?
    double dot = Single(Real(source + 120) * Real(vector + 4));
    dot = Single(Real(source + 124) * Real(vector + 8) + dot);
    dot = Single(Real(vector) * Real(source + 116) + dot);
    double speed = std::fabs(dot);
    double fifteen = Real(kRealFifteenHundredths), oneTwo = Real(kRealOneTwo);
    // Not slower than 0.15 of the slower one, and not faster than allowed
    if (bounded)
    {
        // Keep it between the two: the lowest is 0.15 of the slower one, the highest the slower one itself
        double low = Single(targetSpeed * fifteen);
        double high = speed > low ? speed : low;
        if (!(high < targetSpeed))
            speed = targetSpeed;
        else if (!(speed > low))
            speed = low;
    }
    else
    {
        // The same, but here the highest is 1.2 times the faster one
        double low = Single(targetSpeed * fifteen);
        double high = speed > low ? speed : low;
        double cap = Single(sourceSpeed * oneTwo);
        if (!(high < cap))
            speed = cap;
        else if (!(speed > low))
            speed = low;
    }
    // The two can have different lengths
    double ratio = Single(Single(double(objects::LoadS16(source + 16))) / Single(double(objects::LoadS16(target + 16))));
    double rate, weight;
    // Slower than the slow one: only that, played slower
    if (!(speed > targetSpeed))
    {
        rate = Single(Single(speed / targetSpeed) * ratio);
        weight = one;
    }
    else if (speed > sourceSpeed)
    {
        // Faster than the fast one: only that, played faster
        weight = zero;
        rate = Single(speed / sourceSpeed);
    }
    else
    {
        // In between: mix them
        double t = Single(Single(speed - targetSpeed) / Single(sourceSpeed - targetSpeed));
        double rest = Single(one - t);
        weight = Single(rest * rest);
        rate = Single(-(Single(one - ratio) * weight - one));
    }
    // Play it at 0.25 to 1.2 of its speed
    if (!(rate > Real(kRealQuarter)))
        rate = Double(kDoubleQuarter);
    else if (!(rate < oneTwo))
        rate = Double(kDoubleOneTwo);
    rate = Single(rate);
    // Keep it between 0 and 1
    if (!(weight > zero))
        weight = Double(kDoubleZero);
    else if (!(weight < one))
        weight = Double(kDoubleOne);
    weight = Single(weight);
    stores.Store32(outRate, objects::SingleBits(rate));
    stores.Store32(outWeight, objects::SingleBits(weight));
    return target;
})

#endif
