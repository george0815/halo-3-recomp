// Callers of the animation lookups (docs/ROADMAP.md 6.4 objects;
// addresses 820E0-822FA): an animation channel's event mask from its
// dominant animation's keyed frames and a channel's "past the last frame"
// flags, decompiled as H3_REPLACE_STORES (replace.h). The lookups are
// verified natives whose originals have frames, inlined here as those
// originals run (their frames and stack stores recorded from the
// registers at each bl): animation_get_dominant_animation 821022B8 (LR,
// 96-byte frame) -> animation_blend_get_dominant_id 820E00E8 (frameless,
// its sth's into 821022B8's frame +80) and animation_graph_get_animation
// 822FC408 (LR, 96-byte frame, stw r4 into its caller's frame +28, +80 =
// 0) -> 820E0028 (frameless: stw r4 at its r1 +28, the result at +80).
// Our own frames are recorded too. Float compares only (no arithmetic):
// the ports decline in flush mode (ppc::FlushModeOn). Reads that follow a
// store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "hooks/random_seed.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;

    // lis -32131 - 244 = 0x827CFF0C: the tag table (8-byte entries, +4 the
    // tag's address).
    constexpr uint32_t kTagTable = 0x827CFF0C;

    int32_t S16(uint32_t value) { return int16_t(uint16_t(value)); }

    // A tag's address from its datum (rlwinm 3,13,28: index x 8).
    uint32_t TagAddress(const StoreOverlay& memory, uint32_t datum)
    {
        return memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x0007FFF8) + 4);
    }

    // 820E0028 (frameless) with r1 = sp, r3 graph, r4 id, r5 = 0, r6 out:
    // stw r4 at sp +28; s16 low half < 0 -> 0; s16 high half -1 -> the
    // graph, else an inheritance entry below the graph's +128 count (48
    // bytes at +132, +12 a graph datum, NONE -> none); found -> its +84 +
    // 136 x low; *out = the animation or 0.
    void AnimationFind(StoreOverlay& memory, uint32_t sp, uint32_t graph, uint32_t id, uint32_t out)
    {
        memory.Store32(sp + 28, id);
        uint32_t found = 0;
        int32_t animation = S16(memory.Load16(sp + 30));
        if (animation >= 0)
        {
            int32_t inheritance = S16(memory.Load16(sp + 28));
            uint32_t source = graph;
            if (inheritance != -1)
            {
                source = 0;
                if (inheritance < int32_t(memory.Load32(graph + 128)))
                {
                    uint32_t datum = memory.Load32(uint32_t(inheritance) * 48 + memory.Load32(graph + 132) + 12);
                    if (datum != 0xFFFFFFFF)
                        source = TagAddress(memory, datum);
                }
            }
            if (source != 0)
                found = memory.Load32(source + 84) + uint32_t(animation) * 136;
        }
        memory.Store32(out, found);
    }

    // animation_graph_get_animation (822FC408) with the stack pointer sp
    // and return address lr: LR, back chain (96-byte frame), stw id at its
    // frame +124 (the caller's +28), +80 = 0; a negative low half -> 0,
    // else 820E0028(graph, id, 0, frame +80) and the word it left there.
    uint32_t AnimationGetCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t graph, uint32_t id)
    {
        uint32_t frame = sp - 96;
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        memory.Store32(frame + 124, id);
        int32_t animation = S16(memory.Load16(frame + 126));
        memory.Store32(frame + 80, 0);
        if (animation < 0)
            return 0;
        AnimationFind(memory, frame, graph, id, frame + 80);
        return memory.Load32(frame + 80);
    }

    // animation_blend_get_dominant_id (820E00E8, frameless) as its native
    // stores it: the base id (+8; low half first), the first blended id
    // (+32, weight s16 +40) when its low half is below 0x8000 and its
    // weight above 0, the second (+36, +42) when above the chosen weight,
    // the base id again when the base weight (8192 minus the others) is
    // above the chosen one.
    void DominantId(StoreOverlay& memory, uint32_t out, uint32_t blend)
    {
        uint32_t firstIndex = memory.Load16(blend + 34);
        uint16_t baseLow = memory.Load16(blend + 10);
        uint16_t baseHigh = memory.Load16(blend + 8);
        memory.Store16(out + 2, baseLow);
        memory.Store16(out, baseHigh);
        int32_t baseWeight = 8192;
        uint32_t chosen = 0;
        if (firstIndex < 0x8000 && S16(memory.Load16(blend + 40)) > 0)
        {
            chosen = memory.Load16(blend + 40);
            baseWeight = S16(uint32_t(8192 - S16(chosen)));
            uint16_t high = memory.Load16(blend + 32);
            uint16_t low = memory.Load16(blend + 34);
            memory.Store16(out, high);
            memory.Store16(out + 2, low);
        }
        if (memory.Load16(blend + 38) < 0x8000 && S16(memory.Load16(blend + 42)) > S16(chosen))
        {
            chosen = memory.Load16(blend + 42);
            baseWeight = S16(uint32_t(baseWeight) - chosen);
            uint16_t high = memory.Load16(blend + 36);
            uint16_t low = memory.Load16(blend + 38);
            memory.Store16(out, high);
            memory.Store16(out + 2, low);
        }
        if (S16(uint32_t(baseWeight)) > S16(chosen))
        {
            uint16_t high = memory.Load16(blend + 8);
            uint16_t low = memory.Load16(blend + 10);
            memory.Store16(out, high);
            memory.Store16(out + 2, low);
        }
    }

    // animation_get_dominant_animation (821022B8) with the stack pointer sp
    // and return address lr: LR, back chain (96-byte frame); 820E00E8 into
    // its frame +80; a negative low half -> 0; else 822FC408(the tag of
    // blend +0, the id) (LR 0x82102304).
    uint32_t DominantAnimationCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t blend)
    {
        uint32_t frame = sp - 96;
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        DominantId(memory, frame + 80, blend);
        if (S16(memory.Load16(frame + 82)) < 0)
            return 0;
        uint32_t graph = TagAddress(memory, memory.Load32(blend + 0));
        return AnimationGetCall(memory, frame, 0x82102304, graph, memory.Load32(frame + 80));
    }

    // animation_graph_animation_has_frame_events (821021D0) with the stack
    // pointer sp and return address lr: LR, back chain (96-byte frame), stw
    // id at its frame +124 (the caller's +28); a negative low half -> 0,
    // else 822FC408 (LR 0x821021F8) and whether the animation's u16 +36 or
    // +38 isn't 0xFFFF. nullopt when there's no animation (the original
    // reads address 36).
    std::optional<uint32_t> FrameEventsCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t graph, uint32_t id)
    {
        uint32_t frame = sp - 96;
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        memory.Store32(frame + 124, id);
        if (S16(memory.Load16(frame + 126)) < 0)
            return 0u;
        uint32_t animation = AnimationGetCall(memory, frame, 0x821021F8, graph, id);
        if (animation == 0)
            return std::nullopt;
        return memory.Load16(animation + 36) != 0xFFFF || memory.Load16(animation + 38) != 0xFFFF ? 1u : 0u;
    }
}

