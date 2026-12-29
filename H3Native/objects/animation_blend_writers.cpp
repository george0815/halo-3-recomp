// Mixing animations: an object can play one animation and mix one or two others into it, for example walking forward and
// to the left at the same time.
//
// How strongly each counts is its "weight": a whole number, 8192 is all of it. The main animation gets what the others
// leave. An animation is named by a handle: the upper half says from which file (its own, or one that it inherits from),
// the lower half the number in it. A lower half of 0x8000 or more means "none".
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kBlendBaseId = 8;
    constexpr uint32_t kBlendFirstId = 32;
    constexpr uint32_t kBlendSecondId = 36;
    constexpr uint32_t kBlendFirstWeight = 40;
    constexpr uint32_t kBlendSecondWeight = 42;
    constexpr int32_t kFullWeight = 8192;
}

// Finds an animation by its handle.
//   In:  r3 graph (all animations of a kind of object); r4 handle; r5 where to put the graph it is in, or 0; r6 where
//        to put the animation, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820E0028, animation_graph_find_animation, {
    const uint32_t graph = ctx.r3.u32, handle = ctx.r4.u32, graphOut = ctx.r5.u32, animationOut = ctx.r6.u32;
    constexpr uint32_t kOthers = 132, kOtherSize = 48, kAnimationSize = 136;  // {.., +84 the animations, .., +128 how many others, +132 the others}
    Store32(ctx.r1.u32 + 28, handle);  // The original leaves this on the stack too
    // The lower half says which animation it is, the upper half whose: -1 is this graph itself, else one of those that it has animations from
    const int32_t animation = int16_t(handle), other = int16_t(handle >> 16);
    uint32_t owner = 0, found = 0;
    if (animation >= 0)
    {
        if (other == -1)
            owner = graph;
        else if (other < int32_t(Load32(graph + 128)))
        {
            const uint32_t tag = Load32(Load32(graph + kOthers) + uint32_t(other) * kOtherSize + 12);
            if (tag != kNone)
                owner = TagData(tag);
        }
        if (owner != 0)
            found = Load32(owner + 84) + uint32_t(animation) * kAnimationSize;
    }
    if (graphOut != 0)
        Store32(graphOut, owner);
    if (animationOut != 0)
        Store32(animationOut, found);
    return graph;
})

// Gives which of the mixed animations counts most.
//   In:  r3 where to put the handle; r4 mix
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820E00E8, animation_blend_get_dominant_id, {
    const uint32_t out = ctx.r3.u32, blend = ctx.r4.u32;
    const uint32_t first = Load16(blend + kBlendFirstId + 2);  // read now: the stores below may change it
    // Takes one of the handles, in two halves
    const auto Take = [&](uint32_t at) {
        const uint32_t high = Load16(blend + at), low = Load16(blend + at + 2);
        Store16(out, high);
        Store16(out + 2, low);
    };
    // Begin with the main one; it has all of the weight
    Take(kBlendBaseId);
    int32_t mainWeight = kFullWeight, chosen = 0;
    // The first one that is mixed in: take it, and leave the rest to the main one
    if (first < 0x8000 && Short(blend + kBlendFirstWeight) > 0)
    {
        chosen = Short(blend + kBlendFirstWeight);
        mainWeight = int16_t(kFullWeight - chosen);
        Take(kBlendFirstId);
    }
    // The second one, if it counts more than the first
    if (Load16(blend + kBlendSecondId + 2) < 0x8000 && Short(blend + kBlendSecondWeight) > chosen)
    {
        chosen = Short(blend + kBlendSecondWeight);
        mainWeight = int16_t(mainWeight - chosen);
        Take(kBlendSecondId);
    }
    // What is left for the main one is more than that: so it is the main one after all
    if (mainWeight > chosen)
        Take(kBlendBaseId);
    return out;
})

