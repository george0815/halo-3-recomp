// Questions about animations: how long is one, how much is left, does an object have one of a certain name, has it reached
// its most important moment (its "keyframe", for example when a fist hits)?
//
// An "animation graph" is the definition that holds all animations of a character or weapon. A graph can inherit from
// others, so an animation is named by two 16-bit numbers: which graph in the list of inherited ones (-1 is the graph
// itself), and which animation in there. The number -1 for the second one means "none".
//
// An "animation channel" plays one animation:
//   +0 graph, +8 the two numbers, +17 not 0 while it plays, +20 how fast, +24 which frame it is at.
//
// Some of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "memory.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/string_names.h"

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_82088C60);  // tag_resource_data_get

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

// Gives the limits for aiming with an animation: how far left, right, up and down its frames go ("blend screen").
//   In:  r3 animation channel
//   Out: r3 = address, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820EDD58, animation_channel_get_blend_screen, {
    uint32_t channel = ctx.r3.u32;
    // It plays nothing
    if (uint8_t(GuestRef<uint8_t>(channel + kChannelActive)) == 0)
        return 0u;
    uint32_t graphDatum = GuestRef<uint32_t>(channel + kChannelGraph);
    if (graphDatum == h3::native::objects::kNone)
        return 0u;
    // Which animation it is; below 0 there is none
    int32_t animation = int16_t(uint16_t(GuestRef<uint16_t>(channel + kChannelAnimation)));
    if (animation < 0)
        return 0u;
    // An animation can come from another set that this one is built on; this says from which
    int32_t inheritance = int16_t(uint16_t(GuestRef<uint16_t>(channel + kChannelInheritance)));

    const host::model_animation_graph_v0_struct_definition* graph = Graph(graphDatum);
    if (!graph)
        return std::nullopt;
    // The animation is in another graph, from which this one inherits
    if (inheritance != -1)
    {
        // An inherited graph; the original goes on with a null graph (and reads near address 0) when there is none.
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
    // Which one belongs to the animation?
    int32_t blendScreen = graph->animations[animation].blend_screen_index;
    if (blendScreen == -1)
        return 0u;
    return graph->blend_screens.address + uint32_t(blendScreen) * kBlendScreenBytes + kBlendScreenParameters;
})

// Whether an object has animations for a "mode", such as "crouch" or a seat of a vehicle.
//   In:  r3 object; r4 the mode's name (a string id)
//   Out: r3 = 1 or 0
// (name unconfirmed)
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
    // The list is sorted by name
    const auto& modes = tag->model_animation_graph_v0.modes;
    if (modes.storedCount != modes.count)
        return std::nullopt;
    int32_t key = int32_t(ctx.r4.u32);
    int32_t low = 0, high = modes.count - 1;
    bool last = false;
    // So search by halves: look at the middle, then go on with the half in which it must be
    while (!last && high >= low)
    {
        int32_t middle = (high + low) >> 1;
        last = high - low == 0;
        int32_t label = int32_t(modes[middle].label);
        // Found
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

    // An animation found by FindAnimation: its host copy and guest address, or {nullptr, 0} where the original finds
    // none.
    struct AnimationRef
    {
        const host::animations_block_360* animation = nullptr;
        uint32_t address = 0;
        const host::model_animation_graph_v0_struct_definition* graph = nullptr;  // the graph it's in
    };
    constexpr uint32_t kAnimationBytes = 0x88;  // animations_block_360

    // The animation that a number names: the upper half says in which file (-1 this one, or else one that it is
    // based on), the lower half which one. None when there is no such file; no value when our copy can't say
    std::optional<AnimationRef> FindAnimation(uint32_t graphDatum, uint32_t id)
    {
        int32_t animation = int16_t(uint16_t(id));
        // -1 is "none"
        if (animation < 0)
            return AnimationRef{};
        const host::model_animation_graph_v0_struct_definition* graph = Graph(graphDatum);
        if (!graph)
            return std::nullopt;
        int32_t inheritance = int16_t(uint16_t(id >> 16));
        // It is in another graph, from which this one inherits
        if (inheritance != -1)
        {
            // Which graph is that? If it is missing, there is no animation
            const auto& inherited = graph->inheritance_list;
            // There are fewer graphs to take from: no animation. A number that can't be right goes to the original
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
        // And the animation in that graph
        const auto& animations = graph->animations;
        if (animation >= animations.storedCount || animation >= animations.count)
            return std::nullopt;
        // Both forms: our unpacked copy, and the address in the game's memory
        return AnimationRef{ &animations[animation], animations.address + uint32_t(animation) * kAnimationBytes, graph };
    }

    // The animation that a channel plays, or none when it doesn't play. No value when our copy can't say
    std::optional<const host::animations_block_360*> ChannelAnimation(uint32_t channel)
    {
        // It plays nothing. An index of 0x8000 or more is a negative 16-bit number, so "none"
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
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealSecondsPerTick = 0x8202AED4;  // frame -> seconds (1/30 probably)
    constexpr uint32_t kRealMinimumRate = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealRateScale = 0x8202AF7C;  // 30.0
    constexpr uint32_t kRealNoKeyframe = 0x82032938;  // -1.0

    // Frame event type 0: primary keyframe.
    constexpr uint16_t kFrameEventPrimaryKeyframe = 0;
}

// Gives how long the animation of a channel is.
//   In:  r3 channel
//   Out: f1 = seconds, 0 when it plays nothing
// (name unconfirmed)
H3_REPLACE_FLOAT(822FBE70, animation_channel_get_length_seconds, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    if (!*animation)
        return objects::LoadFloat(kRealZero);
    // Frames times seconds per frame (1/30)
    return float((*animation)->frame_count) * objects::LoadFloat(kRealSecondsPerTick);
})

// Gives how many frames are left until the end of a channel's animation.
//   In:  r3 channel
//   Out: f1 = frames, 0 when it plays nothing
// (name unconfirmed)
H3_REPLACE_FLOAT(822FBA78, animation_channel_get_frames_remaining, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    if (!*animation)
        return objects::LoadFloat(kRealZero);
    // The last frame, less the one it is at
    return float(int32_t((*animation)->frame_count) - 1) - objects::LoadFloat(ctx.r3.u32 + kChannelFrame24);
})