// animation_channel_event_mask_update(r3 channel, r4 mask kind) -> r3 or
// the dominant animation: u16 +46 = 0; byte +17 set, +0 not NONE and u16
// +10 below 0x8000 and u16 +12 bit 7 clear -> animation =
// animation_get_dominant_animation(r3) (its frames below ours); kind 1
// (mask +46) / 0 (mask +48), else nothing more. For each of the
// animation's [+44] keys (4 bytes at +48; none when +48 is 0): s16 +2 as
// a real (std at frame +80, fcfid) compared with +24: kind 1 with +20 not
// below 0.0 (`blt`: NaN counts as not below) and kind 0 with +20 below
// 0.0 set bit (s16 +0) when key > +24 (`ble`), the other two when key <
// +24 (`bge`); bit = slw(1, s16 +0) (0x20 gives 0). __savegprlr_29 and
// the 128-byte frame recorded. Declines when the animation is 0 (the
// original reads its +48 at address 48) (name unconfirmed).
H3_REPLACE_STORES(820E0278, animation_channel_event_mask_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t channel = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 128;
    int32_t kind = ctx.r4.s32;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    memory.Store16(channel + 46, 0);
    if (memory.Load8(channel + 17) == 0 || memory.Load32(channel + 0) == 0xFFFFFFFF || memory.Load16(channel + 10) >= 0x8000)
        return channel;
    if (((memory.Load16(channel + 12) >> 7) & 1) != 0)
        return channel;
    uint32_t animation = DominantAnimationCall(memory, frame, 0x820E02EC, channel);
    if (kind != 1 && kind != 0)
        return animation;
    if (animation == 0)
        return std::nullopt;
    double threshold = double(memory.LoadFloat(channel + 24));
    bool negative = double(memory.LoadFloat(channel + 20)) < double(objects::LoadFloat(0x8202251C));
    bool above = (kind == 1) != negative;
    uint32_t mask = kind == 1 ? channel + 46 : channel + 48;
    int32_t count = memory.Load32(animation + 48) != 0 ? int32_t(memory.Load32(animation + 44)) : 0;
    if (count <= 0)
        return animation;
    if (count > 0x10000)
        return std::nullopt;
    for (uint32_t i = 0; i < uint32_t(count); i++)
    {
        uint32_t key = memory.Load32(animation + 48) + 4 * i;
        int64_t value = S16(memory.Load16(key + 2));
        cseries::StoreRegister(memory, frame + 80, uint64_t(value));
        double real = double(float(double(value)));
        bool set = above ? real > threshold : real < threshold;
        if (!set)
            continue;
        uint32_t shift = uint32_t(S16(memory.Load16(key + 0)));
        uint32_t bit = (shift & 0x20) != 0 ? 0 : 1u << (shift & 0x1F);
        memory.Store16(mask, uint16_t(bit | memory.Load16(mask)));
    }
    return animation;
})

