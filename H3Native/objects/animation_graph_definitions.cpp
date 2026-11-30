// Animation graph lookups, decompiled to read the host tag cache
// (docs/ROADMAP.md 6.3 milestone A; replace.h for the mechanism).
//
// An animation channel (game state, guest memory) names its animation as
// a graph tag datum (+0) and an animation id (+8: s16 inheritance index,
// -1 for the graph itself, then s16 animation index into that graph's
// Animations), and has a byte at +17 set while it plays one.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "memory.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

PPC_EXTERN_FUNC(sub_82088C60);

namespace
{
    namespace host = h3::native::tags::host;
    using h3::GuestRef;

    constexpr uint32_t kChannelGraph = 0;          // u32: animation graph ('jmad') datum
    constexpr uint32_t kChannelInheritance = 8;    // s16: inheritance list index, -1 = the graph itself
    constexpr uint32_t kChannelAnimation = 10;     // s16: animation index
    constexpr uint32_t kChannelActive = 17;        // u8: nonzero while an animation is set
    constexpr uint32_t kBlendScreenBytes = 0x1C;   // blend_screens_block_360
    constexpr uint32_t kBlendScreenParameters = 4; // Right Yaw Per Frame: the parameters after the label

    const host::model_animation_graph_v0_struct_definition* Graph(uint32_t datum)
    {
        const host::model_animation_graph_v0_tag* tag =
            h3::native::tags::TagBySlotOf<host::model_animation_graph_v0_tag>(datum & 0xFFFF);
        return tag ? &tag->model_animation_graph_v0 : nullptr;
    }
}

// animation_channel_get_blend_screen(r3 animation channel) -> guest
// address of the parameters of its animation's blend screen (Blend
// Screens[i] + 4: yaw and pitch per frame and frame counts), or 0 if the
// channel has no animation or the animation no blend screen. The original
// is this check plus a tail call of sub_820EDDC0 (graph tag, animation
// id), done here too.
H3_REPLACE_INT(820EDD58, animation_channel_get_blend_screen, {
    uint32_t channel = ctx.r3.u32;
    if (uint8_t(GuestRef<uint8_t>(channel + kChannelActive)) == 0)
        return 0u;
    uint32_t graphDatum = GuestRef<uint32_t>(channel + kChannelGraph);
    if (graphDatum == h3::native::objects::kNone)
        return 0u;
    int32_t animation = int16_t(uint16_t(GuestRef<uint16_t>(channel + kChannelAnimation)));
    if (animation < 0)
        return 0u;
    int32_t inheritance = int16_t(uint16_t(GuestRef<uint16_t>(channel + kChannelInheritance)));

    const host::model_animation_graph_v0_struct_definition* graph = Graph(graphDatum);
    if (!graph)
        return std::nullopt;
    if (inheritance != -1)
    {
        // An inherited graph; the original goes on with a null graph (and
        // reads near address 0) when there is none.
        const auto& inherited = graph->inheritance_list;
        if (inheritance < 0 || inheritance >= inherited.storedCount || inheritance >= inherited.count)
            return std::nullopt;
        uint32_t datum = inherited[inheritance].inherited_graph.datum;
        if (datum == h3::native::objects::kNone)
            return std::nullopt;
        graph = Graph(datum);
        if (!graph)
            return std::nullopt;
    }
    // No bounds check in the original.
    if (animation >= graph->animations.storedCount || animation >= graph->animations.count)
        return std::nullopt;
    int32_t blendScreen = graph->animations[animation].blend_screen_index;
    if (blendScreen == -1)
        return 0u;
    return graph->blend_screens.address + uint32_t(blendScreen) * kBlendScreenBytes + kBlendScreenParameters;
})

