// Finding animations: which one plays, what happens in it at which moment, and which one comes after it.
//
// An animation is named by two numbers: in which graph (-1 is the object's own, else one it inherits from), and which one
// in there. There can be several versions of an animation, one after the other in a chain, each with how likely it is; the
// game picks one at random. A "channel" is what plays one animation.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is

    int32_t S16(uint32_t value) { return int16_t(uint16_t(value)); }

    // Where a tag is in memory. The lower 16 bits of a datum say which tag it is
    uint32_t TagAddress(const StoreOverlay& memory, uint32_t datum)
    {
        // The table has 8 bytes for each tag; its address is at +4
        return memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x0007FFF8) + 4);
    }

    // Finds an animation by its number: the upper half says in which file (-1 this one, or else one that it is
    // based on), the lower half which one. The original leaves the number on the stack; so do we
    void AnimationFind(StoreOverlay& memory, uint32_t sp, uint32_t graph, uint32_t id, uint32_t out)
    {
        // The original leaves it on the stack; so do we
        memory.Store32(sp + 28, id);
        uint32_t found = 0;
        int32_t animation = S16(memory.Load16(sp + 30));
        if (animation >= 0)
        {
            // In which graph? -1 is this one
            int32_t inheritance = S16(memory.Load16(sp + 28));
            uint32_t source = graph;
            if (inheritance != -1)
            {
                source = 0;
                if (inheritance < int32_t(memory.Load32(graph + 128)))
                {
                    // 48 bytes for each graph it inherits from
                    uint32_t datum = memory.Load32(uint32_t(inheritance) * 48 + memory.Load32(graph + 132) + 12);
                    if (datum != 0xFFFFFFFF)
                        source = TagAddress(memory, datum);
                }
            }
            if (source != 0)
                // 136 bytes for each animation
                found = memory.Load32(source + 84) + uint32_t(animation) * 136;
        }
        memory.Store32(out, found);
    }

    // The same through another function (animation_graph_get_animation), which leaves some registers on the stack as
    // well
    uint32_t AnimationGetCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t graph, uint32_t id)
    {
        uint32_t frame = sp - 96;
        memory.Store32(sp - 8, lr);
        // What the original function leaves on the stack
        memory.Store32(frame, sp);
        memory.Store32(frame + 124, id);
        int32_t animation = S16(memory.Load16(frame + 126));
        memory.Store32(frame + 80, 0);
        if (animation < 0)
            return 0;
        AnimationFind(memory, frame, graph, id, frame + 80);
        return memory.Load32(frame + 80);
    }

    // Which of up to three animations that are mixed counts most: the one with the greatest weight. The weights
    // together are 8192. (The code of animation_blend_get_dominant_id)
    void DominantId(StoreOverlay& memory, uint32_t out, uint32_t blend)
    {
        // Up to three animations are mixed. Together they weigh 8192: the first one has what the others leave
        uint32_t firstIndex = memory.Load16(blend + 34);
        uint16_t baseLow = memory.Load16(blend + 10);
        uint16_t baseHigh = memory.Load16(blend + 8);
        memory.Store16(out + 2, baseLow);
        memory.Store16(out, baseHigh);
        int32_t baseWeight = 8192;
        uint32_t chosen = 0;
        // The second one
        if (firstIndex < 0x8000 && S16(memory.Load16(blend + 40)) > 0)
        {
            chosen = memory.Load16(blend + 40);
            baseWeight = S16(uint32_t(8192 - S16(chosen)));
            uint16_t high = memory.Load16(blend + 32);
            uint16_t low = memory.Load16(blend + 34);
            memory.Store16(out, high);
            memory.Store16(out + 2, low);
        }
        // The third one, if it weighs more than the second
        if (memory.Load16(blend + 38) < 0x8000 && S16(memory.Load16(blend + 42)) > S16(chosen))
        {
            chosen = memory.Load16(blend + 42);
            baseWeight = S16(uint32_t(baseWeight) - chosen);
            uint16_t high = memory.Load16(blend + 36);
            uint16_t low = memory.Load16(blend + 38);
            memory.Store16(out, high);
            memory.Store16(out + 2, low);
        }
        // And the first one, if it weighs more than that
        if (S16(uint32_t(baseWeight)) > S16(chosen))
        {
            uint16_t high = memory.Load16(blend + 8);
            uint16_t low = memory.Load16(blend + 10);
            memory.Store16(out, high);
            memory.Store16(out + 2, low);
        }
    }

    // And that animation itself. The original calls a function for this (animation_get_dominant_animation), which
    // leaves some registers on the stack; so do we
    uint32_t DominantAnimationCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t blend)
    {
        uint32_t frame = sp - 96;
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        // Which of them weighs the most?
        DominantId(memory, frame + 80, blend);
        if (S16(memory.Load16(frame + 82)) < 0)
            return 0;
        uint32_t graph = TagAddress(memory, memory.Load32(blend + 0));
        return AnimationGetCall(memory, frame, 0x82102304, graph, memory.Load32(frame + 80));
    }

    // Whether an animation has events (a step, a sound). The original calls a function for this, which leaves
    // some registers on the stack; so do we. No value when there is no such animation
    std::optional<uint32_t> FrameEventsCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t graph, uint32_t id)
    {
        uint32_t frame = sp - 96;
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        // The number is on the stack, as the original has it there; below 0 it means "none"
        memory.Store32(frame + 124, id);
        if (S16(memory.Load16(frame + 126)) < 0)
            return 0u;
        uint32_t animation = AnimationGetCall(memory, frame, 0x821021F8, graph, id);
        if (animation == 0)
            return std::nullopt;
        // Has it other versions, or is it one itself?
        return memory.Load16(animation + 36) != 0xFFFF || memory.Load16(animation + 38) != 0xFFFF ? 1u : 0u;
    }
}

