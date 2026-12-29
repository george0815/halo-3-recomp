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

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game_function.h"
#include "memory.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/string_names.h"
#include "types/variables_objects.h"

#include <cstdint>
#include <initializer_list>
#include <optional>

H3_GAME_FUNCTION(822FBA78, animation_channel_get_frames_remaining);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82088C60, tag_resource_data_get);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::LoadS16;
    using objects::RawTagAddress;
    using objects::TruncateToInt32;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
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
            tags::TagBySlotOf<host::model_animation_graph_v0_tag>(datum & 0xFFFF);
        return tag ? &tag->model_animation_graph_v0 : nullptr;
    }
}

// Gives the limits for aiming with an animation: how far left, right, up and down its frames go ("blend screen").
//   In:  r3 animation channel
//   Out: r3 = address, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820EDD58, animation_channel_get_blend_screen, {
    const uint32_t channel = ctx.r3.u32;
    // It plays nothing
    if (uint8_t(GuestRef<uint8_t>(channel + kChannelActive)) == 0)
        return 0u;
    const uint32_t graphDatum = GuestRef<uint32_t>(channel + kChannelGraph);
    if (graphDatum == kNone)
        return 0u;
    // Which animation it is; below 0 there is none
    const int32_t animation = int16_t(uint16_t(GuestRef<uint16_t>(channel + kChannelAnimation)));
    if (animation < 0)
        return 0u;
    // An animation can come from another set that this one is built on; this says from which
    const int32_t inheritance = int16_t(uint16_t(GuestRef<uint16_t>(channel + kChannelInheritance)));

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
        const uint32_t datum = inherited[inheritance].inherited_graph.datum;
        if (datum == kNone)
            return std::nullopt;
        graph = Graph(datum);
        if (!graph)
            return std::nullopt;
    }
    // No bounds check in the original.
    if (animation >= graph->animations.storedCount || animation >= graph->animations.count)
        return std::nullopt;
    // Which one belongs to the animation?
    const int32_t blendScreen = graph->animations[animation].blend_screen_index;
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
    const uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    const uint32_t manager = data + uint32_t(int32_t(int16_t(GuestRef<uint16_t>(data + kObjectAnimationOffset))));
    const uint32_t graph = Load32(manager + kAnimationGraph);
    if (graph == kNone)
        return 0u;
    const host::model_animation_graph_v0_tag* tag = tags::TagBySlotOf<host::model_animation_graph_v0_tag>(graph & 0xFFFF);
    if (!tag)
        return std::nullopt;
    // The list is sorted by name
    const auto& modes = tag->model_animation_graph_v0.modes;
    if (modes.storedCount != modes.count)
        return std::nullopt;
    const int32_t key = int32_t(ctx.r4.u32);
    int32_t low = 0, high = modes.count - 1;
    bool last = false;
    // So search by halves: look at the middle, then go on with the half in which it must be
    while (!last && high >= low)
    {
        const int32_t middle = (high + low) >> 1;
        last = high - low == 0;
        const int32_t label = int32_t(modes[middle].label);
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
            if (datum == kNone || RawTagAddress(datum) == 0)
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
        if (Load8(channel + kChannelActive) == 0 || Load32(channel + kChannelGraph) == kNone ||
            Load16(channel + kChannelAnimation) >= 0x8000)
            return nullptr;
        std::optional<AnimationRef> found =
            FindAnimation(Load32(channel + kChannelGraph), Load32(channel + kChannelInheritance));
        if (!found || !found->animation)
            return std::nullopt;
        return found->animation;
    }

    constexpr uint32_t kChannelFrame = 20;     // real: current frame (probably)
    constexpr uint32_t kChannelFrame24 = 24;   // real: a frame position (name unknown)
    // Read-only reals the originals load.
    constexpr uint32_t kRealSecondsPerTick = 0x8202AED4;  // frame -> seconds (1/30 probably)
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
        return LoadFloat(kZero);
    // Frames times seconds per frame (1/30)
    return float((*animation)->frame_count) * LoadFloat(kRealSecondsPerTick);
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
        return LoadFloat(kZero);
    // The last frame, less the one it is at
    return float(int32_t((*animation)->frame_count) - 1) - LoadFloat(ctx.r3.u32 + kChannelFrame24);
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
        return LoadFloat(kZero);
    // Frames per second: the speed (1 is normal) times 30
    float rate = LoadFloat(ctx.r3.u32 + kChannelFrame) * LoadFloat(kRealRateScale);
    const float minimum = LoadFloat(kAlmostNothing);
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
    const float zero = LoadFloat(kZero);
    // No animation, or one without frames: 0
    if (!*animation)
        return zero;
    const float count = float((*animation)->frame_count);
    if (!(count > zero))
        return zero;
    // How far through it is: the frame it is at, divided by how many there are. Never more than 1
    const float progress = LoadFloat(ctx.r3.u32 + kChannelFrame) / count;
    if (!(progress > zero))
        return zero;
    const float one = LoadFloat(kOne);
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
    const float none = LoadFloat(kRealNoKeyframe);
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
    return float(frame) * LoadFloat(kRealSecondsPerTick);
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
        uint32_t chosen = Load32(blend + kBlendBaseId);
        int32_t weight = 0;
        // All weights together are 8192; the base animation has what the other two leave
        int32_t baseWeight = 8192;
        if (Load16(blend + kBlendFirstId + 2) < 0x8000)
        {
            int32_t first = LoadS16(blend + kBlendFirstWeight);
            if (first > 0)
            {
                chosen = Load32(blend + kBlendFirstId);
                weight = first;
                baseWeight = int16_t(8192 - first);
            }
        }
        if (Load16(blend + kBlendSecondId + 2) < 0x8000)
        {
            int32_t second = LoadS16(blend + kBlendSecondWeight);
            // Always keep the one with the largest weight so far
            if (second > weight)
            {
                chosen = Load32(blend + kBlendSecondId);
                weight = second;
                baseWeight = int16_t(baseWeight - second);
            }
        }
        if (baseWeight > weight)
            chosen = Load32(blend + kBlendBaseId);
        return chosen;
    }
}