// animation_channel_check_last_frame(r3 channel) -> the channel's
// animation: u16 +12 &= 0xFFFD; u16 +10 below 0x8000 -> animation =
// animation_graph_get_animation(the tag of +0, +8) (its frame below ours);
// frames = s16 +16 - 1 (std at frame +80, fcfid); not above +24 (`bgt`:
// NaN sets) -> byte +50 |= 2, then u16 +12 bit 1 clear -> |= 4, else &=
// 0xFB. LR, r31 and the 112-byte frame recorded. Declines when there's no
// animation (the original reads address 16) (name unconfirmed).
H3_REPLACE_STORES(822FA840, animation_channel_check_last_frame, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t channel = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t flags = memory.Load16(channel + 12);
    uint32_t index = memory.Load16(channel + 10);
    memory.Store16(channel + 12, uint16_t(flags & 0xFFFD));
    uint32_t animation = 0;
    if (index < 0x8000)
    {
        uint32_t graph = TagAddress(memory, memory.Load32(channel + 0));
        animation = AnimationGetCall(memory, frame, 0x822FA890, graph, memory.Load32(channel + 8));
    }
    if (animation == 0)
        return std::nullopt;
    int64_t frames = int64_t(S16(memory.Load16(animation + 16)) - 1);
    cseries::StoreRegister(memory, frame + 80, uint64_t(frames));
    double last = double(float(double(frames)));
    if (last > double(memory.LoadFloat(channel + 24)))
        return animation;
    memory.Store8(channel + 50, uint8_t(memory.Load8(channel + 50) | 2));
    if (((memory.Load16(channel + 12) >> 1) & 1) == 0)
        memory.Store8(channel + 50, uint8_t(memory.Load8(channel + 50) | 4));
    else
        memory.Store8(channel + 50, uint8_t(memory.Load8(channel + 50) & 0xFB));
    return animation;
})