// Notes what is still to come in an animation: which of its moments (a hit, a foot on the ground) aren't over yet.
//   In:  r3 channel {+20 speed, +24 where it is, +46 and +48 one bit for each kind of moment}; r4 1 what is still
//        to come,
//        0 what is over
//   Out: r3 is what the original leaves there
// (name unconfirmed)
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
    // No events yet
    memory.Store16(channel + 46, 0);
    // Nothing plays
    if (memory.Load8(channel + 17) == 0 || memory.Load32(channel + 0) == 0xFFFFFFFF || memory.Load16(channel + 10) >= 0x8000)
        return channel;
    if (((memory.Load16(channel + 12) >> 7) & 1) != 0)
        return channel;
    // When several are mixed, the one that weighs the most counts
    uint32_t animation = DominantAnimationCall(memory, frame, 0x820E02EC, channel);
    if (kind != 1 && kind != 0)
        return animation;
    if (animation == 0)
        return std::nullopt;
    double threshold = double(memory.LoadFloat(channel + 24));
    // Backwards? Then it is the other way round
    bool negative = double(memory.LoadFloat(channel + 20)) < double(objects::LoadFloat(0x8202251C));
    bool above = (kind == 1) != negative;
    uint32_t mask = kind == 1 ? channel + 46 : channel + 48;
    int32_t count = memory.Load32(animation + 48) != 0 ? int32_t(memory.Load32(animation + 44)) : 0;
    if (count <= 0)
        return animation;
    if (count > 0x10000)
        return std::nullopt;
    // 4 bytes each: kind, and at which picture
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
        // How the processor shifts: 32 places or more give 0
        uint32_t bit = (shift & 0x20) != 0 ? 0 : 1u << (shift & 0x1F);
        memory.Store16(mask, uint16_t(bit | memory.Load16(mask)));
    }
    return animation;
})

// Notes that an animation has come to its end.
//   In:  r3 channel {+12 flags, +24 where it is, +50 what has happened}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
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
    // How many pictures has it? The last one is one less, because they count from 0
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
    // Not there yet
    if (last > double(memory.LoadFloat(channel + 24)))
        return animation;
    memory.Store8(channel + 50, uint8_t(memory.Load8(channel + 50) | 2));
    // Over, and it doesn't begin again
    if (((memory.Load16(channel + 12) >> 1) & 1) == 0)
        memory.Store8(channel + 50, uint8_t(memory.Load8(channel + 50) | 4));
    else
        memory.Store8(channel + 50, uint8_t(memory.Load8(channel + 50) & 0xFB));
    return animation;
})