// Gives which of up to three mixed animations has the largest part.
//   In:  r3 channel
//   Out: r3 = the animation's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(821022B8, animation_get_dominant_animation, {
    // The number of the one with the largest part. Below 0: there is none
    const uint32_t id = DominantAnimationId(ctx.r3.u32);
    if (int16_t(uint16_t(id)) < 0)
        return 0u;
    // Look for its definition in the channel's set of animations
    std::optional<AnimationRef> found = FindAnimation(Load32(ctx.r3.u32 + kChannelGraph), id);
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
    constexpr uint32_t kManagerKindBytes = 300;
    constexpr uint32_t kKindSecondOffset = 28;
    constexpr uint32_t kSecondChannel = 176;
    const uint32_t bit = ShiftBit(ctx.r4.u32);
    const uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    const uint32_t manager = data + uint32_t(int32_t(LoadS16(data + kObjectAnimationOffset)));
    // A channel's animation has the bit (false for no animation).
    // Does the animation of one channel have it?
    auto has = [&](uint32_t channel) -> std::optional<bool> {
        // Nothing plays in this channel
        if (Load16(channel + kChannelAnimation) >= 0x8000)
            return false;
        // Find what plays, and look at its flags
        std::optional<AnimationRef> found =
            FindAnimation(Load32(channel + kChannelGraph), Load32(channel + kChannelInheritance));
        if (!found)
            return std::nullopt;
        return found->animation && (found->animation->playback_flags & bit) != 0;
    };
    std::optional<bool> first = has(manager);
    if (!first)
        return std::nullopt;
    // The first overlay ("primary"): where it is depends on the object's mixing board
    const uint32_t kind = Load32(manager + kManagerKind);
    if (kind > 2)
        return std::nullopt;  // the original reads address 28
    const uint32_t offset = Load32(kMixingBoards + kind * kManagerKindBytes + kKindSecondOffset);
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
        uint32_t resource = Call(ctx, base, tag_resource_data_get,
            groups.address + uint32_t(group) * kResourceGroupBytes + kResourceGroupHandle);
        uint32_t data = Load32(resource + kResourceMembers) + uint32_t(member) * kResourceMemberBytes;
        // There is something of its own there
        return LoadS16(data + kResourceMemberFrames) != 0;
    }
}