// Gives how long the animation of a channel takes at the speed at which it plays now.
//   In:  r3 channel
//   Out: f1 = seconds, 0 when it plays nothing
// (name unconfirmed)
H3_REPLACE_FLOAT(822FB998, animation_channel_get_duration, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    if (!*animation)
        return objects::LoadFloat(kRealZero);
    // Frames per second: the speed (1 is normal) times 30
    float rate = objects::LoadFloat(ctx.r3.u32 + kChannelFrame) * objects::LoadFloat(kRealRateScale);
    float minimum = objects::LoadFloat(kRealMinimumRate);
    // A very small speed instead of 0: nothing may be divided by 0
    if (!(rate > minimum))
        rate = minimum;
    return float((*animation)->frame_count) / rate;
})

// Gives how much of its animation a channel has played.
//   In:  r3 channel
//   Out: f1 = 0 to 1, 0 when it plays nothing
// (name unconfirmed)
H3_REPLACE_FLOAT(822FCE78, animation_channel_get_progress, {
    std::optional<const host::animations_block_360*> animation = ChannelAnimation(ctx.r3.u32);
    if (!animation)
        return std::nullopt;
    float zero = objects::LoadFloat(kRealZero);
    // No animation, or one without frames: 0
    if (!*animation)
        return zero;
    float count = float((*animation)->frame_count);
    if (!(count > zero))
        return zero;
    // How far through it is: the frame it is at, divided by how many there are. Never more than 1
    float progress = objects::LoadFloat(ctx.r3.u32 + kChannelFrame) / count;
    if (!(progress > zero))
        return zero;
    float one = objects::LoadFloat(kRealOne);
    // Not more than 1
    return progress >= one ? one : progress;
})

// Gives after how many seconds the most important moment of a channel's animation comes.
//   In:  r3 channel
//   Out: f1 = seconds, or -1 when it has none
// (name unconfirmed)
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
    // Look for the first event of this kind
    for (const auto& event : events)
        if (uint16_t(event.type) == kFrameEventPrimaryKeyframe)
        {
            frame = event.frame;
            break;
        }
    if (frame == -1)
        return none;
    // Frames times seconds per frame (1/30)
    return float(frame) * objects::LoadFloat(kRealSecondsPerTick);
})