namespace
{
    // animation_pick_next_random's body (82101FD0) at sp with return
    // address lr and r27 .. r31 (64 bits, saved) as the caller holds them
    // at the bl: what it records and returns (r3 = out).
    std::optional<uint32_t> PickNextRandom(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr,
        const uint64_t saved[5], uint32_t out, uint32_t graph, uint32_t id, uint32_t flag)
    {
        // lis -32254 + 8700 = 0x820221FC (1.0); lis -32256 + 2868 = 0x82000B34
        // (1/65535); lis -32130 + 13896 = 0x827E3648 (a global seed).
        constexpr uint32_t kRealOne = 0x820221FC;
        constexpr uint32_t kRealInverse65535 = 0x82000B34;
        constexpr uint32_t kTlsSeed = 700;
        uint32_t frame = sp - 144;
        for (int n = 27; n <= 31; n++)
            cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), saved[n - 27]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        auto storeHalves = [&](uint32_t at, uint32_t value) {
            memory.Store16(at, uint16_t(value >> 16));
            memory.Store16(at + 2, uint16_t(value));
        };
        auto finish = [&](uint32_t value) -> std::optional<uint32_t> {
            memory.Store32(out, value);
            return out;
        };
        storeHalves(frame + 180, id);
        if (S16(memory.Load16(frame + 182)) < 0)
            return finish(id);
        std::optional<uint32_t> events = FrameEventsCall(memory, frame, 0x8210200C, graph, id);
        if (!events)
            return std::nullopt;
        if (*events == 0)
            return finish(id);
        int32_t inheritance = S16(memory.Load16(frame + 180));
        uint32_t source = graph;
        if (inheritance != -1)
        {
            source = 0;
            if (inheritance < int32_t(memory.Load32(graph + 128)))
            {
                uint32_t datum = memory.Load32(uint32_t(inheritance) * 48 + memory.Load32(graph + 132) + 12);
                if (datum != 0xFFFFFFFF)
                    source = TagAddress(memory, datum);
            }
        }
        storeHalves(frame + 80, id);
        events = FrameEventsCall(memory, frame, 0x82102084, graph, id);
        if (!events)
            return std::nullopt;
        if (*events != 0)
        {
            uint32_t animation = AnimationGetCall(memory, frame, 0x8210209C, graph, id);
            if (animation == 0)
                return std::nullopt;
            uint32_t next = memory.Load16(animation + 36);
            if (next != 0xFFFF)
                memory.Store16(frame + 82, uint16_t(next));
        }
        auto animationAt = [&](int32_t index) -> uint32_t {
            if (index == -1 || source == 0)
                return 0;
            return memory.Load32(source + 84) + uint32_t(index) * 136;
        };
        int32_t index = S16(memory.Load16(frame + 82));
        uint32_t current = memory.Load32(frame + 80);
        storeHalves(frame + 180, current);
        uint32_t animation = animationAt(index);
        if (animation == 0)
            return std::nullopt;
        if (!(double(memory.LoadFloat(animation + 4)) < double(objects::LoadFloat(kRealOne))))
            return finish(current);
        uint32_t seedAt = (flag & 0xFF) != 0 ? objects::TlsSlot(ctx, kTlsSeed) : h3::hooks::LocalRandomSeedAddress();  // the shared one, a thread's own off the main thread in film mode
        uint32_t seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        memory.Store32(seedAt, seed);
        uint32_t random = seed >> 16;
        storeHalves(frame + 80, 0);
        memory.Store32(frame + 84, random);
        double r = double(float(double(float(double(random))) * double(objects::LoadFloat(kRealInverse65535))));
        if (memory.Load16(animation + 38) == 0xFFFF)
            return finish(current);
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > 0x10000)
                return std::nullopt;
            if (!(r > double(memory.LoadFloat(animation + 4))))
                break;
            uint32_t next = memory.Load16(animation + 38);
            memory.Store16(frame + 182, uint16_t(next));
            animation = animationAt(S16(next));
            if (animation == 0)
                return std::nullopt;
            if (memory.Load16(animation + 38) == 0xFFFF)
                break;
        }
        return finish(memory.Load32(frame + 180));
    }
}

