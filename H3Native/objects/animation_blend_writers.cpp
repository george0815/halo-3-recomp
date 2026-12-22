// Mixing animations: an object can play one animation and mix one or two others into it, for example walking forward and
// to the left at the same time.
//
// How strongly each counts is its "weight": a whole number, 8192 is all of it. The main animation gets what the others
// leave. An animation is named by a handle: the upper half says from which file (its own, or one that it inherits from),
// the lower half the number in it. A lower half of 0x8000 or more means "none".
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/animation_state_calls.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;

    constexpr uint32_t kBlendBaseId = 8;
    constexpr uint32_t kBlendFirstId = 32;
    constexpr uint32_t kBlendSecondId = 36;
    constexpr uint32_t kBlendFirstWeight = 40;
    constexpr uint32_t kBlendSecondWeight = 42;
    constexpr int32_t kFullWeight = 8192;

    // A longer list can't be right (it may go round in a circle): then the original function handles it
    constexpr uint32_t kMaxChain = 4096;

    int32_t S16(uint32_t value) { return int16_t(uint16_t(value)); }
}

// Finds an animation by its handle.
//   In:  r3 graph (all animations of a kind of object); r4 handle; r5 where to put the graph it is in, or 0; r6 where
//        to put the animation, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820E0028, animation_graph_find_animation, {
    constexpr uint32_t kInheritanceCount = 128;
    constexpr uint32_t kInheritanceList = 132;
    constexpr uint32_t kInheritanceBytes = 48;
    constexpr uint32_t kInheritanceGraph = 12;
    constexpr uint32_t kAnimations = 84;
    constexpr uint32_t kAnimationBytes = 136;
    uint32_t graphAddress = ctx.r3.u32, id = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    stores.Store32(ctx.r1.u32 + 28, id);  // The original leaves it on the stack; so do we
    int32_t animation = S16(id);           // the lower half of the id: which animation
    uint32_t graph = 0, found = 0;
    if (animation >= 0)
    {
        int32_t inheritance = S16(id >> 16);  // the upper half: which graph it is from
        // Its own
        if (inheritance == -1)
            graph = graphAddress;
        // From another graph: the list says which one
        else if (inheritance < int32_t(Load32(graphAddress + kInheritanceCount)))
        {
            uint32_t entry = Load32(graphAddress + kInheritanceList) + uint32_t(inheritance) * kInheritanceBytes;
            uint32_t datum = Load32(entry + kInheritanceGraph);
            if (datum != kNone)
                graph = objects::RawTagAddress(datum);
        }
        // 136 bytes for each animation
        if (graph != 0)
            found = Load32(graph + kAnimations) + uint32_t(animation) * kAnimationBytes;
    }
    if (ctx.r5.u32 != 0)
        stores.Store32(ctx.r5.u32, graph);
    if (ctx.r6.u32 != 0)
        stores.Store32(ctx.r6.u32, found);
    return ctx.r3.u32;
})

// Gives which of the mixed animations counts most.
//   In:  r3 where to put the handle; r4 mix
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820E00E8, animation_blend_get_dominant_id, {
    uint32_t out = ctx.r3.u32, blend = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t firstIndex = memory.Load16(blend + kBlendFirstId + 2);  // read now: the stores below may change it
    uint16_t baseLow = memory.Load16(blend + kBlendBaseId + 2);
    uint16_t baseHigh = memory.Load16(blend + kBlendBaseId);
    // Begin with the main one; it has all of the weight
    memory.Store16(out + 2, baseLow);
    memory.Store16(out, baseHigh);
    int32_t baseWeight = kFullWeight;
    uint32_t chosen = 0;  // r11: the chosen weight (u16)
    // The first one that is mixed in: take it, and leave the rest to the main one
    if (firstIndex < 0x8000 && S16(memory.Load16(blend + kBlendFirstWeight)) > 0)
    {
        chosen = memory.Load16(blend + kBlendFirstWeight);
        baseWeight = S16(uint32_t(kFullWeight - S16(chosen)));
        uint16_t high = memory.Load16(blend + kBlendFirstId);
        uint16_t low = memory.Load16(blend + kBlendFirstId + 2);
        memory.Store16(out, high);
        memory.Store16(out + 2, low);
    }
    // The second one, if it counts more than the first
    if (memory.Load16(blend + kBlendSecondId + 2) < 0x8000 &&
        S16(memory.Load16(blend + kBlendSecondWeight)) > S16(chosen))
    {
        chosen = memory.Load16(blend + kBlendSecondWeight);
        baseWeight = S16(uint32_t(baseWeight) - chosen);
        uint16_t high = memory.Load16(blend + kBlendSecondId);
        uint16_t low = memory.Load16(blend + kBlendSecondId + 2);
        memory.Store16(out, high);
        memory.Store16(out + 2, low);
    }
    // What is left for the main one is more than that: so it is the main one after all
    if (S16(uint32_t(baseWeight)) > S16(chosen))
    {
        uint16_t high = memory.Load16(blend + kBlendBaseId);
        uint16_t low = memory.Load16(blend + kBlendBaseId + 2);
        memory.Store16(out, high);
        memory.Store16(out + 2, low);
    }
    return ctx.r3.u32;
})