// Whether a channel's animation doesn't have flag 2.
//   In:  r3 channel
//   Out: r3 = 1 or 0; 1 when it plays nothing
// (name unconfirmed; what the flag means isn't known)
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
    // An animation manager (or similar) blends up to three animation ids: the base one (+8) and two with s16 weights
    // out of 8192.
    constexpr uint32_t kBlendBaseId = 8;
    constexpr uint32_t kBlendFirstId = 32;
    constexpr uint32_t kBlendSecondId = 36;
    constexpr uint32_t kBlendFirstWeight = 40;
    constexpr uint32_t kBlendSecondWeight = 42;

    // sub_820E00E8: the id with the largest weight (the base one's is 8192 minus the others'); an id whose animation
    // index half is >= 0x8000 (negative) is skipped, ties keep the earlier.
    uint32_t DominantAnimationId(uint32_t blend)
    {
        uint32_t chosen = objects::Load32(blend + kBlendBaseId);
        int32_t weight = 0;
        // All weights together are 8192; the base animation has what the other two leave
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
            // Always keep the one with the largest weight so far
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

// Gives which of up to three mixed animations has the largest part.
//   In:  r3 channel
//   Out: r3 = the animation's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(821022B8, animation_get_dominant_animation, {
    // The number of the one with the largest part. Below 0: there is none
    uint32_t id = DominantAnimationId(ctx.r3.u32);
    if (int16_t(uint16_t(id)) < 0)
        return 0u;
    // Look for its definition in the channel's set of animations
    std::optional<AnimationRef> found = FindAnimation(objects::Load32(ctx.r3.u32 + kChannelGraph), id);
    if (!found)
        return std::nullopt;
    return found->address;
})

// Whether the main animation of an object, or the first one on top of it, has a certain flag.
//   In:  r3 object; r4 which flag (its number)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820DBDC8, object_animation_has_playback_flag, {
    constexpr uint32_t kObjectAnimationOffset = 336;  // s16
    constexpr uint32_t kManagerKind = 116;
    constexpr uint32_t kManagerKinds = 0x8279D458;    // 300 bytes each: +28 where the overlays are; see types/mixing_boards.h
    constexpr uint32_t kManagerKindBytes = 300;
    constexpr uint32_t kKindSecondOffset = 28;
    constexpr uint32_t kSecondChannel = 176;
    uint32_t bit = objects::ShiftBit(ctx.r4.u32);
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t manager = data + uint32_t(int32_t(objects::LoadS16(data + kObjectAnimationOffset)));
    // A channel's animation has the bit (false for no animation).
    // Does the animation of one channel have it?
    auto has = [&](uint32_t channel) -> std::optional<bool> {
        // Nothing plays in this channel
        if (objects::Load16(channel + kChannelAnimation) >= 0x8000)
            return false;
        // Find what plays, and look at its flags
        std::optional<AnimationRef> found =
            FindAnimation(objects::Load32(channel + kChannelGraph), objects::Load32(channel + kChannelInheritance));
        if (!found)
            return std::nullopt;
        return found->animation && (found->animation->playback_flags & bit) != 0;
    };
    std::optional<bool> first = has(manager);
    if (!first)
        return std::nullopt;
    // The first overlay ("primary"): where it is depends on the object's mixing board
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
    // Whether the data of an animation is loaded now. It is in pieces that are only loaded when they are needed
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
        // The data of many animations is loaded together, as a group. Which group, and which place in it?
        int32_t group = found->animation->resource_group_index;
        int32_t member = found->animation->resource_group_member_index;
        const auto& groups = found->graph->tag_resource_groups;
        if (group < 0 || group >= groups.storedCount || group >= groups.count)
            return std::nullopt;
        uint32_t resource = h3::native::Call(ctx, base, sub_82088C60,
            groups.address + uint32_t(group) * kResourceGroupBytes + kResourceGroupHandle);
        uint32_t data = objects::Load32(resource + kResourceMembers) + uint32_t(member) * kResourceMemberBytes;
        // There is something of its own there
        return objects::LoadS16(data + kResourceMemberFrames) != 0;
    }
}