// object_animation_graph_has_mode(r3 object, r4 mode string id) -> bool:
// the object's animation manager (at the object data's s16 offset +336)
// has a graph (+124) whose Modes (sorted by Label) contain the label: the
// original's binary search (sub_820E8850), step for step, so an unsorted
// block answers the same (name unconfirmed).
H3_REPLACE_INT(820E8BF0, object_animation_graph_has_mode, {
    namespace objects = h3::native::objects;
    constexpr uint32_t kObjectAnimationOffset = 336;  // s16
    constexpr uint32_t kAnimationGraph = 124;         // 'jmad' datum
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t manager = data + uint32_t(int32_t(int16_t(GuestRef<uint16_t>(data + kObjectAnimationOffset))));
    uint32_t graph = objects::Load32(manager + kAnimationGraph);
    if (graph == objects::kNone)
        return 0u;
    const host::model_animation_graph_v0_tag* tag = h3::native::tags::TagBySlotOf<host::model_animation_graph_v0_tag>(graph & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& modes = tag->model_animation_graph_v0.modes;
    if (modes.storedCount != modes.count)
        return std::nullopt;
    int32_t key = int32_t(ctx.r4.u32);
    int32_t low = 0, high = modes.count - 1;
    bool last = false;
    while (!last && high >= low)
    {
        int32_t middle = (high + low) >> 1;
        last = high - low == 0;
        int32_t label = int32_t(modes[middle].label);
        if (label == key)
            return 1u;
        if (label > key)
            high = middle - 1;
        else
            low = middle + 1;
    }
    return 0u;
})

namespace
{
    namespace objects = h3::native::objects;

    // An animation found by FindAnimation: its host copy and guest address,
    // or {nullptr, 0} where the original finds none.
    struct AnimationRef
    {
        const host::animations_block_360* animation = nullptr;
        uint32_t address = 0;
        const host::model_animation_graph_v0_struct_definition* graph = nullptr;  // the graph it's in
    };
    constexpr uint32_t kAnimationBytes = 0x88;  // animations_block_360

    // sub_822FC408 / sub_820E0028: the animation an id names (high s16:
    // inheritance list index, -1 = the graph itself; low s16: animation
    // index) in the graph in this tag table slot (no salt or group check).
    // None for a negative animation index, an inheritance index past the
    // list, or an inherited graph that is NONE or an empty slot. nullopt
    // where the original reads through null or past a block (no bounds
    // check on the animation index).
    std::optional<AnimationRef> FindAnimation(uint32_t graphDatum, uint32_t id)
    {
        int32_t animation = int16_t(uint16_t(id));
        if (animation < 0)
            return AnimationRef{};
        const host::model_animation_graph_v0_struct_definition* graph = Graph(graphDatum);
        if (!graph)
            return std::nullopt;
        int32_t inheritance = int16_t(uint16_t(id >> 16));
        if (inheritance != -1)
        {
            const auto& inherited = graph->inheritance_list;
            if (inheritance >= inherited.storedCount)
                return AnimationRef{};
            if (inheritance < 0 || inheritance >= inherited.count)
                return std::nullopt;
            uint32_t datum = inherited[inheritance].inherited_graph.datum;
            if (datum == objects::kNone || objects::RawTagAddress(datum) == 0)
                return AnimationRef{};
            graph = Graph(datum);
            if (!graph)
                return std::nullopt;
        }
        const auto& animations = graph->animations;
        if (animation >= animations.storedCount || animation >= animations.count)
            return std::nullopt;
        return AnimationRef{ &animations[animation], animations.address + uint32_t(animation) * kAnimationBytes, graph };
    }

    // The animation a channel plays, for the channel getters below: none
    // (nullptr) when the channel isn't active, has no graph or a negative
    // animation index (they return their default then); nullopt when the
    // original would read through null (no animation found) or can't be
    // answered.
    std::optional<const host::animations_block_360*> ChannelAnimation(uint32_t channel)
    {
        if (objects::Load8(channel + kChannelActive) == 0 || objects::Load32(channel + kChannelGraph) == objects::kNone ||
            objects::Load16(channel + kChannelAnimation) >= 0x8000)
            return nullptr;
        std::optional<AnimationRef> found =
            FindAnimation(objects::Load32(channel + kChannelGraph), objects::Load32(channel + kChannelInheritance));
        if (!found || !found->animation)
            return std::nullopt;
        return found->animation;
    }

    constexpr uint32_t kChannelFrame = 20;     // real: current frame (probably)
    constexpr uint32_t kChannelFrame24 = 24;   // real: a frame position (name unknown)
    // Read-only reals the originals load.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealSecondsPerTick = 0x8202AED4;  // frame -> seconds (1/30 probably)
    constexpr uint32_t kRealMinimumRate = 0x8202490C;
    constexpr uint32_t kRealRateScale = 0x8202AF7C;
    constexpr uint32_t kRealNoKeyframe = 0x82032938;

    // Frame event type 0: primary keyframe.
    constexpr uint16_t kFrameEventPrimaryKeyframe = 0;
}

// animation_channel_get_length_seconds(r3 channel) -> real: its
// animation's Frame Count times a read-only real (seconds per frame,
// probably); 0 when the channel plays nothing (name unconfirmed).
H3_REPLACE_FLOAT(822FBE70, animation_channel_get_length_seconds, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    if (!*animation)
        return objects::LoadFloat(kRealZero);
    return float((*animation)->frame_count) * objects::LoadFloat(kRealSecondsPerTick);
})

// animation_channel_get_frames_remaining(r3 channel) -> real: its
// animation's last frame (Frame Count - 1) minus the channel's real at
// +24; 0 when the channel plays nothing (name unconfirmed).
H3_REPLACE_FLOAT(822FBA78, animation_channel_get_frames_remaining, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    if (!*animation)
        return objects::LoadFloat(kRealZero);
    return float(int32_t((*animation)->frame_count) - 1) - objects::LoadFloat(ctx.r3.u32 + kChannelFrame24);
})

