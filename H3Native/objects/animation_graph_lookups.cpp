// Looking things up in an animation graph: the file with all animations of a character or weapon. A graph can build on
// others; what it doesn't have itself is searched there.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::RawTagAddress;
    using objects::Single;
    namespace ppc = cseries::ppc;
}

// Finds something by its name in a graph, or in those it builds on.
//   In:  r3 where to put {which graph, NONE = this one; number}; r4 graph; r5 name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822FC740, animation_graph_find_keyed_entry, {
    const uint32_t out = ctx.r3.u32, graph = ctx.r4.u32, key = ctx.r5.u32;
    // Unless it is found
    Store16(out, 0xFFFF);
    Store16(out + 2, 0xFFFF);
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
        const int32_t count = int32_t(Load32(tag + 80));
        for (int32_t i = 0; i < count; i++)
        {
            if (Load32(Load32(tag + 84) + uint32_t(i) * 136) == key)
            {
                Store16(out, uint16_t(level));
                Store16(out + 2, uint16_t(i));
                found = uint16_t(i);
                break;
            }
        }
        if (found < 0x8000)
            break;
        // No: on to the next graph it builds on
        level++;
        if (level >= int32_t(Load32(graph + 128)))
            break;
        const uint32_t datum = Load32(Load32(graph + 132) + uint32_t(level) * 48 + 12);
        tag = datum != kNone ? RawTagAddress(datum) : 0;
    }
    return out;
})

// Finds for each node (bone) of one skeleton the one with the same name in another, so that an animation can be used for both.
//   In:  r3 {+124 the other}; r4 the one; r5 where to put how many; r6 where to put the list (NONE: there is none)
//   Out: r3 = 1 when all are found, else 0
// (name unconfirmed)
H3_REPLACE_INT(8228EBC8, animation_build_node_map, {
    const uint32_t state = ctx.r3.u32, graph = ctx.r4.u32, countAt = ctx.r5.u32, list = ctx.r6.u32;
    const uint32_t from = RawTagAddress(graph), to = RawTagAddress(Load32(state + 124));
    Store32(countAt, Load32(from + 48));
    uint32_t hasAll = 1;
    // The nodes of the one have 96 bytes each, those of the other 32
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(from + 48)); i++)
    {
        const uint32_t name = Load32(Load32(from + 52) + i * 96), howMany = Load32(to + 20);
        // Look for the same name
        uint32_t match = 0;
        while (int32_t(match) < int32_t(howMany) && Load32(Load32(to + 24) + match * 32) != name)
            match++;
        if (int32_t(match) >= int32_t(howMany))
        {
            // Not there: note that one is missing
            match = kNone;
            hasAll = 0;
        }
        Store32(list + i * 4, match);
    }
    return hasAll;
})

H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);

namespace
{
    constexpr uint32_t kRealOneTwo = 0x8202B128;  // 1.2
    constexpr uint32_t kRealThirty = 0x8202AF7C;  // 30.0
    constexpr uint32_t kRealFifteenHundredths = 0x8202B10C;  // 0.15
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kDoubleOneTwo = 0x82058880;  // 1.2 (64 bits)
    constexpr uint32_t kDoubleQuarter = 0x82058878;  // 0.25 (64 bits)
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    constexpr uint32_t kDoubleZero = 0x82000CA0;  // 0 (64 bits)

    double Double(uint32_t address)
    {
        // A number with 8 bytes
        uint64_t bits = (uint64_t(Load32(address)) << 32) | Load32(address + 4);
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
H3_REPLACE_INT(820E9830, animation_get_blend_rate_and_weight, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t graph = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32, vector = ctx.r6.u32;
    const uint32_t outWeight = ctx.r8.u32, outRate = ctx.r9.u32;
    const bool bounded = (ctx.r7.u32 & 0xFF) != 0;
    const uint32_t parameters = ctx.r1.u32;
    // The original leaves these on the stack; so do we
    Store32(parameters + 28, from);
    Store32(parameters + 36, to);
    const double zero = Real(kZero), one = Real(kOne);
    StoreFloat(outWeight, Real(kZero));
    StoreFloat(outRate, Real(kOne));
    // Both are needed
    if (int16_t(uint16_t(from)) < 0 || int16_t(uint16_t(to)) < 0)
        return graph;
    const uint32_t source = Call(ctx, base, animation_graph_get_animation, graph, from);
    const uint32_t target = Call(ctx, base, animation_graph_get_animation, graph, to);
    if (Load8(source + 19) == 0 || Load8(target + 19) == 0)
        return target;
    // How fast does each one go? In units per second: 30 frames a second
    const double thirty = Real(kRealThirty);
    const double targetSpeed = Single(Real(target + 128) * thirty);
    const double sourceSpeed = Single(Real(source + 128) * thirty);
    const double epsilon = Real(kAlmostNothing);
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
    const double fifteen = Real(kRealFifteenHundredths), oneTwo = Real(kRealOneTwo);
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
        const double cap = Single(sourceSpeed * oneTwo);
        if (!(high < cap))
            speed = cap;
        else if (!(speed > low))
            speed = low;
    }
    // The two can have different lengths
    const double ratio = Single(Single(double(LoadS16(source + 16))) / Single(double(LoadS16(target + 16))));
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
        const double t = Single(Single(speed - targetSpeed) / Single(sourceSpeed - targetSpeed));
        const double rest = Single(one - t);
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
    StoreFloat(outRate, rate);
    StoreFloat(outWeight, weight);
    return target;
})

#endif