// Whether one of the animations a channel mixes has its data in a file that is loaded separately.
//   In:  r3 channel
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822FAE20, animation_channel_has_resource_data, {
    uint32_t channel = ctx.r3.u32;
    if (objects::Load8(channel + kChannelActive) == 0 || objects::Load32(channel + kChannelGraph) == objects::kNone ||
        objects::Load16(channel + kChannelAnimation) >= 0x8000)
        return 0u;
    uint32_t graph = objects::Load32(channel + kChannelGraph);
    std::optional<bool> result = AnimationHasResourceData(ctx, base, graph, objects::Load32(channel + kBlendBaseId));
    if (!result)
        return std::nullopt;
    // All weights together are 8192; the base animation has what the other two leave
    int32_t weight = 8192;
    if (objects::Load16(channel + kBlendFirstId + 2) < 0x8000 && objects::LoadS16(channel + kBlendFirstWeight) > 0)
        weight = int16_t(8192 - objects::LoadS16(channel + kBlendFirstWeight));
    if (objects::Load16(channel + kBlendSecondId + 2) < 0x8000 && objects::LoadS16(channel + kBlendSecondWeight) > 0)
        weight = int16_t(weight - objects::Load16(channel + kBlendSecondWeight));
    // Nothing is mixed in
    if (weight == 8192)
        return *result ? 1u : 0u;
    bool any = weight != 0 && *result;
    // Look at each one that has any part
    const uint32_t ids[2] = { kBlendFirstId, kBlendSecondId };
    const uint32_t weights[2] = { kBlendFirstWeight, kBlendSecondWeight };
    for (int i = 0; i < 2; i++)
    {
        // This one isn't used, or counts for nothing
        if (objects::Load16(channel + ids[i] + 2) >= 0x8000 || objects::LoadS16(channel + weights[i]) <= 0)
            continue;
        std::optional<bool> blended = AnimationHasResourceData(ctx, base, graph, objects::Load32(channel + ids[i]));
        if (!blended)
            return std::nullopt;
        any = any || *blended;
    }
    return any ? 1u : 0u;
})

PPC_EXTERN_FUNC(sub_822FAE20);  // animation_channel_has_resource_data

// The same for an animation state: takes the first of its two channels that plays something.
//   In:  r3 animation state
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8210A968, animation_state_has_resource_data, {
    uint32_t state = ctx.r3.u32;
    // The second one goes first
    for (uint32_t channel : { state + 52, state })
    {
        if (objects::Load8(channel + kChannelActive) == 0 || objects::Load32(channel + kChannelGraph) == objects::kNone ||
            objects::Load16(channel + kChannelAnimation) >= 0x8000)
            continue;
        return h3::native::Call(ctx, base, sub_822FAE20, channel);
    }
    return 0u;
})

// Gives after how many seconds a channel's animation will end.
//   In:  r3 channel
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(822FBB38, animation_channel_get_seconds_remaining, {
    constexpr uint32_t kRealMinimumRate = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealFramesPerSecond = 0x8202AF7C;  // 30.0
    namespace objects = h3::native::objects;
    // Frames per second: the speed (1 is normal) times 30
    float rate = float(double(objects::LoadFloat(ctx.r3.u32 + 20)) * double(objects::LoadFloat(kRealFramesPerSecond)));
    h3::native::Call(ctx, base, sub_822FBA78, ctx.r3.u32);
    double frames = ctx.f1.f64;
    float minimum = objects::LoadFloat(kRealMinimumRate);
    // A very small speed instead of 0: nothing may be divided by 0
    return float(frames / double(rate > minimum ? rate : minimum));
})

namespace
{
    // sub_820E0028 (stores both through out pointers): the graph (guest address) an animation id names from the graph
    // at graphAddress (its Inheritance List entry's graph, by tag table slot, or 0 for NONE and an index not below
    // the list count (+128, signed)) and the animation's guest address in that graph's Animations (+132 the list,
    // 48-byte entries, +12 the graph datum; +84 the animations, 136 bytes, no bounds check). Both 0 for a negative
    // animation index; the animation is 0 when the graph is. Guest memory only, as the original reads it.
    struct GuestAnimation
    {
        uint32_t graph = 0;
        uint32_t animation = 0;
    };
    GuestAnimation GuestFindAnimation(uint32_t graphAddress, uint32_t id)
    {
        int32_t animation = int16_t(uint16_t(id));
        // -1 is "none"
        if (animation < 0)
            return {};
        int32_t inheritance = int16_t(uint16_t(id >> 16));
        uint32_t graph = graphAddress;
        // It is in another graph, from which this one inherits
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
        // An animation has 136 bytes
        return { graph, objects::Load32(graph + 84) + uint32_t(animation) * kAnimationBytes };
    }
}