// animation_channel_get_duration(r3 channel) -> real: its animation's
// Frame Count divided by the channel's rate (+20, scaled by a read-only
// real, at least another); 0 when the channel plays nothing (name
// unconfirmed).
H3_REPLACE_FLOAT(822FB998, animation_channel_get_duration, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    if (!*animation)
        return objects::LoadFloat(kRealZero);
    float rate = objects::LoadFloat(ctx.r3.u32 + kChannelFrame) * objects::LoadFloat(kRealRateScale);
    float minimum = objects::LoadFloat(kRealMinimumRate);
    if (!(rate > minimum))
        rate = minimum;
    return float((*animation)->frame_count) / rate;
})

// animation_channel_get_progress(r3 channel) -> real: the channel's frame
// (+20) over its animation's Frame Count, clamped to [0, 1] (0 for a
// count not above 0, NaN, or no animation) (name unconfirmed).
H3_REPLACE_FLOAT(822FCE78, animation_channel_get_progress, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    float zero = objects::LoadFloat(kRealZero);
    if (!*animation)
        return zero;
    float count = float((*animation)->frame_count);
    if (!(count > zero))
        return zero;
    float progress = objects::LoadFloat(ctx.r3.u32 + kChannelFrame) / count;
    if (!(progress > zero))
        return zero;
    float one = objects::LoadFloat(kRealOne);
    return progress >= one ? one : progress;
})

// animation_channel_get_primary_keyframe_time(r3 channel) -> real: the
// frame of its animation's first Primary Keyframe frame event times the
// seconds-per-frame real; a read-only default when there is none (or a
// frame of -1) or the channel plays nothing (name unconfirmed).
H3_REPLACE_FLOAT(822FB898, animation_channel_get_primary_keyframe_time, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    float none = objects::LoadFloat(kRealNoKeyframe);
    if (!*animation)
        return none;
    const auto& events = (*animation)->frame_events;
    if (events.storedCount > 0 && events.count != events.storedCount)
        return std::nullopt;
    int32_t frame = -1;
    for (const auto& event : events)
        if (uint16_t(event.type) == kFrameEventPrimaryKeyframe)
        {
            frame = event.frame;
            break;
        }
    if (frame == -1)
        return none;
    return float(frame) * objects::LoadFloat(kRealSecondsPerTick);
})

// animation_channel_lacks_playback_flag_1(r3 channel) -> bool: its
// animation doesn't have Playback Flags bit 1; true when the channel
// plays nothing (name unconfirmed).
H3_REPLACE_INT(822FBC10, animation_channel_lacks_playback_flag_1, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    if (!*animation)
        return 1u;
    return ((*animation)->playback_flags & 2) ? 0u : 1u;
})

namespace
{
    // An animation manager (or similar) blends up to three animation
    // ids: the base one (+8) and two with s16 weights out of 8192.
    constexpr uint32_t kBlendBaseId = 8;
    constexpr uint32_t kBlendFirstId = 32;
    constexpr uint32_t kBlendSecondId = 36;
    constexpr uint32_t kBlendFirstWeight = 40;
    constexpr uint32_t kBlendSecondWeight = 42;

    // sub_820E00E8: the id with the largest weight (the base one's is 8192
    // minus the others'); an id whose animation index half is >= 0x8000
    // (negative) is skipped, ties keep the earlier.
    uint32_t DominantAnimationId(uint32_t blend)
    {
        uint32_t chosen = objects::Load32(blend + kBlendBaseId);
        int32_t weight = 0;
        int32_t baseWeight = 8192;
        if (objects::Load16(blend + kBlendFirstId + 2) < 0x8000)
        {
            int32_t first = objects::LoadS16(blend + kBlendFirstWeight);
            if (first > 0)
            {
                chosen = objects::Load32(blend + kBlendFirstId);
                weight = first;
                baseWeight = int16_t(8192 - first);
            }
        }
        if (objects::Load16(blend + kBlendSecondId + 2) < 0x8000)
        {
            int32_t second = objects::LoadS16(blend + kBlendSecondWeight);
            if (second > weight)
            {
                chosen = objects::Load32(blend + kBlendSecondId);
                weight = second;
                baseWeight = int16_t(baseWeight - second);
            }
        }
        if (baseWeight > weight)
            chosen = objects::Load32(blend + kBlendBaseId);
        return chosen;
    }
}

// animation_get_dominant_animation(r3 blend state: +0 graph datum) ->
// guest address of the animation (Animations element) with the largest
// blend weight, or 0 if its index is negative or it isn't found (name
// unconfirmed).
H3_REPLACE_INT(821022B8, animation_get_dominant_animation, {
    uint32_t id = DominantAnimationId(ctx.r3.u32);
    if (int16_t(uint16_t(id)) < 0)
        return 0u;
    std::optional<AnimationRef> found = FindAnimation(objects::Load32(ctx.r3.u32 + kChannelGraph), id);
    if (!found)
        return std::nullopt;
    return found->address;
})