// Gives how strongly the main animation counts: 8192 less what the others take.
//   In:  r3 where to put it; r4 mix
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820E2418, animation_blend_get_base_weight, {
    uint32_t out = ctx.r3.u32, blend = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t firstIndex = memory.Load16(blend + kBlendFirstId + 2);  // read now: the store below may change it
    memory.Store16(out, uint16_t(kFullWeight));
    // Less the first one
    if (firstIndex < 0x8000)
    {
        int32_t weight = S16(memory.Load16(blend + kBlendFirstWeight));
        if (weight > 0)
            memory.Store16(out, uint16_t(kFullWeight - weight));
    }
    // Less the second one
    if (memory.Load16(blend + kBlendSecondId + 2) >= 0x8000)
        return ctx.r3.u32;
    uint32_t second = memory.Load16(blend + kBlendSecondWeight);
    if (S16(second) <= 0)
        return ctx.r3.u32;
    memory.Store16(out, uint16_t(memory.Load16(out) - second));
    return ctx.r3.u32;
})

// Keeps the weights of a mix from being more than 8192 together.
//   In:  r3 mix
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820EDC40, animation_blend_clamp_weights, {
    uint32_t blend = ctx.r3.u32;
    uint32_t spill = ctx.r1.u32 - 16;
    StoreOverlay memory(stores);
    // The original leaves its numbers on the stack; so do we
    memory.Store16(spill, uint16_t(kFullWeight));
    int32_t remaining = kFullWeight;  // r11
    // The first may have all
    if (memory.Load16(blend + kBlendFirstId + 2) < 0x8000)
    {
        uint32_t at = blend + kBlendFirstWeight;
        uint16_t weight = S16(memory.Load16(at)) > kFullWeight ? memory.Load16(spill) : memory.Load16(at);
        memory.Store16(at, weight);
        remaining = S16(uint32_t(kFullWeight - S16(weight)));
        memory.Store16(spill, uint16_t(remaining));
    }
    if (memory.Load16(blend + kBlendSecondId + 2) >= 0x8000)
        return ctx.r3.u32;
    // The second what the first leaves
    uint32_t at = blend + kBlendSecondWeight;
    uint16_t weight = S16(memory.Load16(at)) > S16(uint32_t(remaining)) ? memory.Load16(spill) : memory.Load16(at);
    memory.Store16(at, weight);
    return ctx.r3.u32;
})