// Gives the animation that belongs to the two numbers.
//   In:  r3 address of the graph; r4 the two numbers (see above)
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(822FC408, animation_graph_get_animation, {
    return GuestFindAnimation(ctx.r3.u32, ctx.r4.u32).animation;
})

PPC_EXTERN_FUNC(sub_822FCB30);  // animation_resource_group_get: animation resource member (graph, s16 group, s16 member) -> guest address; pure leaf

// Whether an animation has its data in a file that is loaded separately.
//   In:  r3 address of the graph; r4 the two numbers (see above)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8210A9F8, animation_graph_animation_has_resource_data, {
    GuestAnimation found = GuestFindAnimation(ctx.r3.u32, ctx.r4.u32);
    if (found.animation == 0)
        return std::nullopt;  // the original reads through null
    // In which group is it, and where in there?
    uint32_t group = uint32_t(int32_t(objects::LoadS16(found.animation + 40)));
    uint32_t member = uint32_t(int32_t(objects::LoadS16(found.animation + 42)));
    uint32_t data = h3::native::Call(ctx, base, sub_822FCB30, found.graph, group, member);
    return objects::LoadS16(data + 14) != 0 ? 1u : 0u;
})

// Whether something happens during an animation (a sound, an effect).
//   In:  r3 address of the graph; r4 the two numbers (see above)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821021D0, animation_graph_animation_has_frame_events, {
    if (int16_t(uint16_t(ctx.r4.u32)) < 0)
        return 0u;
    uint32_t animation = GuestFindAnimation(ctx.r3.u32, ctx.r4.u32).animation;
    if (animation == 0)
        return std::nullopt;  // the original reads through null
    // 0xFFFF is "none"
    return objects::Load16(animation + 36) != 0xFFFF || objects::Load16(animation + 38) != 0xFFFF ? 1u : 0u;
})

PPC_EXTERN_FUNC(sub_82361B20);  // object_get_keyframe_state: (r3 object, r4) -> r3; reads the object's animation state

// Whether the animation an object plays lets it do something else now. While it changes weapons, for example, only a
// part of the animation does.
//   In:  r3 object, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82362A88, object_animation_mode_allows, {
    uint32_t object = ctx.r3.u32;
    if (object == objects::kNone)
        return 1u;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t channel = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
    uint32_t mode = objects::Load32(channel + 144);
    bool playing = objects::Load8(channel + kChannelActive) != 0 && objects::Load32(channel + kChannelGraph) != objects::kNone &&
        objects::Load16(channel + kChannelAnimation) < 0x8000;
    // It plays nothing, or this may always be interrupted
    if (!playing || ((objects::Load8(channel + 50) >> 2) & 1) != 0)
        return 1u;
    // 96: allowed until the moment comes; 97: allowed from then on
    if (mode == names::kOpening)
        return h3::native::Call(ctx, base, sub_82361B20, object, 1u) == 2 ? 1u : 0u;
    if (mode == names::kClosing)
        return h3::native::Call(ctx, base, sub_82361B20, object, 1u) == 1 ? 1u : 0u;
    return 1u;
})

PPC_EXTERN_FUNC(sub_821214B0);  // animation_search_modes

namespace
{
    // sub_821214B0's lookup: the s16 at +2 of the 4-byte result it writes (into a GuestFrame here, as the callers'
    // stack buffer), negative when nothing matches. r9 / r10 are 0, as both callers pass them.
    int32_t AnimationGraphFind(PPCContext& ctx, uint8_t* base, uint32_t graph, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
    {
        // The function writes its answer into memory, so it needs some room on the stack
        h3::native::GuestFrame frame(ctx, base, 16);
        uint32_t out = frame.Address(0);
        h3::native::Call(ctx, base, sub_821214B0, out, graph, a, b, c, d, 0u, 0u);
        return objects::LoadS16(out + 2);
    }
}

// Whether an object has a certain animation.
//   In:  r3 object; r4 mode; r5 and r6 kind of weapon; r7 the animation's name. 226 for the ones it has now
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82355460, object_animation_exists, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t state = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
    uint32_t mode = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, d = ctx.r7.u32;
    // 138 is the usual mode, "combat"
    // 226 stands for "the one it has now". Without one it is the usual one
    if (mode == names::kCurrent)
    {
        mode = objects::Load32(state + 132);
        if (mode == objects::kNone)
            mode = 138;
    }
    else if (mode == 1)
        mode = 138;
    // The same for the other two parts of the name
    if (b == 226)
        b = objects::Load32(state + 136);
    if (c == 226)
        c = objects::Load32(state + 140);
    // Look it up
    uint32_t graph = objects::RawTagAddress(objects::Load32(state + 124));
    return AnimationGraphFind(ctx, base, graph, mode, b, c, d) >= 0 ? 1u : 0u;
})