// object_animation_has_playback_flag(r3 object, r4 flag bit) -> bool:
// the animation of the object's animation manager's first channel (at
// the manager's start), or of a second channel the manager's kind
// (+116, 0-2) places, has the Playback Flags bit (slw: 32-63 test
// nothing) (name unconfirmed).
H3_REPLACE_INT(820DBDC8, object_animation_has_playback_flag, {
    constexpr uint32_t kObjectAnimationOffset = 336;  // s16
    constexpr uint32_t kManagerKind = 116;
    constexpr uint32_t kManagerKinds = 0x8279D458;    // 300 bytes each: +28 the second channel's offset
    constexpr uint32_t kManagerKindBytes = 300;
    constexpr uint32_t kKindSecondOffset = 28;
    constexpr uint32_t kSecondChannel = 176;
    uint32_t bit = objects::ShiftBit(ctx.r4.u32);
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t manager = data + uint32_t(int32_t(objects::LoadS16(data + kObjectAnimationOffset)));
    // A channel's animation has the bit (false for no animation).
    auto has = [&](uint32_t channel) -> std::optional<bool> {
        if (objects::Load16(channel + kChannelAnimation) >= 0x8000)
            return false;
        std::optional<AnimationRef> found =
            FindAnimation(objects::Load32(channel + kChannelGraph), objects::Load32(channel + kChannelInheritance));
        if (!found)
            return std::nullopt;
        return found->animation && (found->animation->playback_flags & bit) != 0;
    };
    std::optional<bool> first = has(manager);
    if (!first)
        return std::nullopt;
    uint32_t kind = objects::Load32(manager + kManagerKind);
    if (kind > 2)
        return std::nullopt;  // the original reads address 28
    uint32_t offset = objects::Load32(kManagerKinds + kind * kManagerKindBytes + kKindSecondOffset);
    std::optional<bool> second = has(manager + offset + kSecondChannel);
    if (!second)
        return std::nullopt;
    return *first || *second ? 1u : 0u;
})

namespace
{
    // sub_8210A9F8 (on the graph's datum instead of its tag data): whether
    // the animation an id names has its data in its resource: its Resource
    // Group's resource (sub_82088C60, guest memory), member Resource
    // Group Member Index (48 bytes each), s16 at +14 not 0. nullopt where
    // the original reads through null (no animation, group -1).
    std::optional<bool> AnimationHasResourceData(PPCContext& ctx, uint8_t* base, uint32_t graphDatum, uint32_t id)
    {
        constexpr uint32_t kResourceGroupBytes = 12;
        constexpr uint32_t kResourceGroupHandle = 4;
        constexpr uint32_t kResourceMembers = 4;
        constexpr uint32_t kResourceMemberBytes = 48;
        constexpr uint32_t kResourceMemberFrames = 14;  // s16 (name unknown)
        std::optional<AnimationRef> found = FindAnimation(graphDatum, id);
        if (!found || !found->animation)
            return std::nullopt;
        int32_t group = found->animation->resource_group_index;
        int32_t member = found->animation->resource_group_member_index;
        const auto& groups = found->graph->tag_resource_groups;
        if (group < 0 || group >= groups.storedCount || group >= groups.count)
            return std::nullopt;
        uint32_t resource = h3::native::Call(ctx, base, sub_82088C60,
            groups.address + uint32_t(group) * kResourceGroupBytes + kResourceGroupHandle);
        uint32_t data = objects::Load32(resource + kResourceMembers) + uint32_t(member) * kResourceMemberBytes;
        return objects::LoadS16(data + kResourceMemberFrames) != 0;
    }
}

