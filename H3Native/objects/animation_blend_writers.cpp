// Animation blend and channel writers (docs/ROADMAP.md 6.4 simulation,
// animation): small leaf functions of the animation code that write
// through caller pointers (an s16 weight, an id pair, the animation an id
// names), clamp a blend's weights in place, keep a channel record's peak
// or compare two state records into a bit mask, decompiled as
// H3_REPLACE_STORES (replace.h). A blend (or a channel, which has the
// same layout there) holds a base animation id at +8 and two blended ids
// at +32 / +36 with s16 weights out of 8192 at +40 / +42; an id whose
// animation index half (its low u16) is >= 0x8000 is skipped.
// objects/animation_graph_definitions.cpp inlines 820E0028 / 820E00E8 /
// 820E2418 into its readers; these are the functions themselves, written
// from their listings with every store recorded and reads that follow a
// store going through a StoreOverlay (the out pointers could alias the
// inputs). None of them calls anything. Red-zone saves of r30 / r31 and
// parameter-area stores are recorded too (stale-stack fidelity, see
// private/re/port_log.md 2026-12-02). Names are guesses ("name
// unconfirmed").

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

    // Longest record chain followed (820C0CC8); past it the original runs
    // (a stale snapshot can hold a cycle).
    constexpr uint32_t kMaxChain = 4096;

    int32_t S16(uint32_t value) { return int16_t(uint16_t(value)); }
}

// animation_graph_find_animation(r3 graph (guest address), r4 animation id,
// r5 out graph or null, r6 out animation or null) -> r3 as it came. Stores
// r4 in the caller's parameter area (stw r4,28(r1)) and reads its halves
// back: low s16 the animation index, high s16 the inheritance index (-1:
// the graph itself; else the graph's Inheritance List (+128 s32 count,
// +132 48-byte entries, +12 the graph datum) entry's graph by tag table
// slot, 0 when the index isn't below the count (signed) or the datum is
// NONE). *r5 = that graph (0 for a negative animation index), *r6 = its
// Animations (+84) + 136 x index, or 0 when the graph is 0 (name
// unconfirmed).
H3_REPLACE_STORES(820E0028, animation_graph_find_animation, {
    constexpr uint32_t kInheritanceCount = 128;
    constexpr uint32_t kInheritanceList = 132;
    constexpr uint32_t kInheritanceBytes = 48;
    constexpr uint32_t kInheritanceGraph = 12;
    constexpr uint32_t kAnimations = 84;
    constexpr uint32_t kAnimationBytes = 136;
    uint32_t graphAddress = ctx.r3.u32, id = ctx.r4.u32;
    stores.Store32(ctx.r1.u32 + 28, id);  // stw r4,28(r1): the caller's parameter area
    int32_t animation = S16(id);           // lhz 30(r1)
    uint32_t graph = 0, found = 0;
    if (animation >= 0)
    {
        int32_t inheritance = S16(id >> 16);  // lhz 28(r1)
        if (inheritance == -1)
            graph = graphAddress;
        else if (inheritance < int32_t(Load32(graphAddress + kInheritanceCount)))
        {
            uint32_t entry = Load32(graphAddress + kInheritanceList) + uint32_t(inheritance) * kInheritanceBytes;
            uint32_t datum = Load32(entry + kInheritanceGraph);
            if (datum != kNone)
                graph = objects::RawTagAddress(datum);
        }
        if (graph != 0)
            found = Load32(graph + kAnimations) + uint32_t(animation) * kAnimationBytes;
    }
    if (ctx.r5.u32 != 0)
        stores.Store32(ctx.r5.u32, graph);
    if (ctx.r6.u32 != 0)
        stores.Store32(ctx.r6.u32, found);
    return ctx.r3.u32;
})