// Whether a unit has animations for leaning when it is accelerated: "acc_front_back", "acc_left_right" or "acc_up_down".
//   In:  r3 animation state
//   Out: r3 = 1 when there is at least one of them, else 0
// (name unconfirmed)
H3_REPLACE_INT(8228EC88, unit_has_acceleration_animations, {
    uint32_t state = ctx.r3.u32;
    uint32_t graph = objects::RawTagAddress(objects::Load32(state + 124));
    // One of the three is enough
    for (uint32_t action : { 81u, 82u, 83u })
        if (AnimationGraphFind(ctx, base, graph, objects::Load32(state + 132), objects::Load32(state + 136),
                objects::Load32(state + 140), action) >= 0)
            return 1u;
    return 0u;
})

namespace
{
    // Frame event types (an animation's frame events: +44 count, +48 the guest address of 4-byte entries {u16 type,
    // s16 frame}).
    constexpr uint16_t kFrameEventSecondaryKeyframe = 1;

    // Whether an event of an animation (the first or the second kind) is still to come: 0 there is none, 1 it is
    // over, 2 still to come. No value when our copy can't say
    std::optional<uint32_t> ChannelKeyframeState(uint32_t channel, uint32_t primary)
    {
        if (objects::Load8(channel + kChannelActive) == 0 || objects::Load32(channel + kChannelGraph) == objects::kNone ||
            objects::Load16(channel + kChannelAnimation) >= 0x8000)
            return 0u;
        // Which animation does it play?
        uint32_t animation = GuestFindAnimation(objects::RawTagAddress(objects::Load32(channel + kChannelGraph)),
            objects::Load32(channel + kChannelInheritance)).animation;
        if (animation == 0)
            return std::nullopt;
        // Look for the event: when does it happen?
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
        // Which frame is it at now?
        int32_t current = objects::TruncateToInt32(double(objects::LoadFloat(channel + kChannelFrame24)));
        return frame > current ? 2u : 1u;
    }

    // sub_820DC770: the animation state has a graph (+124 not NONE), flag bit 6 of its u16 at +128, and a playing
    // channel (name unconfirmed).
    bool StateKeyframesEnabled(uint32_t state)
    {
        if (objects::Load32(state + 124) == objects::kNone || ((objects::Load16(state + 128) >> 6) & 1) == 0)
            return false;
        // And it has to play something
        return objects::Load8(state + kChannelActive) != 0 && objects::Load32(state + kChannelGraph) != objects::kNone &&
            objects::Load16(state + kChannelAnimation) < 0x8000;
    }
}

// Whether the important moment of a channel's animation is still to come.
//   In:  r4 channel; r5 1 for the first kind of moment, 0 for the second
//   Out: r3 = 0 (it has none), 1 (it has been) or 2 (still to come)
// (name unconfirmed)
H3_REPLACE_INT(823619D0, animation_channel_get_keyframe_state, {
    return ChannelKeyframeState(ctx.r4.u32, ctx.r5.u32);
})

// Whether these moments count for an animation state now.
//   In:  r3 animation state
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820DC770, animation_state_keyframes_enabled, {
    return StateKeyframesEnabled(ctx.r3.u32) ? 1u : 0u;
})

// The same as animation_channel_get_keyframe_state for an object.
//   In:  r3 object; r4 1 for the first kind of moment, 0 for the second
//   Out: r3 = 0, 1 or 2
// (name unconfirmed)
H3_REPLACE_INT(82361B20, object_get_keyframe_state, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t state = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
    // They don't count now
    if (!StateKeyframesEnabled(state))
        return 0u;
    return ChannelKeyframeState(state, ctx.r4.u32);
})