// animation_pick_next_random(r3 out, r4 graph, r5 id, r6 flag byte) -> r3:
// *out = the id picked. stw id at frame +180 (our caller's +36, recorded
// as halves: sth's follow); a negative low half or no frame events
// (821021D0, its frames below ours) -> *out = id. Else the id's graph
// (inheritance list by the s16 high half; 0 when past +128 or NONE);
// frame +80 = id (halves); has frame events again -> 822FC408's animation
// +36 u16 (not 0xFFFF) into frame +82; current = frame +80 (+180 too); its
// animation (graph +84 + 136 low, s16) +4 not below 1.0 (`bge`) -> *out =
// current. Else r = the high half of a seed advanced x 0x19660D +
// 0x3C6EF35F (TLS 700's for the flag, else 0x827E3648), std at frame
// +80, x 1/65535 (0x82000B34); then while the animation's u16 +38 isn't
// 0xFFFF and r > its +4 (`ble`: NaN stops), sth +38 at frame +182 and step
// to that animation; *out = frame +180. __savegprlr_27 and the 144-byte
// frame recorded. Declines where the original reads through 0 (name
// unconfirmed).
H3_REPLACE_STORES(82101FD0, animation_pick_next_random, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    const uint64_t saved[5] = { ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return PickNextRandom(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
})

namespace
{
    // animation_pick_next_random_for's body (82101F40) at sp with return
    // address lr and r27 .. r31 (64 bits) as the caller holds them at the
    // bl; outRegister is r3 (64 bits: its r31 when it calls 82101FD0).
    // Returns its r3 (out).
    std::optional<uint32_t> PickNextRandomFor(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr,
        const uint64_t saved[5], uint64_t outRegister, uint32_t record, uint32_t id)
    {
        uint32_t out = uint32_t(outRegister), frame = sp - 112;
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 16, saved[4]);
        memory.Store32(frame, sp);
        memory.Store32(sp + 36, id);
        int32_t low = S16(memory.Load16(sp + 38));
        memory.Store16(out + 0, uint16_t(id >> 16));
        memory.Store16(out + 2, uint16_t(id));
        if (low < 0)
            return out;
        uint32_t graph = TagAddress(memory, memory.Load32(record + 124));
        if (graph == 0)
            return out;
        uint32_t flag = (memory.Load16(record + 128) >> 1) & 1;
        const uint64_t inner[5] = { saved[0], saved[1], saved[2], saved[3], outRegister };
        std::optional<uint32_t> picked = PickNextRandom(memory, ctx, frame, 0x82101FA4, inner, frame + 80, graph, id, flag);
        if (!picked)
            return std::nullopt;
        uint16_t high = memory.Load16(*picked + 0), half = memory.Load16(*picked + 2);
        memory.Store16(out + 0, high);
        memory.Store16(out + 2, half);
        return out;
    }
}

// animation_pick_next_random_for(r3 out, r4 record, r5 id) -> r3: stw id
// at our caller's +36 (frame +148) and to out (recorded as halves: sth's
// follow); a non-negative low half and a graph (the tag of record +124)
// -> animation_pick_next_random(frame +80, the graph, id, u16 +128 bit
// 1) (inlined with its frames, LR 0x82101FA4, r31 = out), out's halves =
// frame +80 / +82. LR, r31 and the 112-byte frame recorded
// (PickNextRandomFor; name unconfirmed).
H3_REPLACE_STORES(82101F40, animation_pick_next_random_for, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    const uint64_t saved[5] = { ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return PickNextRandomFor(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u64, ctx.r4.u32, ctx.r5.u32);
})