namespace
{
    // Chooses the next animation at random, by how often each shall come. The original calls a function for this
    // (animation_pick_next_random), which leaves some registers on the stack; so do we
    std::optional<uint32_t> PickNextRandom(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr,
        const uint64_t saved[5], uint32_t out, uint32_t graph, uint32_t id, uint32_t flag)
    {
        constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
        constexpr uint32_t kRealInverse65535 = 0x82000B34;  // 1 / 65535
        constexpr uint32_t kTlsSeed = 700;
        uint32_t frame = sp - 144;
        for (int n = 27; n <= 31; n++)
            // The original leaves its registers on the stack; so do we
            cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), saved[n - 27]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        // The id is stored as two halves: which graph, and which animation in it
        auto storeHalves = [&](uint32_t at, uint32_t value) {
            memory.Store16(at, uint16_t(value >> 16));
            memory.Store16(at + 2, uint16_t(value));
        };
        auto finish = [&](uint32_t value) -> std::optional<uint32_t> {
            memory.Store32(out, value);
            return out;
        };
        // No animation: give the id back as it is
        storeHalves(frame + 180, id);
        if (S16(memory.Load16(frame + 182)) < 0)
            return finish(id);
        // The list of moments ("events") in this animation, such as when a foot comes down
        std::optional<uint32_t> events = FrameEventsCall(memory, frame, 0x8210200C, graph, id);
        if (!events)
            return std::nullopt;
        // There is only one version
        if (*events == 0)
            return finish(id);
        // In which graph? -1 is this one
        int32_t inheritance = S16(memory.Load16(frame + 180));
        uint32_t source = graph;
        if (inheritance != -1)
        {
            source = 0;
            // Another graph, from which this one inherits
            if (inheritance < int32_t(memory.Load32(graph + 128)))
            {
                uint32_t datum = memory.Load32(uint32_t(inheritance) * 48 + memory.Load32(graph + 132) + 12);
                if (datum != 0xFFFFFFFF)
                    source = TagAddress(memory, datum);
            }
        }
        // Look there for the same animation
        storeHalves(frame + 80, id);
        events = FrameEventsCall(memory, frame, 0x82102084, graph, id);
        if (!events)
            return std::nullopt;
        if (*events != 0)
        {
            uint32_t animation = AnimationGetCall(memory, frame, 0x8210209C, graph, id);
            if (animation == 0)
                return std::nullopt;
            // Begin with the first version of the chain
            uint32_t next = memory.Load16(animation + 36);
            if (next != 0xFFFF)
                memory.Store16(frame + 82, uint16_t(next));
        }
        // Get an animation by its number (136 bytes each); -1 is none
        auto animationAt = [&](int32_t index) -> uint32_t {
            if (index == -1 || source == 0)
                return 0;
            return memory.Load32(source + 84) + uint32_t(index) * 136;
        };
        // Which one is it now?
        int32_t index = S16(memory.Load16(frame + 82));
        uint32_t current = memory.Load32(frame + 80);
        storeHalves(frame + 180, current);
        uint32_t animation = animationAt(index);
        if (animation == 0)
            return std::nullopt;
        // It is always this one
        if (!(double(memory.LoadFloat(animation + 4)) < double(objects::LoadFloat(kRealOne))))
            return finish(current);
        // Does it matter for the game (then every console has to pick the same one), or only for the eye?
        uint32_t seedAt = (flag & 0xFF) != 0 ? objects::TlsSlot(ctx, kTlsSeed) : h3::hooks::LocalRandomSeedAddress();  // the shared one, a thread's own off the main thread in film mode
        // The game's random step. The upper half is the number, 0 to 65535; make it 0 to 1
        uint32_t seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        memory.Store32(seedAt, seed);
        uint32_t random = seed >> 16;
        storeHalves(frame + 80, 0);
        memory.Store32(frame + 84, random);
        double r = double(float(double(float(double(random))) * double(objects::LoadFloat(kRealInverse65535))));
        if (memory.Load16(animation + 38) == 0xFFFF)
            return finish(current);
        // Each version has up to which number it is taken; go on until it fits
        for (uint32_t steps = 0;; steps++)
        {
            // A ring of versions that never ends: the original wouldn't come back from it
            if (steps > 0x10000)
                return std::nullopt;
            if (!(r > double(memory.LoadFloat(animation + 4))))
                break;
            // +38 is the number of the next version; 0xFFFF is the last one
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

// Picks one version of an animation at random. Each has how likely it is.
//   In:  r3 where to put it; r4 graph; r5 animation; r6 1 when it matters for the game
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82101FD0, animation_pick_next_random, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    const uint64_t saved[5] = { ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return PickNextRandom(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
})

namespace
{
    // The same for a channel. (The code of animation_pick_next_random_for)
    std::optional<uint32_t> PickNextRandomFor(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr,
        const uint64_t saved[5], uint64_t outRegister, uint32_t record, uint32_t id)
    {
        uint32_t out = uint32_t(outRegister), frame = sp - 112;
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 16, saved[4]);
        memory.Store32(frame, sp);
        memory.Store32(sp + 36, id);
        int32_t low = S16(memory.Load16(sp + 38));
        // Unless something better is found, it stays the same
        memory.Store16(out + 0, uint16_t(id >> 16));
        memory.Store16(out + 2, uint16_t(id));
        if (low < 0)
            return out;
        uint32_t graph = TagAddress(memory, memory.Load32(record + 124));
        if (graph == 0)
            return out;
        // Does it matter for the game?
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

// Picks one version of an animation at random, for an object's animations.
//   In:  r3 where to put it; r4 the object's animations {+124 graph, +128 flags}; r5 animation
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82101F40, animation_pick_next_random_for, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    const uint64_t saved[5] = { ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return PickNextRandomFor(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u64, ctx.r4.u32, ctx.r5.u32);
})

namespace
{
    // Lets a channel play an animation, or none. The original calls a function for this
    // (animation_channel_set_animation), which leaves some registers on the stack; so do we. Returns whether it
    // plays; no value when the file isn't there
    std::optional<uint32_t> SetAnimationCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint64_t r30, uint64_t r31,
        uint32_t channel, uint32_t source)
    {
        uint32_t frame = sp - 112;
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(frame, sp);
        // Nothing plays
        memory.Store32(channel + 0, 0xFFFFFFFF);
        memory.Store32(channel + 4, 0xFFFFFFFF);
        memory.Store16(channel + 8, 0xFFFF);
        memory.Store16(channel + 10, 0xFFFF);
        memory.Store16(channel + 12, 0);
        memory.Store8(channel + 14, 0);
        if (source != 0)
        {
            uint32_t graph = memory.Load32(source + 0);
            // Is there an animation to play?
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
                // Its name isn't known yet: look it up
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
        // Did that work?
        bool playing = memory.Load8(channel + 17) != 0 && memory.Load32(channel + 0) != 0xFFFFFFFF && memory.Load16(channel + 10) < 0x8000;
        return playing ? 1u : 0u;
    }
}

// Starts an animation on a channel.
//   In:  r3 the object's animations; r4 channel; r5 which one {+8 animation, +12 flags, +16 where to begin}
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82121648, animation_channel_start, {
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, channel = ctx.r4.u32, description = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (int n = 26; n <= 31; n++)
        // The original leaves its registers on the stack; so do we
        cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), saved[n - 26]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    // Nothing plays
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
    // Only if there is a graph and an animation to play
    if (memory.Load32(record + 124) != 0xFFFFFFFF && memory.Load16(description + 10) < 0x8000)
    {
        uint64_t frameRegister = (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | frame;
        // Any version of it is all right
        if (((memory.Load16(description + 12) >> 4) & 1) != 0)
        {
            // What these registers hold at the call: the function leaves them on the stack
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
        // From the beginning
        if (((memory.Load16(description + 12) >> 2) & 1) != 0)
            memory.Store32(description + 16, zero);
        memory.Store32(description + 0, memory.Load32(record + 124));
        reset();
        // Try it. A channel that isn't in use stays empty
        std::optional<uint32_t> set = SetAnimationCall(memory, frame, 0x82121708, ctx.r5.u64, ctx.r4.u64, channel, description);
        if (!set)
            return std::nullopt;
        // It plays: at which speed?
        if (*set != 0)
            memory.Store32(channel + 20, objects::FloatRegisterBits(memory.Load32(description + 16)));
        // Did it really take it?
        if (memory.Load8(channel + 17) != 0 && memory.Load32(channel + 0) != 0xFFFFFFFF && memory.Load16(channel + 10) < 0x8000)
            playing = 1;
    }
    if (playing == 0)
        reset();
    return playing;
})

// Picks new versions for all three animations that are mixed, when it begins again.
//   In:  r3 the object's animations; r4 channel {+8, +28, +32 animations, +12 flags}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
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
    // Only when any version is all right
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
        // Keep what was picked: 4 bytes, in two halves
        memory.Store16(at, memory.Load16(result));
        memory.Store16(at + 2, memory.Load16(result + 2));
    }
    return result;
})