// Gives how strongly the main animation counts: 8192 less what the others take.
//   In:  r3 where to put it; r4 mix
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820E2418, animation_blend_get_base_weight, {
    const uint32_t out = ctx.r3.u32, blend = ctx.r4.u32;
    const uint32_t first = Load16(blend + kBlendFirstId + 2);  // read now: the store below may change it
    Store16(out, kFullWeight);
    // Less the first one
    if (const int32_t weight = Short(blend + kBlendFirstWeight); first < 0x8000 && weight > 0)
        Store16(out, kFullWeight - weight);
    // Less the second one
    if (const int32_t weight = Short(blend + kBlendSecondWeight); Load16(blend + kBlendSecondId + 2) < 0x8000 && weight > 0)
        Store16(out, Load16(out) - weight);
    return out;
})

// Keeps the weights of a mix from being more than 8192 together.
//   In:  r3 mix
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820EDC40, animation_blend_clamp_weights, {
    const uint32_t blend = ctx.r3.u32;
    const uint32_t leftOnStack = ctx.r1.u32 - 16;  // The original leaves this on the stack too
    int32_t left = kFullWeight;
    Store16(leftOnStack, left);
    // Gives a weight not more than what is left
    const auto Limit = [&](uint32_t at) {
        const int32_t weight = Short(at) > left ? left : Short(at);
        Store16(at, weight);
        return weight;
    };
    // The first may have all, the second what the first leaves
    if (Load16(blend + kBlendFirstId + 2) < 0x8000)
    {
        left = int16_t(kFullWeight - Limit(blend + kBlendFirstWeight));
        Store16(leftOnStack, left);
    }
    if (Load16(blend + kBlendSecondId + 2) < 0x8000)
        Limit(blend + kBlendSecondWeight);
    return blend;
})

// Gives how much something on an object's mixing board counts in the end. A weight can depend on another one, and then only
// counts as much as that one lets it.
//   In:  r3 where to put it, 0 to 8192; r4 the animation state; r5 which weight; r6 2: the rest instead (8192 less it)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820C0CC8, mixing_board_get_weight, {
    const uint32_t out = ctx.r3.u32, object = ctx.r4.u32, index = ctx.r5.u32, whatIsWanted = ctx.r6.u32;
    constexpr uint32_t kKindSize = 300, kRecordStride = 0x8273DDF4;  // how big an entry of each kind on a mixing board is
    constexpr uint32_t kTheRest = 2;  // wanted, or what a part gets of the one above it: what is left of the whole
    // Where an entry is depends on the kind of object, 0 to 2 (+116). For other kinds the original reads the place from the address 20
    const uint32_t kind = Load32(object + 116), board = kind > 2 ? 0 : kMixingBoards + kind * kKindSize;
    const auto Entry = [&](uint32_t which) { return Load32(kRecordStride) * which + Load32(board + 20) + object + 176; };
    uint32_t entry = Entry(index);
    const uint32_t weight = Load16(entry);
    Store16(out, weight);
    if (whatIsWanted == kTheRest)
        Store16(out, kFullWeight - int16_t(weight));
    // Go up: multiply by the weight of the one it is part of, and so on. >> 13 divides by 8192
    while (Byte(entry + 11) != -1 && Load8(entry + 10) != 0)
    {
        const uint32_t share = Load8(entry + 10);
        entry = Entry(uint32_t(Byte(entry + 11)));
        const int32_t factor = share == kTheRest ? int16_t(kFullWeight - Short(entry)) : Short(entry);
        Store16(out, uint32_t((factor * Short(out)) >> 13));
    }
    return out;
})

// Notes the smallest value there was since something changed, for one animation channel.
//   In:  r3 record {+4 first, +6 smallest, +8 and +9 what it is for}; r4 which one; r5 how many, 0 to 6; r6 where the
//        value is
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DBF90, animation_channel_record_update, {
    const uint32_t record = ctx.r3.u32, which = ctx.r4.u32, count = ctx.r5.u32, value = ctx.r6.u32;
    constexpr int32_t kMost = 6;
    const uint32_t limited = uint32_t(int32_t(count) <= 0 ? 0 : int32_t(count) >= kMost ? kMost : int32_t(count));
    // The same as before: only keep the smaller one
    if (which == Load8(record + 9) && limited == Load8(record + 8))
    {
        Store16(record + 6, Short(record + 6) > Short(value) ? Load16(value) : Load16(record + 6));
        return record;
    }
    // Something else: begin anew
    Store8(record + 9, which);
    Store8(record + 8, limited);
    Store16(record + 4, Load16(value));
    Store16(record + 6, Load16(value));
    Store16(record + 2, Load16(record));
    return record;
})