// Whether one of the animations a channel mixes has its data in a file that is loaded separately.
//   In:  r3 channel
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822FAE20, animation_channel_has_resource_data, {
    const uint32_t channel = ctx.r3.u32;
    if (Load8(channel + kChannelActive) == 0 || Load32(channel + kChannelGraph) == kNone ||
        Load16(channel + kChannelAnimation) >= 0x8000)
        return 0u;
    const uint32_t graph = Load32(channel + kChannelGraph);
    std::optional<bool> result = AnimationHasResourceData(ctx, base, graph, Load32(channel + kBlendBaseId));
    if (!result)
        return std::nullopt;
    // All weights together are 8192; the base animation has what the other two leave
    int32_t weight = 8192;
    if (Load16(channel + kBlendFirstId + 2) < 0x8000 && LoadS16(channel + kBlendFirstWeight) > 0)
        weight = int16_t(8192 - LoadS16(channel + kBlendFirstWeight));
    if (Load16(channel + kBlendSecondId + 2) < 0x8000 && LoadS16(channel + kBlendSecondWeight) > 0)
        weight = int16_t(weight - Load16(channel + kBlendSecondWeight));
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
        if (Load16(channel + ids[i] + 2) >= 0x8000 || LoadS16(channel + weights[i]) <= 0)
            continue;
        std::optional<bool> blended = AnimationHasResourceData(ctx, base, graph, Load32(channel + ids[i]));
        if (!blended)
            return std::nullopt;
        any = any || *blended;
    }
    return any ? 1u : 0u;
})

H3_GAME_FUNCTION(822FAE20, animation_channel_has_resource_data);

// The same for an animation state: takes the first of its two channels that plays something.
//   In:  r3 animation state
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8210A968, animation_state_has_resource_data, {
    const uint32_t state = ctx.r3.u32;
    // The second one goes first
    for (uint32_t channel : { state + 52, state })
    {
        if (Load8(channel + kChannelActive) == 0 || Load32(channel + kChannelGraph) == kNone ||
            Load16(channel + kChannelAnimation) >= 0x8000)
            continue;
        return Call(ctx, base, animation_channel_has_resource_data, channel);
    }
    return 0u;
})

// Gives after how many seconds a channel's animation will end.
//   In:  r3 channel
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(822FBB38, animation_channel_get_seconds_remaining, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kAlmostNothing = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealFramesPerSecond = 0x8202AF7C;  // 30.0
    namespace objects = h3::native::objects;
    // Frames per second: the speed (1 is normal) times 30
    const float rate = float(Real(ctx.r3.u32 + 20) * Real(kRealFramesPerSecond));
    Call(ctx, base, animation_channel_get_frames_remaining, ctx.r3.u32);
    const double frames = ctx.f1.f64;
    const float minimum = LoadFloat(kAlmostNothing);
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
            if (inheritance < int32_t(Load32(graphAddress + 128)))
            {
                uint32_t datum = Load32(Load32(graphAddress + 132) + uint32_t(inheritance) * 48 + 12);
                if (datum != kNone)
                    graph = RawTagAddress(datum);
            }
        }
        if (graph == 0)
            return {};
        // An animation has 136 bytes
        return { graph, Load32(graph + 84) + uint32_t(animation) * kAnimationBytes };
    }
}

// Gives the animation that belongs to the two numbers.
//   In:  r3 address of the graph; r4 the two numbers (see above)
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(822FC408, animation_graph_get_animation, {
    return GuestFindAnimation(ctx.r3.u32, ctx.r4.u32).animation;
})

H3_GAME_FUNCTION(822FCB30, animation_resource_group_get);

// Whether an animation has its data in a file that is loaded separately.
//   In:  r3 address of the graph; r4 the two numbers (see above)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8210A9F8, animation_graph_animation_has_resource_data, {
    GuestAnimation found = GuestFindAnimation(ctx.r3.u32, ctx.r4.u32);
    if (found.animation == 0)
        return std::nullopt;  // the original reads through null
    // In which group is it, and where in there?
    const uint32_t group = uint32_t(int32_t(LoadS16(found.animation + 40)));
    const uint32_t member = uint32_t(int32_t(LoadS16(found.animation + 42)));
    const uint32_t data = Call(ctx, base, animation_resource_group_get, found.graph, group, member);
    return LoadS16(data + 14) != 0 ? 1u : 0u;
})

// Whether something happens during an animation (a sound, an effect).
//   In:  r3 address of the graph; r4 the two numbers (see above)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821021D0, animation_graph_animation_has_frame_events, {
    if (int16_t(uint16_t(ctx.r4.u32)) < 0)
        return 0u;
    const uint32_t animation = GuestFindAnimation(ctx.r3.u32, ctx.r4.u32).animation;
    if (animation == 0)
        return std::nullopt;  // the original reads through null
    // 0xFFFF is "none"
    return Load16(animation + 36) != 0xFFFF || Load16(animation + 38) != 0xFFFF ? 1u : 0u;
})