// Gives how strongly one of an object's animation channels counts in the end. A channel can be part of another one,
// and then only counts as much as that one lets it.
//   In:  r3 where to put it; r4 the object's animations; r5 channel; r6 2 the rest instead (8192 less it)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820C0CC8, animation_manager_get_channel_weight, {
    constexpr uint32_t kManagerKind = 116;
    constexpr uint32_t kManagerKinds = 0x8279D458;  // the three kinds of animation states, 300 bytes for each: +52 where in the data
    constexpr uint32_t kManagerKindBytes = 300;
    constexpr uint32_t kKindRecordOffset = 20;
    constexpr uint32_t kRecordStride = 0x8273DDF4;  // which place each kind of state uses
    constexpr uint32_t kRecords = 176;
    constexpr uint32_t kRecordParentMode = 10;
    constexpr uint32_t kRecordParent = 11;
    uint32_t out = ctx.r3.u32, manager = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    stores.Store64(ctx.r1.u32 - 16, ctx.r30.u64);
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    uint32_t kind = memory.Load32(manager + kManagerKind);
    if (kind > 2)
        return std::nullopt;  // the original reads its offset from address 20
    uint32_t stride = memory.Load32(kRecordStride);
    // Where a channel's record is depends on the kind of object
    auto record = [&](uint32_t index) {
        uint32_t offset = memory.Load32(kManagerKinds + kind * kManagerKindBytes + kKindRecordOffset);
        return stride * index + offset + manager + kRecords;
    };
    uint32_t at = record(ctx.r5.u32);
    uint16_t weight = memory.Load16(at);
    memory.Store16(out, weight);
    if (int32_t(ctx.r6.u32) == 2)
        memory.Store16(out, uint16_t(kFullWeight - S16(weight)));
    // Go up: multiply by the weight of the one it is part of, and so on. >> 13 divides by 8192
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        // No parent: this is the top
        int32_t parent = int8_t(memory.Load8(at + kRecordParent));
        if (parent == -1 || memory.Load8(at + kRecordParentMode) == 0)
            break;
        uint32_t mode = memory.Load8(at + kRecordParentMode);
        // On to the parent, and multiply by its weight
        at = record(uint32_t(parent));
        int32_t current = S16(memory.Load16(out));
        int32_t factor = S16(memory.Load16(at));
        // This part gets what the other one leaves: the weights of the two together are 8192
        if (mode == 2)
            factor = S16(uint32_t(kFullWeight - factor));
        memory.Store16(out, uint16_t((factor * current) >> 13));
    }
    return ctx.r3.u32;
})

// Notes the smallest value there was since something changed, for one animation channel.
//   In:  r3 record {+4 first, +6 smallest, +8 and +9 what it is for}; r4 which one; r5 how many, 0 to 6; r6 where the
//        value is
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DBF90, animation_channel_record_update, {
    uint32_t record = ctx.r3.u32, value = ctx.r6.u32;
    int32_t count = int32_t(ctx.r5.u32);
    if (count <= 0)
        count = 0;
    else if (count >= 6)
        count = 6;
    StoreOverlay memory(stores);
    // The same as before: only keep the smaller one
    if (ctx.r4.u32 == memory.Load8(record + 9) && uint32_t(count) == memory.Load8(record + 8))
    {
        bool above = S16(memory.Load16(record + 6)) > S16(memory.Load16(value));
        memory.Store16(record + 6, above ? memory.Load16(value) : memory.Load16(record + 6));
        return ctx.r3.u32;
    }
    // Something else: begin anew
    memory.Store8(record + 9, uint8_t(ctx.r4.u32));
    memory.Store8(record + 8, uint8_t(count));
    memory.Store16(record + 4, memory.Load16(value));
    memory.Store16(record + 6, memory.Load16(value));
    memory.Store16(record + 2, memory.Load16(record));
    return ctx.r3.u32;
})

// Turns a short number from an animation into a normal one: 256 is 1.
//   In:  r3 where it is
//   Out: f1
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(820F0868, animation_fixed_to_real, {
    constexpr uint32_t kScaleGuard = 0x827C8884;  // whether that factor is worked out
    constexpr uint32_t kScaleValue = 0x827C8880;    // 0x827D0000 - 30592
    constexpr uint32_t kScaleInitial = 0x82000A7C;  // 0.0039 (1 / 256)
    uint32_t guard = Load32(kScaleGuard);
    float scale;
    // The first call makes the factor, 1/256, and notes that it is there
    if ((guard & 1) == 0)
    {
        stores.Store32(kScaleGuard, guard | 1);
        uint32_t bits = objects::FloatRegisterBits(Load32(kScaleInitial));
        stores.Store32(kScaleValue, bits);
        scale = objects::LoadFloat(kScaleInitial);
    }
    else
        scale = objects::LoadFloat(kScaleValue);
    int64_t value = LoadS16(ctx.r3.u32);
    // The original leaves the number on the stack; so do we
    stores.Store64(ctx.r1.u32 - 16, uint64_t(value));
    double fixed = objects::Single(double(value));
    return float(fixed * double(scale));                // fmuls
})