namespace
{
    // animation_channel_set_animation (820ED968) as its original runs at sp
    // with return address lr and r30 / r31 as the caller holds them: LR,
    // r30 / r31 and the 112-byte back chain; channel +0 / +4 NONE, u16 +8 /
    // +10 0xFFFF, u16 +12 / byte +14 0; a source with a graph (not NONE or
    // 0) and an index below 0x8000 -> its +0, u16 +8 / +10 / +12, +4, byte
    // +14 (the listing's order); +4 NONE (re-read) with an index below
    // 0x8000 -> animation_graph_get_animation(the graph's tag, +8)
    // (AnimationGetCall, LR 0x820EDA30), found -> +4 = its first word.
    // Returns the playing byte (+17, +0 not NONE, u16 +10 below 0x8000);
    // nullopt for a graph datum without a tag (the original reads low
    // memory).
    std::optional<uint32_t> SetAnimationCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint64_t r30, uint64_t r31,
        uint32_t channel, uint32_t source)
    {
        uint32_t frame = sp - 112;
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(frame, sp);
        memory.Store32(channel + 0, 0xFFFFFFFF);
        memory.Store32(channel + 4, 0xFFFFFFFF);
        memory.Store16(channel + 8, 0xFFFF);
        memory.Store16(channel + 10, 0xFFFF);
        memory.Store16(channel + 12, 0);
        memory.Store8(channel + 14, 0);
        if (source != 0)
        {
            uint32_t graph = memory.Load32(source + 0);
            if (graph != 0xFFFFFFFF && graph != 0 && memory.Load16(source + 10) < 0x8000)
            {
                memory.Store32(channel + 0, graph);
                memory.Store16(channel + 8, memory.Load16(source + 8));
                memory.Store16(channel + 10, memory.Load16(source + 10));
                memory.Store16(channel + 12, memory.Load16(source + 12));
                memory.Store32(channel + 4, memory.Load32(source + 4));
                uint8_t byte14 = memory.Load8(source + 14);
                uint32_t word4 = memory.Load32(channel + 4);
                memory.Store8(channel + 14, byte14);
                if (word4 == 0xFFFFFFFF && memory.Load16(channel + 10) < 0x8000)
                {
                    uint32_t tag = TagAddress(memory, memory.Load32(channel + 0));
                    if (tag == 0)
                        return std::nullopt;
                    uint32_t animation = AnimationGetCall(memory, frame, 0x820EDA30, tag, memory.Load32(channel + 8));
                    if (animation != 0)
                        memory.Store32(channel + 4, memory.Load32(animation));
                }
            }
        }
        bool playing = memory.Load8(channel + 17) != 0 && memory.Load32(channel + 0) != 0xFFFFFFFF && memory.Load16(channel + 10) < 0x8000;
        return playing ? 1u : 0u;
    }
}