H3_GAME_FUNCTION(82361B20, object_get_keyframe_state);

// Whether the animation an object plays lets it do something else now. While it changes weapons, for example, only a
// part of the animation does.
//   In:  r3 object, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82362A88, object_animation_mode_allows, {
    const uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return 1u;
    const uint32_t data = objects::ObjectData(ctx, object);
    const uint32_t channel = data + uint32_t(int32_t(LoadS16(data + 336)));
    const uint32_t mode = Load32(channel + 144);
    const bool playing = Load8(channel + kChannelActive) != 0 && Load32(channel + kChannelGraph) != kNone &&
        Load16(channel + kChannelAnimation) < 0x8000;
    // It plays nothing, or this may always be interrupted
    if (!playing || ((Load8(channel + 50) >> 2) & 1) != 0)
        return 1u;
    // 96: allowed until the moment comes; 97: allowed from then on
    if (mode == names::kOpening)
        return Call(ctx, base, object_get_keyframe_state, object, 1u) == 2 ? 1u : 0u;
    if (mode == names::kClosing)
        return Call(ctx, base, object_get_keyframe_state, object, 1u) == 1 ? 1u : 0u;
    return 1u;
})

H3_GAME_FUNCTION(821214B0, animation_search_modes);

namespace
{
    // sub_821214B0's lookup: the s16 at +2 of the 4-byte result it writes (into a GuestFrame here, as the callers'
    // stack buffer), negative when nothing matches. r9 / r10 are 0, as both callers pass them.
    int32_t AnimationGraphFind(PPCContext& ctx, uint8_t* base, uint32_t graph, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
    {
        // The function writes its answer into memory, so it needs some room on the stack
        GuestFrame frame(ctx, base, 16);
        uint32_t out = frame.Address(0);
        Call(ctx, base, animation_search_modes, out, graph, a, b, c, d);
        return LoadS16(out + 2);
    }
}

// Whether an object has a certain animation.
//   In:  r3 object; r4 mode; r5 and r6 kind of weapon; r7 the animation's name. 226 for the ones it has now
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82355460, object_animation_exists, {
    const uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    const uint32_t state = data + uint32_t(int32_t(LoadS16(data + 336)));
    uint32_t mode = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, d = ctx.r7.u32;
    // 138 is the usual mode, "combat"
    // 226 stands for "the one it has now". Without one it is the usual one
    if (mode == names::kCurrent)
    {
        mode = Load32(state + 132);
        if (mode == kNone)
            mode = 138;
    }
    else if (mode == 1)
        mode = 138;
    // The same for the other two parts of the name
    if (b == 226)
        b = Load32(state + 136);
    if (c == 226)
        c = Load32(state + 140);
    // Look it up
    const uint32_t graph = RawTagAddress(Load32(state + 124));
    return AnimationGraphFind(ctx, base, graph, mode, b, c, d) >= 0 ? 1u : 0u;
})