// Keeps only those nodes (bones) that are in both lists. There is one bit for each of 256 nodes.
//   In:  r3 the first list, and the result; r4 the second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822FE548, node_mask_and, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    uint32_t words[8];
    for (uint32_t i = 0; i < 8; i++)
        words[i] = memory.Load32(a + 4 * i);
    for (uint32_t i = 0; i < 8; i++)
        memory.Store32(a + 4 * i, memory.Load32(b + 4 * i) & words[i]);
    return ctx.r3.u32;
})

// Puts two lists of nodes (bones) together. There is one bit for each of 256 nodes.
//   In:  r3 the first list, and the result; r4 the second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82303030, node_mask_or, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    uint32_t words[8];
    for (uint32_t i = 0; i < 8; i++)
        words[i] = memory.Load32(a + 4 * i);
    for (uint32_t i = 0; i < 8; i++)
        memory.Store32(a + 4 * i, memory.Load32(b + 4 * i) | words[i]);
    return ctx.r3.u32;
})

// Tells in what two states of an animation differ, with one bit for each part. In network games only those parts
// are sent.
//   In:  r3 where to put the bits; r4 and r5 states {+0, +4, +8 and +10, +12, +14}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DD230, animation_state_compare_15, {
    uint32_t out = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    StoreOverlay memory(stores);
    uint32_t b0 = memory.Load32(b), a0 = memory.Load32(a), a4 = memory.Load32(a + 4), b4 = memory.Load32(b + 4);
    // Each comparison sets its bit or clears it. Bit 0: another first number
    uint32_t flags = b0 != a0 ? 1u : 0u;
    memory.Store32(out, flags);
    // Bit 1: another second number
    flags = a4 != b4 ? (flags | 2) : (flags & ~2u);
    memory.Store32(out, flags);
    // Bit 2: one of these two halves
    bool halves = memory.Load16(a + 8) != memory.Load16(b + 8) || memory.Load16(a + 10) != memory.Load16(b + 10);
    flags = memory.Load32(out);
    memory.Store32(out, halves ? (flags | 4) : (flags & ~4u));
    // Bit 3
    bool at12 = memory.Load16(a + 12) != memory.Load16(b + 12);
    flags = memory.Load32(out);
    memory.Store32(out, at12 ? (flags | 8) : (flags & ~8u));
    // Bit 4
    bool at14 = memory.Load8(a + 14) != memory.Load8(b + 14);
    flags = memory.Load32(out);
    memory.Store32(out, at14 ? (flags | 16) : (flags & ~16u));
    return ctx.r3.u32;
})

// This one is also used by other files (objects/animation_state_calls.h)
void h3::native::objects::animation_calls::StateCompare16(StoreOverlay& memory, uint32_t out, uint32_t a, uint32_t b)
{
    uint32_t b0 = memory.Load32(b), a0 = memory.Load32(a), a4 = memory.Load32(a + 4), b4 = memory.Load32(b + 4);
    uint32_t flags = b0 != a0 ? 1u : 0u;
    memory.Store32(out, flags);
    flags = a4 != b4 ? (flags | 2) : (flags & ~2u);
    memory.Store32(out, flags);
    // Each comparison sets its bit or clears it
    for (uint32_t i = 2; i < 4; i++)
    {
        bool differs = memory.Load32(a + 4 * i) != memory.Load32(b + 4 * i);
        uint32_t bit = 1u << i;
        flags = memory.Load32(out);
        memory.Store32(out, differs ? (flags | bit) : (flags & ~bit));
    }
}

// Tells in what two states of an animation differ, with one bit for each of four words.
//   In:  r3 where to put the bits; r4 and r5 states
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DD038, animation_state_compare_16, {
    StoreOverlay memory(stores);
    h3::native::objects::animation_calls::StateCompare16(memory, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
    return ctx.r3.u32;
})