// animation_channel_has_resource_data(r3 channel) -> bool: the channel
// is active and its animation (or one blended in with a weight above 0)
// has its data in its resource (AnimationHasResourceData); its own
// animation doesn't count when the blended ones take all the weight
// (sub_820E2418: 8192 minus their weights) (name unconfirmed).
H3_REPLACE_INT(822FAE20, animation_channel_has_resource_data, {
    uint32_t channel = ctx.r3.u32;
    if (objects::Load8(channel + kChannelActive) == 0 || objects::Load32(channel + kChannelGraph) == objects::kNone ||
        objects::Load16(channel + kChannelAnimation) >= 0x8000)
        return 0u;
    uint32_t graph = objects::Load32(channel + kChannelGraph);
    std::optional<bool> result = AnimationHasResourceData(ctx, base, graph, objects::Load32(channel + kBlendBaseId));
    if (!result)
        return std::nullopt;
    int32_t weight = 8192;
    if (objects::Load16(channel + kBlendFirstId + 2) < 0x8000 && objects::LoadS16(channel + kBlendFirstWeight) > 0)
        weight = int16_t(8192 - objects::LoadS16(channel + kBlendFirstWeight));
    if (objects::Load16(channel + kBlendSecondId + 2) < 0x8000 && objects::LoadS16(channel + kBlendSecondWeight) > 0)
        weight = int16_t(weight - objects::Load16(channel + kBlendSecondWeight));
    if (weight == 8192)
        return *result ? 1u : 0u;
    bool any = weight != 0 && *result;
    const uint32_t ids[2] = { kBlendFirstId, kBlendSecondId };
    const uint32_t weights[2] = { kBlendFirstWeight, kBlendSecondWeight };
    for (int i = 0; i < 2; i++)
    {
        if (objects::Load16(channel + ids[i] + 2) >= 0x8000 || objects::LoadS16(channel + weights[i]) <= 0)
            continue;
        std::optional<bool> blended = AnimationHasResourceData(ctx, base, graph, objects::Load32(channel + ids[i]));
        if (!blended)
            return std::nullopt;
        any = any || *blended;
    }
    return any ? 1u : 0u;
})

PPC_EXTERN_FUNC(sub_822FAE20);  // animation_channel_has_resource_data (native, above)

// animation_state_has_resource_data(r3 state: two channels, at +52 and +0)
// -> animation_channel_has_resource_data of the first active one (active
// byte, graph not NONE, animation index below 0x8000), else false (name
// unconfirmed).
H3_REPLACE_INT(8210A968, animation_state_has_resource_data, {
    uint32_t state = ctx.r3.u32;
    for (uint32_t channel : { state + 52, state })
    {
        if (objects::Load8(channel + kChannelActive) == 0 || objects::Load32(channel + kChannelGraph) == objects::kNone ||
            objects::Load16(channel + kChannelAnimation) >= 0x8000)
            continue;
        return h3::native::Call(ctx, base, sub_822FAE20, channel);
    }
    return 0u;
})

// animation_channel_get_seconds_remaining(r3 channel) -> real: the frames
// remaining (animation_channel_get_frames_remaining) divided by the
// channel's rate (+20) times 30, or by 0.0001 when that isn't above it
// (constants: lis -32254 = 0x82020000, + 18700 = 0x8202490C (0.0001), +
// 26224 = 0x8202AF7C (30)) (name unconfirmed).
H3_REPLACE_FLOAT(822FBB38, animation_channel_get_seconds_remaining, {
    constexpr uint32_t kRealMinimumRate = 0x8202490C;
    constexpr uint32_t kRealFramesPerSecond = 0x8202AF7C;
    namespace objects = h3::native::objects;
    float rate = float(double(objects::LoadFloat(ctx.r3.u32 + 20)) * double(objects::LoadFloat(kRealFramesPerSecond)));
    h3::native::Call(ctx, base, sub_822FBA78, ctx.r3.u32);
    double frames = ctx.f1.f64;
    float minimum = objects::LoadFloat(kRealMinimumRate);
    return float(frames / double(rate > minimum ? rate : minimum));
})

namespace
{
    // sub_820E0028 (stores both through out pointers): the graph (guest
    // address) an animation id names from the graph at graphAddress (its
    // Inheritance List entry's graph, by tag table slot, or 0 for NONE
    // and an index not below the list count (+128, signed)) and the
    // animation's guest address in that graph's Animations (+132 the list,
    // 48-byte entries, +12 the graph datum; +84 the animations, 136
    // bytes, no bounds check). Both 0 for a negative animation index; the
    // animation is 0 when the graph is. Guest memory only, as the
    // original reads it.
    struct GuestAnimation
    {
        uint32_t graph = 0;
        uint32_t animation = 0;
    };
    GuestAnimation GuestFindAnimation(uint32_t graphAddress, uint32_t id)
    {
        int32_t animation = int16_t(uint16_t(id));
        if (animation < 0)
            return {};
        int32_t inheritance = int16_t(uint16_t(id >> 16));
        uint32_t graph = graphAddress;
        if (inheritance != -1)
        {
            graph = 0;
            if (inheritance < int32_t(objects::Load32(graphAddress + 128)))
            {
                uint32_t datum = objects::Load32(objects::Load32(graphAddress + 132) + uint32_t(inheritance) * 48 + 12);
                if (datum != objects::kNone)
                    graph = objects::RawTagAddress(datum);
            }
        }
        if (graph == 0)
            return {};
        return { graph, objects::Load32(graph + 84) + uint32_t(animation) * kAnimationBytes };
    }
}

// animation_graph_get_animation(r3 graph tag address, r4 animation id) ->
// guest address of the animation the id names (GuestFindAnimation), 0 if
// none (name unconfirmed).
H3_REPLACE_INT(822FC408, animation_graph_get_animation, {
    return GuestFindAnimation(ctx.r3.u32, ctx.r4.u32).animation;
})