// animation_channel_start(r3 record, r4 channel, r5 description) -> 1 when
// the channel plays: record +124 not NONE and the description's index (u16
// +10) below 0x8000 -> u16 +12 bit 4 -> animation_pick_next_random_for(
// frame +80, record, +8) (82101F40, PickNextRandomFor, LR 0x821216B0, r26
// / r27 = 0, r28 = -1, r29 .. r31 = r3, r5, r4) and its halves back to +8
// / +10; bit 2 -> +16 = 0.0; description +0 = record +124; the channel
// reset (+0 / +4 NONE, u16 +8 / +10 0xFFFF, u16 +12 / byte +14 0, +20 =
// 0.0), animation_channel_set_animation(channel, description) (820ED968,
// SetAnimationCall, LR 0x82121708) set -> channel +20 = description +16;
// playing (byte +17, +0 not NONE, u16 +10 below 0x8000) -> 1. Otherwise
// the channel reset again and 0. __savegprlr_26 and the 144-byte frame
// recorded (name unconfirmed).
H3_REPLACE_STORES(82121648, animation_channel_start, {
    // lis -32254 + 9500 = 0x8202251C (0.0).
    constexpr uint32_t kRealZero = 0x8202251C;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, channel = ctx.r4.u32, description = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (int n = 26; n <= 31; n++)
        cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), saved[n - 26]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    auto reset = [&] {
        memory.Store32(channel + 0, 0xFFFFFFFF);
        memory.Store32(channel + 4, 0xFFFFFFFF);
        memory.Store16(channel + 8, 0xFFFF);
        memory.Store16(channel + 10, 0xFFFF);
        memory.Store16(channel + 12, 0);
        memory.Store8(channel + 14, 0);
        memory.Store32(channel + 20, zero);
    };
    uint32_t playing = 0;
    if (memory.Load32(record + 124) != 0xFFFFFFFF && memory.Load16(description + 10) < 0x8000)
    {
        uint64_t frameRegister = (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | frame;
        if (((memory.Load16(description + 12) >> 4) & 1) != 0)
        {
            // r27 .. r31 at the bl: 0, -1, record, description, channel.
            const uint64_t callerSaved[5] = { 0, ~0ull, ctx.r3.u64, ctx.r5.u64, ctx.r4.u64 };
            std::optional<uint32_t> out = PickNextRandomFor(memory, ctx, frame, 0x821216B0, callerSaved, frameRegister + 80, record,
                memory.Load32(description + 8));
            if (!out)
                return std::nullopt;
            uint16_t high = memory.Load16(*out + 0);
            memory.Store16(description + 8, high);
            uint16_t low = memory.Load16(*out + 2);
            memory.Store16(description + 10, low);
        }
        if (((memory.Load16(description + 12) >> 2) & 1) != 0)
            memory.Store32(description + 16, zero);
        memory.Store32(description + 0, memory.Load32(record + 124));
        reset();
        std::optional<uint32_t> set = SetAnimationCall(memory, frame, 0x82121708, ctx.r5.u64, ctx.r4.u64, channel, description);
        if (!set)
            return std::nullopt;
        if (*set != 0)
            memory.Store32(channel + 20, objects::FloatRegisterBits(memory.Load32(description + 16)));
        if (memory.Load8(channel + 17) != 0 && memory.Load32(channel + 0) != 0xFFFFFFFF && memory.Load16(channel + 10) < 0x8000)
            playing = 1;
    }
    if (playing == 0)
        reset();
    return playing;
})

// animation_record_pick_next_all(r3 record, r4 state) -> the frame's
// handle (frame +80) after a pick, else r3 as it came: with u16 +12 bit 4
// of the state, its animations +8, +28 and +32 (u16 +2 of each below
// 0x8000) become animation_pick_next_random_for's picks for the record.
// __savegprlr_29 and the 128-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82102A20, animation_record_pick_next_all, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, record = ctx.r3.u32, state = ctx.r4.u32, result = record;
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    if ((memory.Load16(state + 12) & 0x10) == 0)
        return result;
    uint64_t out = (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | (frame + 80);
    const uint32_t offsets[] = { 8, 28, 32 };
    for (uint32_t i = 0; i < 3; i++)
    {
        uint32_t at = state + offsets[i];
        if (memory.Load16(at + 2) >= 0x8000)
            continue;
        // r29 = the record, r30 the count left, r31 the state's cursor.
        const uint64_t saved[5] = { ctx.r27.u64, ctx.r28.u64, ctx.r3.u64, i == 0 ? ctx.r30.u64 : uint64_t(3 - i),
            i == 0 ? ctx.r4.u64 : ctx.r4.u64 + offsets[i] };
        std::optional<uint32_t> picked =
            PickNextRandomFor(memory, ctx, frame, i == 0 ? 0x82102A64 : 0x82102A98, saved, out, record, memory.Load32(at));
        if (!picked)
            return std::nullopt;
        result = *picked;
        memory.Store16(at, memory.Load16(result));
        memory.Store16(at + 2, memory.Load16(result + 2));
    }
    return result;
})