// animation_blend_get_dominant_id(r3 out id (two u16s), r4 blend) -> r3
// as it came: *r3 = the base id (+8), then the first blended id when it
// isn't skipped and its weight is above 0 (the base weight becomes 8192
// minus it), then the second when its weight is above the first's (or 0)
// (base weight minus it); last the base id again when the base weight is
// above the chosen weight. The halves are stored one at a time, low
// (+2) first for the base id, high (+0) first for the blended ones (name
// unconfirmed).
H3_REPLACE_STORES(820E00E8, animation_blend_get_dominant_id, {
    uint32_t out = ctx.r3.u32, blend = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t firstIndex = memory.Load16(blend + kBlendFirstId + 2);  // lhz r10,34(r4), before the stores
    uint16_t baseLow = memory.Load16(blend + kBlendBaseId + 2);
    uint16_t baseHigh = memory.Load16(blend + kBlendBaseId);
    memory.Store16(out + 2, baseLow);
    memory.Store16(out, baseHigh);
    int32_t baseWeight = kFullWeight;
    uint32_t chosen = 0;  // r11: the chosen weight (u16)
    if (firstIndex < 0x8000 && S16(memory.Load16(blend + kBlendFirstWeight)) > 0)
    {
        chosen = memory.Load16(blend + kBlendFirstWeight);
        baseWeight = S16(uint32_t(kFullWeight - S16(chosen)));
        uint16_t high = memory.Load16(blend + kBlendFirstId);
        uint16_t low = memory.Load16(blend + kBlendFirstId + 2);
        memory.Store16(out, high);
        memory.Store16(out + 2, low);
    }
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
    if (S16(uint32_t(baseWeight)) > S16(chosen))
    {
        uint16_t high = memory.Load16(blend + kBlendBaseId);
        uint16_t low = memory.Load16(blend + kBlendBaseId + 2);
        memory.Store16(out, high);
        memory.Store16(out + 2, low);
    }
    return ctx.r3.u32;
})

// animation_blend_get_base_weight(r3 out s16, r4 blend) -> r3 as it came:
// *r3 = 8192, minus the first blended weight when that id isn't skipped
// and its weight is above 0 (8192 - w stored), then minus the second the
// same way (read back from *r3) (name unconfirmed).
H3_REPLACE_STORES(820E2418, animation_blend_get_base_weight, {
    uint32_t out = ctx.r3.u32, blend = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t firstIndex = memory.Load16(blend + kBlendFirstId + 2);  // lhz r10,34(r4) before the store
    memory.Store16(out, uint16_t(kFullWeight));
    if (firstIndex < 0x8000)
    {
        int32_t weight = S16(memory.Load16(blend + kBlendFirstWeight));
        if (weight > 0)
            memory.Store16(out, uint16_t(kFullWeight - weight));
    }
    if (memory.Load16(blend + kBlendSecondId + 2) >= 0x8000)
        return ctx.r3.u32;
    uint32_t second = memory.Load16(blend + kBlendSecondWeight);
    if (S16(second) <= 0)
        return ctx.r3.u32;
    memory.Store16(out, uint16_t(memory.Load16(out) - second));
    return ctx.r3.u32;
})

// animation_blend_clamp_weights(r3 blend) -> r3 as it came: the blended
// weights clamped so they sum to at most 8192: the first (when its id
// isn't skipped) to 8192, the second (when its id isn't skipped) to what
// the first leaves. The original keeps the remaining weight in its red
// zone (sth -16(r1): 8192, then 8192 - the first); recorded (name
// unconfirmed).
H3_REPLACE_STORES(820EDC40, animation_blend_clamp_weights, {
    uint32_t blend = ctx.r3.u32;
    uint32_t spill = ctx.r1.u32 - 16;
    StoreOverlay memory(stores);
    memory.Store16(spill, uint16_t(kFullWeight));
    int32_t remaining = kFullWeight;  // r11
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
    uint32_t at = blend + kBlendSecondWeight;
    uint16_t weight = S16(memory.Load16(at)) > S16(uint32_t(remaining)) ? memory.Load16(spill) : memory.Load16(at);
    memory.Store16(at, weight);
    return ctx.r3.u32;
})