PPC_EXTERN_FUNC(sub_822FCB30);  // animation resource member (graph, s16 group, s16 member) -> guest address; pure leaf

// animation_graph_animation_has_resource_data(r3 graph tag address, r4
// animation id) -> bool: the resource member of the animation the id names
// (sub_822FCB30 with its s16 resource group +40 and member +42) has a
// nonzero s16 at +14 (as animation_channel_has_resource_data; name
// unconfirmed).
H3_REPLACE_INT(8210A9F8, animation_graph_animation_has_resource_data, {
    GuestAnimation found = GuestFindAnimation(ctx.r3.u32, ctx.r4.u32);
    if (found.animation == 0)
        return std::nullopt;  // the original reads through null
    uint32_t group = uint32_t(int32_t(objects::LoadS16(found.animation + 40)));
    uint32_t member = uint32_t(int32_t(objects::LoadS16(found.animation + 42)));
    uint32_t data = h3::native::Call(ctx, base, sub_822FCB30, found.graph, group, member);
    return objects::LoadS16(data + 14) != 0 ? 1u : 0u;
})

// animation_graph_animation_has_frame_events(r3 graph tag address, r4
// animation id) -> bool: the animation the id names (GuestFindAnimation)
// has a u16 at +36 or +38 that isn't 0xFFFF (their block indexes, frame
// events or sound events probably); false for a negative animation index
// (name unconfirmed).
H3_REPLACE_INT(821021D0, animation_graph_animation_has_frame_events, {
    if (int16_t(uint16_t(ctx.r4.u32)) < 0)
        return 0u;
    uint32_t animation = GuestFindAnimation(ctx.r3.u32, ctx.r4.u32).animation;
    if (animation == 0)
        return std::nullopt;  // the original reads through null
    return objects::Load16(animation + 36) != 0xFFFF || objects::Load16(animation + 38) != 0xFFFF ? 1u : 0u;
})

PPC_EXTERN_FUNC(sub_82361B20);  // (r3 object, r4) -> r3; reads the object's animation state (recompiled, pure)

// object_animation_mode_allows(r3 object) -> bool: true for NONE, while
// the object's animation channel (object data + s16 +336) isn't playing
// (sub_8211A238: active byte, graph not NONE, animation index below
// 0x8000) or has byte +50 bit 2, or when its mode (+144) is neither 96
// nor 97; for 96 whether sub_82361B20(object, 1) is 2, for 97 whether
// it's 1 (name unconfirmed).
H3_REPLACE_INT(82362A88, object_animation_mode_allows, {
    uint32_t object = ctx.r3.u32;
    if (object == objects::kNone)
        return 1u;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t channel = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
    uint32_t mode = objects::Load32(channel + 144);
    bool playing = objects::Load8(channel + kChannelActive) != 0 && objects::Load32(channel + kChannelGraph) != objects::kNone &&
        objects::Load16(channel + kChannelAnimation) < 0x8000;
    if (!playing || ((objects::Load8(channel + 50) >> 2) & 1) != 0)
        return 1u;
    if (mode == 96)
        return h3::native::Call(ctx, base, sub_82361B20, object, 1u) == 2 ? 1u : 0u;
    if (mode == 97)
        return h3::native::Call(ctx, base, sub_82361B20, object, 1u) == 1 ? 1u : 0u;
    return 1u;
})

PPC_EXTERN_FUNC(sub_821214B0);  // animation_graph_find (r3 out {u16, s16}, r4 graph tag address, r5-r8 mode/class/type/action, ...); writes r3 and its own frame

namespace
{
    // sub_821214B0's lookup: the s16 at +2 of the 4-byte result it writes
    // (into a GuestFrame here, as the callers' stack buffer), negative when
    // nothing matches. r9 / r10 are 0, as both callers pass them.
    int32_t AnimationGraphFind(PPCContext& ctx, uint8_t* base, uint32_t graph, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        uint32_t out = frame.Address(0);
        h3::native::Call(ctx, base, sub_821214B0, out, graph, a, b, c, d, 0u, 0u);
        return objects::LoadS16(out + 2);
    }
}

// object_animation_exists(r3 object, r4 mode, r5, r6, r7) -> bool: the
// object's animation graph (its animation state: data + s16 +336; +124 the
// graph datum, by tag table slot) has an entry for (r4, r5, r6, r7)
// (sub_821214B0's result +2 not negative). 226 in r4 / r5 / r6 means the
// state's current one (+132 / +136 / +140); a mode of 1, or 226 with
// NONE current, is 138 (name unconfirmed).
H3_REPLACE_INT(82355460, object_animation_exists, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t state = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
    uint32_t mode = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, d = ctx.r7.u32;
    if (mode == 226)
    {
        mode = objects::Load32(state + 132);
        if (mode == objects::kNone)
            mode = 138;
    }
    else if (mode == 1)
        mode = 138;
    if (b == 226)
        b = objects::Load32(state + 136);
    if (c == 226)
        c = objects::Load32(state + 140);
    uint32_t graph = objects::RawTagAddress(objects::Load32(state + 124));
    return AnimationGraphFind(ctx, base, graph, mode, b, c, d) >= 0 ? 1u : 0u;
})