namespace
{
    // Copies a number, the way the console's float registers do it: a few special NaN values change
    uint32_t ThroughFloatRegister(uint32_t bits)
    {
        // Not a number (NaN) of the "signaling" kind: a real processor sets this bit when it copies one
        if ((bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0)
            bits |= 0x00400000u;
        return bits;
    }
}

// Goes on to the next weapon list of an animation graph, and copies what it says for the caller.
//   In:  r3 animation state {+124 graph}; r4 cursor {+42 which one, the rest is the copy}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820DBA18, animation_graph_iterator_next, {
    uint32_t iterator = ctx.r4.u32;
    int32_t index = int16_t(uint16_t(objects::Load16(iterator + 42) + 1));
    uint32_t graph = objects::RawTagAddress(objects::Load32(ctx.r3.u32 + 124));
    // That was the last one
    if (index >= int32_t(objects::Load32(graph + 104)))
        return 0u;
    if (index < 0)
        return std::nullopt;  // reads before the block
    // 40 bytes each
    uint32_t element = objects::Load32(graph + 108) + uint32_t(index) * 40;
    if (run == h3::native::Run::Check)
        stores.Watch(iterator, 44);
    // Copy what this entry says into the cursor, for the caller
    stores.Store16(iterator + 42, uint16_t(index));
    stores.Store16(iterator + 36, objects::Load16(element + 4));
    stores.Store16(iterator + 38, objects::Load16(element + 6));
    stores.Store32(iterator + 16, ThroughFloatRegister(objects::Load32(element + 20)));
    stores.Store32(iterator + 12, ThroughFloatRegister(objects::Load32(element + 16)));
    stores.Store32(iterator + 0, objects::Load32(element + 8));
    stores.Store32(iterator + 8, ThroughFloatRegister(objects::Load32(element + 12)));
    // The number a second time, as a whole word, for the next call
    stores.Store32(iterator + 32, uint32_t(index));
    stores.Store32(iterator + 4, objects::Load32(element + 24));
    stores.Store32(iterator + 28, ThroughFloatRegister(objects::Load32(element + 36)));
    stores.Store32(iterator + 24, ThroughFloatRegister(objects::Load32(element + 32)));
    stores.Store32(iterator + 20, ThroughFloatRegister(objects::Load32(element + 28)));
    return 1u;
})

// Lets a channel play another animation.
//   In:  r3 channel; r4 which one {+0 graph, +4 its name, +8 the two numbers}, or 0 for none
//   Out: r3 = 1 when it plays something now, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820ED968, animation_channel_set_animation, {
    uint32_t channel = ctx.r3.u32, source = ctx.r4.u32;
    if (source != 0 && channel < source + 15 && source < channel + 15)
        return std::nullopt;  // overlapping: the original's resets would change what it copies
    if (run == h3::native::Run::Check)
        stores.Watch(channel, 15);
    uint32_t graph = objects::kNone;
    uint16_t animation = 0xFFFF;
    // First empty it
    stores.Store32(channel + 0, objects::kNone);
    stores.Store32(channel + 4, objects::kNone);
    stores.Store16(channel + 8, 0xFFFF);
    stores.Store16(channel + 10, 0xFFFF);
    stores.Store16(channel + 12, 0);
    stores.Store8(channel + 14, 0);
    // There is something to play: copy it
    if (source != 0 && objects::Load32(source) != objects::kNone && objects::Load32(source) != 0 &&
        objects::Load16(source + 10) < 0x8000)
    {
        // The set of animations, and which animation of it
        graph = objects::Load32(source);
        uint16_t inheritance = objects::Load16(source + 8);
        animation = objects::Load16(source + 10);
        uint32_t word4 = objects::Load32(source + 4);
        stores.Store32(channel + 0, graph);
        stores.Store16(channel + 8, inheritance);
        stores.Store16(channel + 10, animation);
        // And the rest, just as it is there
        stores.Store16(channel + 12, objects::Load16(source + 12));
        stores.Store32(channel + 4, word4);
        stores.Store8(channel + 14, objects::Load8(source + 14));
        // No name is given: take it from the animation itself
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