// animation_manager_get_channel_weight(r3 out s16, r4 manager, r5 record
// index, r6 mode) -> r3 as it came. The manager's kind (+116, 0-2)
// selects a 300-byte entry at 0x8279D458 whose +20 is the offset of its
// records (from manager + 176; record stride = the word at 0x8273DDF4):
// *r3 = record r5's u16 weight, 8192 minus it for mode 2; then while the
// record's s8 +11 (parent index) isn't -1 and its byte +10 (parent mode)
// isn't 0, *r3 = (*r3 x the parent's weight (8192 minus it for parent
// mode 2)) >> 13 (s16 products, srawi). Saves r30 / r31 in its red zone
// (recorded) (name unconfirmed).
H3_REPLACE_STORES(820C0CC8, animation_manager_get_channel_weight, {
    constexpr uint32_t kManagerKind = 116;
    constexpr uint32_t kManagerKinds = 0x8279D458;  // lis -32134 (0x827A0000) - 11176
    constexpr uint32_t kManagerKindBytes = 300;
    constexpr uint32_t kKindRecordOffset = 20;
    constexpr uint32_t kRecordStride = 0x8273DDF4;  // lis -32140 (0x82740000) - 8716
    constexpr uint32_t kRecords = 176;
    constexpr uint32_t kRecordParentMode = 10;
    constexpr uint32_t kRecordParent = 11;
    uint32_t out = ctx.r3.u32, manager = ctx.r4.u32;
    stores.Store64(ctx.r1.u32 - 16, ctx.r30.u64);  // std r30,-16(r1)
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);   // std r31,-8(r1)
    StoreOverlay memory(stores);
    uint32_t kind = memory.Load32(manager + kManagerKind);
    if (kind > 2)
        return std::nullopt;  // the original reads its offset from address 20
    uint32_t stride = memory.Load32(kRecordStride);
    auto record = [&](uint32_t index) {
        uint32_t offset = memory.Load32(kManagerKinds + kind * kManagerKindBytes + kKindRecordOffset);
        return stride * index + offset + manager + kRecords;
    };
    uint32_t at = record(ctx.r5.u32);
    uint16_t weight = memory.Load16(at);
    memory.Store16(out, weight);
    if (int32_t(ctx.r6.u32) == 2)
        memory.Store16(out, uint16_t(kFullWeight - S16(weight)));
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        int32_t parent = int8_t(memory.Load8(at + kRecordParent));
        if (parent == -1 || memory.Load8(at + kRecordParentMode) == 0)
            break;
        uint32_t mode = memory.Load8(at + kRecordParentMode);
        at = record(uint32_t(parent));
        int32_t current = S16(memory.Load16(out));
        int32_t factor = S16(memory.Load16(at));
        if (mode == 2)
            factor = S16(uint32_t(kFullWeight - factor));
        memory.Store16(out, uint16_t((factor * current) >> 13));
    }
    return ctx.r3.u32;
})

// animation_channel_record_update(r3 record, r4 byte, r5 count, r6 s16
// pointer) -> r3 as it came: r5 clamped to 0..6; when the record's byte
// +9 is r4 and byte +8 is the clamped count, +6 = the smaller (signed) of
// +6 and *r6 (*r6 when +6 is above it); otherwise the record restarts:
// +9 = r4, +8 = count, +4 = +6 = *r6, +2 = +0 (name unconfirmed).
H3_REPLACE_STORES(820DBF90, animation_channel_record_update, {
    uint32_t record = ctx.r3.u32, value = ctx.r6.u32;
    int32_t count = int32_t(ctx.r5.u32);
    if (count <= 0)
        count = 0;
    else if (count >= 6)
        count = 6;
    StoreOverlay memory(stores);
    if (ctx.r4.u32 == memory.Load8(record + 9) && uint32_t(count) == memory.Load8(record + 8))
    {
        bool above = S16(memory.Load16(record + 6)) > S16(memory.Load16(value));
        memory.Store16(record + 6, above ? memory.Load16(value) : memory.Load16(record + 6));
        return ctx.r3.u32;
    }
    memory.Store8(record + 9, uint8_t(ctx.r4.u32));
    memory.Store8(record + 8, uint8_t(count));
    memory.Store16(record + 4, memory.Load16(value));
    memory.Store16(record + 6, memory.Load16(value));
    memory.Store16(record + 2, memory.Load16(record));
    return ctx.r3.u32;
})

// animation_fixed_to_real(r3 s16 pointer) -> real: *r3 (s16) x a scale
// the function initializes once (guard bit 0 of 0x827C8884; value at
// 0x827C8880 = the float at 0x82000A7C, 1/256: an 8.8 fixed-point
// value) (fmuls; the s16 goes through std -16(r1) /
// fcfid, recorded) (name unconfirmed).
H3_REPLACE_STORES_FLOAT(820F0868, animation_fixed_to_real, {
    constexpr uint32_t kScaleGuard = 0x827C8884;    // lis -32131 (0x827D0000) - 30588
    constexpr uint32_t kScaleValue = 0x827C8880;    // 0x827D0000 - 30592
    constexpr uint32_t kScaleInitial = 0x82000A7C;  // lis -32256 (0x82000000) + 2684
    uint32_t guard = Load32(kScaleGuard);
    float scale;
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
    stores.Store64(ctx.r1.u32 - 16, uint64_t(value));  // std r11,-16(r1)
    double fixed = objects::Single(double(value));      // fcfid, frsp
    return float(fixed * double(scale));                // fmuls
})