// animation_state_has_action_81_to_83(r3 animation state) -> bool: the
// state's graph (+124) has an entry for its current mode, class and type
// (+132, +136, +140) with action 81, 82 or 83 (string ids; name
// unconfirmed).
H3_REPLACE_INT(8228EC88, animation_state_has_action_81_to_83, {
    uint32_t state = ctx.r3.u32;
    uint32_t graph = objects::RawTagAddress(objects::Load32(state + 124));
    for (uint32_t action : { 81u, 82u, 83u })
        if (AnimationGraphFind(ctx, base, graph, objects::Load32(state + 132), objects::Load32(state + 136),
                objects::Load32(state + 140), action) >= 0)
            return 1u;
    return 0u;
})

namespace
{
    // Frame event types (an animation's frame events: +44 count, +48 the
    // guest address of 4-byte entries {u16 type, s16 frame}).
    constexpr uint16_t kFrameEventSecondaryKeyframe = 1;

    // sub_823619D0's answer for a channel: 0 when it isn't playing (active
    // byte, graph not NONE, animation index below 0x8000) or its animation
    // has no frame event of the type (primary keyframe for a nonzero low
    // byte of primary, else secondary); otherwise 2 while the event's frame
    // is past the channel's frame (+24, truncated), else 1. nullopt where
    // the original reads through null (no animation found).
    std::optional<uint32_t> ChannelKeyframeState(uint32_t channel, uint32_t primary)
    {
        if (objects::Load8(channel + kChannelActive) == 0 || objects::Load32(channel + kChannelGraph) == objects::kNone ||
            objects::Load16(channel + kChannelAnimation) >= 0x8000)
            return 0u;
        uint32_t animation = GuestFindAnimation(objects::RawTagAddress(objects::Load32(channel + kChannelGraph)),
            objects::Load32(channel + kChannelInheritance)).animation;
        if (animation == 0)
            return std::nullopt;
        uint16_t type = (primary & 0xFF) != 0 ? kFrameEventPrimaryKeyframe : kFrameEventSecondaryKeyframe;
        int32_t count = int32_t(objects::Load32(animation + 44));
        uint32_t events = objects::Load32(animation + 48);
        int32_t frame = -1;
        for (int32_t i = 0; i < count; i++)
            if (objects::Load16(events + uint32_t(i) * 4) == type)
            {
                frame = objects::LoadS16(events + uint32_t(i) * 4 + 2);
                break;
            }
        if (frame == -1)
            return 0u;
        int32_t current = objects::TruncateToInt32(double(objects::LoadFloat(channel + kChannelFrame24)));
        return frame > current ? 2u : 1u;
    }

    // sub_820DC770: the animation state has a graph (+124 not NONE), flag
    // bit 6 of its u16 at +128, and a playing channel (name unconfirmed).
    bool StateKeyframesEnabled(uint32_t state)
    {
        if (objects::Load32(state + 124) == objects::kNone || ((objects::Load16(state + 128) >> 6) & 1) == 0)
            return false;
        return objects::Load8(state + kChannelActive) != 0 && objects::Load32(state + kChannelGraph) != objects::kNone &&
            objects::Load16(state + kChannelAnimation) < 0x8000;
    }
}

// animation_channel_get_keyframe_state(r3 unused, r4 channel, r5 primary)
// -> 0 none, 1 the keyframe is reached, 2 it's still ahead
// (ChannelKeyframeState; name unconfirmed).
H3_REPLACE_INT(823619D0, animation_channel_get_keyframe_state, {
    return ChannelKeyframeState(ctx.r4.u32, ctx.r5.u32);
})

// animation_state_keyframes_enabled(r3 animation state) -> bool
// (StateKeyframesEnabled; name unconfirmed).
H3_REPLACE_INT(820DC770, animation_state_keyframes_enabled, {
    return StateKeyframesEnabled(ctx.r3.u32) ? 1u : 0u;
})

// object_get_keyframe_state(r3 object, r4 primary) -> the object's
// animation state (data + s16 +336) keyframe state (ChannelKeyframeState)
// when StateKeyframesEnabled, else 0 (name unconfirmed).
H3_REPLACE_INT(82361B20, object_get_keyframe_state, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t state = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
    if (!StateKeyframesEnabled(state))
        return 0u;
    return ChannelKeyframeState(state, ctx.r4.u32);
})