// Whether a unit has animations for leaning when it is accelerated: "acc_front_back", "acc_left_right" or "acc_up_down".
//   In:  r3 animation state
//   Out: r3 = 1 when there is at least one of them, else 0
// (name unconfirmed)
H3_REPLACE_INT(8228EC88, unit_has_acceleration_animations, {
    const uint32_t state = ctx.r3.u32;
    const uint32_t graph = RawTagAddress(Load32(state + 124));
    // One of the three is enough
    for (uint32_t action : { 81u, 82u, 83u })
        if (AnimationGraphFind(ctx, base, graph, Load32(state + 132), Load32(state + 136),
                Load32(state + 140), action) >= 0)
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
        if (Load8(channel + kChannelActive) == 0 || Load32(channel + kChannelGraph) == kNone ||
            Load16(channel + kChannelAnimation) >= 0x8000)
            return 0u;
        // Which animation does it play?
        uint32_t animation = GuestFindAnimation(RawTagAddress(Load32(channel + kChannelGraph)),
            Load32(channel + kChannelInheritance)).animation;
        if (animation == 0)
            return std::nullopt;
        // Look for the event: when does it happen?
        uint16_t type = (primary & 0xFF) != 0 ? kFrameEventPrimaryKeyframe : kFrameEventSecondaryKeyframe;
        int32_t count = int32_t(Load32(animation + 44));
        uint32_t events = Load32(animation + 48);
        int32_t frame = -1;
        for (int32_t i = 0; i < count; i++)
            if (Load16(events + uint32_t(i) * 4) == type)
            {
                frame = LoadS16(events + uint32_t(i) * 4 + 2);
                break;
            }
        if (frame == -1)
            return 0u;
        // Which frame is it at now?
        int32_t current = TruncateToInt32(Real(channel + kChannelFrame24));
        return frame > current ? 2u : 1u;
    }

    // sub_820DC770: the animation state has a graph (+124 not NONE), flag bit 6 of its u16 at +128, and a playing
    // channel (name unconfirmed).
    bool StateKeyframesEnabled(uint32_t state)
    {
        if (Load32(state + 124) == kNone || ((Load16(state + 128) >> 6) & 1) == 0)
            return false;
        // And it has to play something
        return Load8(state + kChannelActive) != 0 && Load32(state + kChannelGraph) != kNone &&
            Load16(state + kChannelAnimation) < 0x8000;
    }
}

// Whether the important moment of a channel's animation is still to come.
//   In:  r4 channel; r5 1 for the first kind of moment, 0 for the second
//   Out: r3 = 0 (it has none), 1 (it has been) or 2 (still to come)
// (name unconfirmed)
H3_REPLACE_INT(823619D0, animation_channel_get_keyframe_state, {
    ppc::FlushModeOff flushModeOff(ctx);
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
    const uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    const uint32_t state = data + uint32_t(int32_t(LoadS16(data + 336)));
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
H3_REPLACE_INT(820DBA18, animation_graph_iterator_next, {
    const uint32_t animations = ctx.r3.u32, cursor = ctx.r4.u32;
    constexpr uint32_t kEntryBytes = 40;
    const uint32_t next = Load16(cursor + 42) + 1, graph = TagData(Load32(animations + 124));
    // That was the last one
    const int32_t index = int16_t(next);
    if (index >= int32_t(Load32(graph + 104)))
        return 0;
    const uint32_t entry = Load32(graph + 108) + uint32_t(index) * kEntryBytes;
    // Copy what this entry says into the cursor, for the caller
    const auto CopyReal = [&](uint32_t to, uint32_t from) { StoreFloat(cursor + to, Real(entry + from)); };
    Store16(cursor + 42, next);
    Store32(cursor + 36, Load32(entry + 4));
    CopyReal(16, 20);
    CopyReal(12, 16);
    Store32(cursor, Load32(entry + 8));
    CopyReal(8, 12);
    Store32(cursor + 32, uint32_t(index));
    Store32(cursor + 4, Load32(entry + 24));
    CopyReal(28, 36);
    CopyReal(24, 32);
    CopyReal(20, 28);
    return 1;
})

// Lets a channel play another animation.
//   In:  r3 channel; r4 which one {+0 graph, +4 its name, +8 the two numbers}, or 0 for none
//   Out: r3 = 1 when it plays something now, else 0
// (name unconfirmed)
H3_REPLACE_INT(820ED968, animation_channel_set_animation, {
    const uint32_t channel = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // First empty it
    Store32(channel, kNone);
    Store32(channel + 4, kNone);
    Store32(channel + 8, kNone);
    Store16(channel + 12, 0);
    Store8(channel + 14, 0);
    if (wish != 0 && Load32(wish) != kNone && Load32(wish) != 0 && Load16(wish + 10) < 0x8000)
    {
        // The graph, which animation of it, its bits, its name, and how important it is
        Store32(channel, Load32(wish));
        Store32(channel + 8, Load32(wish + 8));
        Store16(channel + 12, Load16(wish + 12));
        Store32(channel + 4, Load32(wish + 4));
        Store8(channel + 14, Load8(wish + 14));
        // No name is given: take it from the animation itself
        if (Load32(channel + 4) == kNone && Load16(channel + 10) < 0x8000)
        {
            const uint32_t animation = Call(ctx, base, animation_graph_get_animation, TagData(Load32(channel)), Load32(channel + 8));
            if (animation != 0)
                Store32(channel + 4, Load32(animation));
        }
    }
    return AnimationIsPlaying(channel);
})

#endif
