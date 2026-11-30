// Animation graph lookups that answer through caller-provided outputs (a
// keyed entry searched through a graph and its inheritance list, a node
// map between two tags), decompiled as H3_REPLACE_STORES (docs/
// ROADMAP.md 6.3 milestone A; replace.h for the mechanism). Tags are read
// in guest memory the way the originals read them (RawTagAddress, no
// checks). Names are guesses ("name unconfirmed").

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

// animation_graph_find_keyed_entry(r3 out (2 u16), r4 graph tag address
// or 0, r5 key) -> entry r3; out = (NONE, NONE), then (graph level,
// index) of the first +80 block element (136 bytes) whose +0 word is key,
// searching the graph (level NONE) and then its +128 inheritance list (48
// bytes, +12 datum) in order, until a level's tag is missing (name
// unconfirmed).
H3_REPLACE_STORES(822FC740, animation_graph_find_keyed_entry, {
    uint32_t out = ctx.r3.u32, graph = ctx.r4.u32, key = ctx.r5.u32;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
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
        level++;
        if (level >= int32_t(objects::Load32(graph + 128)))
            break;
        uint32_t datum = objects::Load32(objects::Load32(graph + 132) + uint32_t(level) * 48 + 12);
        tag = datum != objects::kNone ? objects::RawTagAddress(datum) : 0;
    }
    return out;
})