namespace
{
    // A float copied through a float register (lfs / stfs as recompiled:
    // float -> double -> float): a signaling NaN comes back quiet.
    uint32_t ThroughFloatRegister(uint32_t bits)
    {
        if ((bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0)
            bits |= 0x00400000u;
        return bits;
    }
}

// animation_graph_iterator_next(r3 animation state, r4 iterator) -> bool:
// advances the iterator's s16 index (+42) through the 40-byte block at
// +104 (count) / +108 (elements) of the state's graph (+124, by tag table
// slot) and copies the element's fields into the iterator: false (and no
// stores) past the end (name unconfirmed).
H3_REPLACE_STORES(820DBA18, animation_graph_iterator_next, {
    uint32_t iterator = ctx.r4.u32;
    int32_t index = int16_t(uint16_t(objects::Load16(iterator + 42) + 1));
    uint32_t graph = objects::RawTagAddress(objects::Load32(ctx.r3.u32 + 124));
    if (index >= int32_t(objects::Load32(graph + 104)))
        return 0u;
    if (index < 0)
        return std::nullopt;  // reads before the block
    uint32_t element = objects::Load32(graph + 108) + uint32_t(index) * 40;
    if (run == h3::native::Run::Check)
        stores.Watch(iterator, 44);
    stores.Store16(iterator + 42, uint16_t(index));
    stores.Store16(iterator + 36, objects::Load16(element + 4));
    stores.Store16(iterator + 38, objects::Load16(element + 6));
    stores.Store32(iterator + 16, ThroughFloatRegister(objects::Load32(element + 20)));
    stores.Store32(iterator + 12, ThroughFloatRegister(objects::Load32(element + 16)));
    stores.Store32(iterator + 0, objects::Load32(element + 8));
    stores.Store32(iterator + 8, ThroughFloatRegister(objects::Load32(element + 12)));
    stores.Store32(iterator + 32, uint32_t(index));
    stores.Store32(iterator + 4, objects::Load32(element + 24));
    stores.Store32(iterator + 28, ThroughFloatRegister(objects::Load32(element + 36)));
    stores.Store32(iterator + 24, ThroughFloatRegister(objects::Load32(element + 32)));
    stores.Store32(iterator + 20, ThroughFloatRegister(objects::Load32(element + 28)));
    return 1u;
})

// animation_channel_set_animation(r3 channel, r4 animation description or
// null) -> bool: resets the channel's graph (+0) and its +4 to NONE, the
// animation id (+8, +10) to -1 and +12 / +14 to 0, then copies them from
// r4 when it has a graph (not NONE or 0) and an animation index below
// 0x8000; with a NONE +4, the first word of the animation the id names
// (GuestFindAnimation) when there is one. Returns whether the channel now
// plays (active byte +17, graph not NONE, animation index below 0x8000)
// (name unconfirmed).
H3_REPLACE_STORES(820ED968, animation_channel_set_animation, {
    uint32_t channel = ctx.r3.u32, source = ctx.r4.u32;
    if (source != 0 && channel < source + 15 && source < channel + 15)
        return std::nullopt;  // overlapping: the original's resets would change what it copies
    if (run == h3::native::Run::Check)
        stores.Watch(channel, 15);
    uint32_t graph = objects::kNone;
    uint16_t animation = 0xFFFF;
    stores.Store32(channel + 0, objects::kNone);
    stores.Store32(channel + 4, objects::kNone);
    stores.Store16(channel + 8, 0xFFFF);
    stores.Store16(channel + 10, 0xFFFF);
    stores.Store16(channel + 12, 0);
    stores.Store8(channel + 14, 0);
    if (source != 0 && objects::Load32(source) != objects::kNone && objects::Load32(source) != 0 &&
        objects::Load16(source + 10) < 0x8000)
    {
        graph = objects::Load32(source);
        uint16_t inheritance = objects::Load16(source + 8);
        animation = objects::Load16(source + 10);
        uint32_t word4 = objects::Load32(source + 4);
        stores.Store32(channel + 0, graph);
        stores.Store16(channel + 8, inheritance);
        stores.Store16(channel + 10, animation);
        stores.Store16(channel + 12, objects::Load16(source + 12));
        stores.Store32(channel + 4, word4);
        stores.Store8(channel + 14, objects::Load8(source + 14));
        if (word4 == objects::kNone)
        {
            uint32_t found = GuestFindAnimation(objects::RawTagAddress(graph), (uint32_t(inheritance) << 16) | animation).animation;
            if (found != 0)
                stores.Store32(channel + 4, objects::Load32(found));
        }
    }
    bool playing = objects::Load8(channel + kChannelActive) != 0 && graph != objects::kNone && animation < 0x8000;
    return playing ? 1u : 0u;
})

#endif