// node_mask_and(r3 mask, r4 mask) -> r3 as it came: r3's 8 words (a
// 256-bit mask) &= r4's. r3's words are all read first, r4's one at a
// time between the stores. Saves r31 in its red zone (recorded) (name
// unconfirmed).
H3_REPLACE_STORES(822FE548, node_mask_and, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);  // std r31,-8(r1)
    StoreOverlay memory(stores);
    uint32_t words[8];
    for (uint32_t i = 0; i < 8; i++)
        words[i] = memory.Load32(a + 4 * i);
    for (uint32_t i = 0; i < 8; i++)
        memory.Store32(a + 4 * i, memory.Load32(b + 4 * i) & words[i]);
    return ctx.r3.u32;
})

// node_mask_or(r3 mask, r4 mask) -> r3 as it came: the same with |=
// (name unconfirmed).
H3_REPLACE_STORES(82303030, node_mask_or, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);  // std r31,-8(r1)
    StoreOverlay memory(stores);
    uint32_t words[8];
    for (uint32_t i = 0; i < 8; i++)
        words[i] = memory.Load32(a + 4 * i);
    for (uint32_t i = 0; i < 8; i++)
        memory.Store32(a + 4 * i, memory.Load32(b + 4 * i) | words[i]);
    return ctx.r3.u32;
})

// animation_state_compare_15(r3 out flags, r4 state, r5 state) -> r3 as
// it came: *r3 = which fields differ: bit 0 word +0, bit 1 word +4, bit 2
// u16 +8 or +10, bit 3 u16 +12, bit 4 byte +14 (each stored as it's
// decided, *r3 read back) (name unconfirmed).
H3_REPLACE_STORES(820DD230, animation_state_compare_15, {
    uint32_t out = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    StoreOverlay memory(stores);
    uint32_t b0 = memory.Load32(b), a0 = memory.Load32(a), a4 = memory.Load32(a + 4), b4 = memory.Load32(b + 4);
    uint32_t flags = b0 != a0 ? 1u : 0u;
    memory.Store32(out, flags);
    flags = a4 != b4 ? (flags | 2) : (flags & ~2u);
    memory.Store32(out, flags);
    bool halves = memory.Load16(a + 8) != memory.Load16(b + 8) || memory.Load16(a + 10) != memory.Load16(b + 10);
    flags = memory.Load32(out);
    memory.Store32(out, halves ? (flags | 4) : (flags & ~4u));
    bool at12 = memory.Load16(a + 12) != memory.Load16(b + 12);
    flags = memory.Load32(out);
    memory.Store32(out, at12 ? (flags | 8) : (flags & ~8u));
    bool at14 = memory.Load8(a + 14) != memory.Load8(b + 14);
    flags = memory.Load32(out);
    memory.Store32(out, at14 ? (flags | 16) : (flags & ~16u));
    return ctx.r3.u32;
})

// 820DD038 as a function (objects/animation_state_calls.h).
void h3::native::objects::animation_calls::StateCompare16(StoreOverlay& memory, uint32_t out, uint32_t a, uint32_t b)
{
    uint32_t b0 = memory.Load32(b), a0 = memory.Load32(a), a4 = memory.Load32(a + 4), b4 = memory.Load32(b + 4);
    uint32_t flags = b0 != a0 ? 1u : 0u;
    memory.Store32(out, flags);
    flags = a4 != b4 ? (flags | 2) : (flags & ~2u);
    memory.Store32(out, flags);
    for (uint32_t i = 2; i < 4; i++)
    {
        bool differs = memory.Load32(a + 4 * i) != memory.Load32(b + 4 * i);
        uint32_t bit = 1u << i;
        flags = memory.Load32(out);
        memory.Store32(out, differs ? (flags | bit) : (flags & ~bit));
    }
}

// animation_state_compare_16(r3 out flags, r4 state, r5 state) -> r3 as
// it came: *r3 = which words differ: bit 0 +0, bit 1 +4, bit 2 +8, bit 3
// +12 (name unconfirmed).
H3_REPLACE_STORES(820DD038, animation_state_compare_16, {
    StoreOverlay memory(stores);
    h3::native::objects::animation_calls::StateCompare16(memory, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
    return ctx.r3.u32;
})