// Turns a short number from an animation into a normal one: 256 is 1.
//   In:  r3 where it is
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(820F0868, animation_fixed_to_real, {
    const uint32_t at = ctx.r3.u32;
    constexpr uint32_t kFactorBits = 0x827C8884, kFactor = 0x827C8880, kFactorMade = 1;  // whether the factor is there, and the factor: 1/256
    constexpr uint32_t kPart256 = 0x82000A7C;
    ppc::FlushModeOff flushModeOff(ctx);
    // The first call makes the factor
    if ((Load32(kFactorBits) & kFactorMade) == 0)
    {
        Store32(kFactorBits, Load32(kFactorBits) | kFactorMade);
        StoreFloat(kFactor, Real(kPart256));
    }
    const int32_t number = Short(at);
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(number)));  // The original leaves this on the stack too
    return Single(double(number) * Real(kFactor));
})

// Keeps only those nodes (bones) that are in both lists. There is one bit for each of 256 nodes.
//   In:  r3 the first list, and the result; r4 the second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822FE548, node_mask_and, {
    const uint32_t result = ctx.r3.u32, other = ctx.r4.u32;
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(result + i, Load32(result + i) & Load32(other + i));
    return result;
})

// Puts two lists of nodes (bones) together. There is one bit for each of 256 nodes.
//   In:  r3 the first list, and the result; r4 the second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82303030, node_mask_or, {
    const uint32_t result = ctx.r3.u32, other = ctx.r4.u32;
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(result + i, Load32(result + i) | Load32(other + i));
    return result;
})

// Tells in what two states of an animation differ, with one bit for each part. In network games only those parts
// are sent.
//   In:  r3 where to put the bits; r4 and r5 states {the tag with the animations, +4 the name, +8 and +10 which animation, +12 bits,
//        +14 (byte) its priority}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DD230, animation_state_compare_15, {
    const uint32_t out = ctx.r3.u32, one = ctx.r4.u32, other = ctx.r5.u32;
    const uint32_t otherGraph = Load32(other) != Load32(one), otherName = Load32(one + 4) != Load32(other + 4);
    Store32(out, otherGraph);
    // Sets one bit, or clears it
    const auto Note = [&](uint32_t bit, bool isOther) { Store32(out, isOther ? Load32(out) | bit : Load32(out) & ~bit); };
    Note(2, otherName != 0);
    // The animation is named by two halves; then its bits, and how important it is
    Note(4, Load16(one + 8) != Load16(other + 8) || Load16(one + 10) != Load16(other + 10));
    Note(8, Load16(one + 12) != Load16(other + 12));
    Note(16, Load8(one + 14) != Load8(other + 14));
    return out;
})

// Tells in what two animations differ that are named by four words, with one bit for each word.
//   In:  r3 where to put the bits; r4 and r5 the words of both {how it stands, what kind of weapon, which weapon, what it does}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DD038, animation_state_compare_16, {
    const uint32_t out = ctx.r3.u32, one = ctx.r4.u32, other = ctx.r5.u32;
    const uint32_t otherFirst = Load32(other) != Load32(one), otherSecond = Load32(one + 4) != Load32(other + 4);
    Store32(out, otherFirst);
    // Sets one bit, or clears it
    const auto Note = [&](uint32_t bit, bool isOther) { Store32(out, isOther ? Load32(out) | bit : Load32(out) & ~bit); };
    Note(2, otherSecond != 0);
    Note(4, Load32(one + 8) != Load32(other + 8));
    Note(8, Load32(one + 12) != Load32(other + 12));
    return out;
})