// animation_build_node_map(r3 object state (+124 datum), r4 tag datum, r5
// out count, r6 out indices) -> 1 when every one of r4's +48 block
// elements (96 bytes, +0 name) has a match among the r3 tag's +20 block
// (32 bytes, +0 name); r5 = the count, r6[i] = the match or NONE (name
// unconfirmed).
H3_REPLACE_STORES(8228EBC8, animation_build_node_map, {
    uint32_t outCount = ctx.r5.u32, outMap = ctx.r6.u32;
    uint32_t from = objects::RawTagAddress(ctx.r4.u32);
    uint32_t to = objects::RawTagAddress(objects::Load32(ctx.r3.u32 + 124));
    uint32_t countWord = objects::Load32(from + 48);
    int32_t count = int32_t(countWord);
    if (count > 65536)
        return std::nullopt;
    if (run == Run::Check)
    {
        if (outCount >= 0x10000)
            stores.Watch(outCount, 4);
        if (count > 0 && outMap >= 0x10000)
            stores.Watch(outMap, uint32_t(count) * 4);
    }
    stores.Store32(outCount, countWord);
    uint32_t result = 1;
    for (int32_t i = 0; i < count; i++)
    {
        int32_t targets = int32_t(objects::Load32(to + 20));
        int32_t match = -1;
        if (targets > 0)
        {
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
        if (match == -1)
            result = 0;
    }
    return result;
})

PPC_EXTERN_FUNC(sub_822FC408);  // animation_graph_get_animation (native; reads r3 / r4 only)

namespace
{
    // lis -32253 = 0x82030000 - 20184 = 0x8202B128 (1.2); - 428 (30),
    // - 26652 (0.0001), - 28 (0.15); + 15296 = 0x82033BC0 (0.25). lis
    // -32254 = 0x82020000 + 8700 (1.0), + 800 more (0.0). Doubles: lis
    // -32250 = 0x82060000 - 30592 (1.2), - 30600 (0.25); lis -32256 =
    // 0x82000000 + 3208 (1.0), + 3232 (0.0).
    constexpr uint32_t kRealOneTwo = 0x8202B128;
    constexpr uint32_t kRealThirty = 0x8202AF7C;
    constexpr uint32_t kRealTenThousandth = 0x8202490C;
    constexpr uint32_t kRealFifteenHundredths = 0x8202B10C;
    constexpr uint32_t kRealQuarter = 0x82033BC0;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kDoubleOneTwo = 0x82058880;
    constexpr uint32_t kDoubleQuarter = 0x82058878;
    constexpr uint32_t kDoubleOne = 0x82000C88;
    constexpr uint32_t kDoubleZero = 0x82000CA0;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Double(uint32_t address)
    {
        uint64_t bits = (uint64_t(objects::Load32(address)) << 32) | objects::Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

// animation_get_blend_rate_and_weight(r3 graph tag address, r4 s16 from
// animation, r5 s16 to animation, r6 direction vector, r7 byte, r8 out
// weight, r9 out rate) -> what the last animation_graph_get_animation
// left in r3 (entry r3 when it isn't called). Out weight = 0, rate = 1;
// with both animations valid (+19 set) and the target's +128 x 30 above
// 0.0001 and the source's above that + 0.0001: the speed |v . source
// +116..+124| bounded by 0.15 x the target's (and by the target's, r7
// set, or 1.2 x the source's, r7 clear) sets rate = speed / target x
// frames ratio (s16 +16s) and weight 1 below the target; between the two,
// weight = 1 - (1 - ratio) (1 - t)^2... (see the body); above the source,
// rate = speed / source, weight 0. Rate clamped to 0.25..1.2, weight to
// 0..1. Also stores r4 / r5 in its parameter area (r1 + 28 / 36) (name
// unconfirmed).
H3_REPLACE_STORES(820E9830, animation_get_blend_rate_and_weight, {
    uint32_t graph = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32, vector = ctx.r6.u32;
    uint32_t outWeight = ctx.r8.u32, outRate = ctx.r9.u32;
    bool bounded = (ctx.r7.u32 & 0xFF) != 0;
    uint32_t parameters = ctx.r1.u32;
    if (run == Run::Check)
    {
        if (outWeight >= 0x10000)
            stores.Watch(outWeight, 4);
        if (outRate >= 0x10000)
            stores.Watch(outRate, 4);
    }
    stores.Store32(parameters + 28, from);
    stores.Store32(parameters + 36, to);
    double zero = Real(kRealZero), one = Real(kRealOne);
    stores.Store32(outWeight, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    stores.Store32(outRate, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    if (int16_t(uint16_t(from)) < 0 || int16_t(uint16_t(to)) < 0)
        return graph;
    uint32_t source = h3::native::Call(ctx, base, sub_822FC408, graph, from);
    uint32_t target = h3::native::Call(ctx, base, sub_822FC408, graph, to);
    if (objects::Load8(source + 19) == 0 || objects::Load8(target + 19) == 0)
        return target;
    double thirty = Real(kRealThirty);
    double targetSpeed = Single(Real(target + 128) * thirty);
    double sourceSpeed = Single(Real(source + 128) * thirty);
    double epsilon = Real(kRealTenThousandth);
    if (!(targetSpeed > epsilon))
        return target;
    if (!(sourceSpeed > Single(targetSpeed + epsilon)))
        return target;
    double dot = Single(Real(source + 120) * Real(vector + 4));
    dot = Single(Real(source + 124) * Real(vector + 8) + dot);
    dot = Single(Real(vector) * Real(source + 116) + dot);
    double speed = std::fabs(dot);
    double fifteen = Real(kRealFifteenHundredths), oneTwo = Real(kRealOneTwo);
    if (bounded)
    {
        double low = Single(targetSpeed * fifteen);
        double high = speed > low ? speed : low;
        if (!(high < targetSpeed))
            speed = targetSpeed;
        else if (!(speed > low))
            speed = low;
    }
    else
    {
        double low = Single(targetSpeed * fifteen);
        double high = speed > low ? speed : low;
        double cap = Single(sourceSpeed * oneTwo);
        if (!(high < cap))
            speed = cap;
        else if (!(speed > low))
            speed = low;
    }
    double ratio = Single(Single(double(objects::LoadS16(source + 16))) / Single(double(objects::LoadS16(target + 16))));
    double rate, weight;
    if (!(speed > targetSpeed))
    {
        rate = Single(Single(speed / targetSpeed) * ratio);
        weight = one;
    }
    else if (speed > sourceSpeed)
    {
        weight = zero;
        rate = Single(speed / sourceSpeed);
    }
    else
    {
        double t = Single(Single(speed - targetSpeed) / Single(sourceSpeed - targetSpeed));
        double rest = Single(one - t);
        weight = Single(rest * rest);
        rate = Single(-(Single(one - ratio) * weight - one));
    }
    if (!(rate > Real(kRealQuarter)))
        rate = Double(kDoubleQuarter);
    else if (!(rate < oneTwo))
        rate = Double(kDoubleOneTwo);
    rate = Single(rate);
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
