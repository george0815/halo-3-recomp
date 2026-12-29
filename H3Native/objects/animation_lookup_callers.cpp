// Finding animations: which one plays, what happens in it at which moment, and which one comes after it.
//
// An animation is named by two numbers: in which graph (-1 is the object's own, else one it inherits from), and which one
// in there. There can be several versions of an animation, one after the other in a chain, each with how likely it is; the
// game picks one at random. A "channel" is what plays one animation.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(820ED968, animation_channel_set_animation);
H3_GAME_FUNCTION(82101F40, animation_pick_next_random_for);
H3_GAME_FUNCTION(82101FD0, animation_pick_next_random);
H3_GAME_FUNCTION(821021D0, animation_graph_animation_has_frame_events);
H3_GAME_FUNCTION(821022B8, animation_get_dominant_animation);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
}

// Notes what is still to come in an animation: which of its moments (a hit, a foot on the ground) aren't over yet.
//   In:  r3 channel {+20 speed, +24 where it is, +46 and +48 one bit for each kind of moment}; r4 1 what is still
//        to come,
//        0 what is over
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(820E0278, animation_channel_event_mask_update, {
    const uint32_t channel = ctx.r3.u32, which = ctx.r4.u32;
    constexpr uint32_t kStillToCome = 1, kNoMoments = 0x80;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    Store16(channel + 46, 0);
    if (!AnimationIsPlaying(channel) || (Load16(channel + 12) & kNoMoments) != 0)
        return channel;
    // When several are mixed, the one that weighs the most counts
    const uint32_t animation = Call(ctx, base, animation_get_dominant_animation, channel);
    if (which > kStillToCome)
        return animation;
    // Does it play backwards? Then it is the other way round
    const double now = Real(channel + 24);
    const bool isBackwards = Real(channel + 20) < Real(kZero), wantsLater = (which == kStillToCome) != isBackwards;
    const uint32_t bits = which == kStillToCome ? channel + 46 : channel + 48, count = Load32(animation + 48) == 0 ? 0 : Load32(animation + 44);
    // 4 bytes for each moment: its kind, and at which picture it is
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t moment = Load32(animation + 48) + i * 4, picture = SignedShort(moment + 2);
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(picture))));
        if (wantsLater ? ToReal(picture) > now : ToReal(picture) < now)
            Store16(bits, ShiftBit(SignedShort(moment)) | Load16(bits));
    }
    return animation;
})

// Notes that an animation has come to its end.
//   In:  r3 channel {+12 flags, +24 where it is, +50 what has happened}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(822FA840, animation_channel_check_last_frame, {
    const uint32_t channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    Store16(channel + 12, Load16(channel + 12) & ~2u);
    // Its last picture: they count from 0. (Without an animation the original reads from the address 16)
    const uint32_t animation =
        Load16(channel + 10) < 0x8000 ? Call(ctx, base, animation_graph_get_animation, TagData(Load32(channel)), Load32(channel + 8)) : 0;
    const uint32_t last = SignedShort(animation + 16) - 1;
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(last))));
    if (ToReal(last) > Real(channel + 24))
        return animation;
    // 2: it is at its end, 4: and doesn't begin again. (The original asks for that with the bit that it has just cleared)
    Store8(channel + 50, Load8(channel + 50) | 2 | 4);
    return animation;
})

// Picks one version of an animation at random. Each has how likely it is.
//   In:  r3 where to put it; r4 graph; r5 animation; r6 1 when it matters for the game
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82101FD0, animation_pick_next_random, {
    const uint32_t out = ctx.r3.u32, graph = ctx.r4.u32, handle = ctx.r5.u32, isForGame = ctx.r6.u32;
    constexpr uint32_t kNoVersion = 0xFFFF;
    const uint32_t keptAt = ctx.r1.u32 + 36;  // the original keeps the handle in the caller's part of the stack
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(keptAt, handle);
    // None, or only one version of it: it stays as it is
    if ((handle & 0xFFFF) >= 0x8000 || !True(Call(ctx, base, animation_graph_animation_has_frame_events, graph, handle)))
    {
        Store32(out, handle);
        return out;
    }
    // The upper half says whose animation it is: -1 is this graph itself, else one of those that it has animations from
    const int32_t other = int16_t(handle >> 16);
    uint32_t owner = graph;
    if (other != -1)
    {
        const uint32_t tag = other < int32_t(Load32(graph + 128)) ? Load32(Load32(graph + 132) + uint32_t(other) * 48 + 12) : kNone;
        owner = tag != kNone ? TagData(tag) : 0;
    }
    // Begin with the first one of its versions
    Store32(frame.Address(0), handle);
    if (True(Call(ctx, base, animation_graph_animation_has_frame_events, graph, handle)))
    {
        const uint32_t first = Load16(Call(ctx, base, animation_graph_get_animation, graph, handle) + 36);
        if (first != kNoVersion)
            Store16(frame.Address(2), first);
    }
    const auto Version = [&](uint32_t index) { return index == kNoVersion ? 0 : Load32(owner + 84) + Signed16(index) * 136; };
    const uint32_t firstVersion = Load32(frame.Address(0));
    Store32(keptAt, firstVersion);
    uint32_t version = Version(firstVersion & 0xFFFF);
    // +4 is how likely it is; 1 is always
    if (Real(version + 4) < Real(kOne))
    {
        // Does it matter for the game (then every console has to pick the same one), or only for the eye?
        const uint32_t state = True(isForGame) ? TlsSlot(ctx, tls::kRandomState) : h3::hooks::LocalRandomSeedAddress();
        // The game's random numbers: the upper half is the number, 0 to 65535. Make it 0 to 1
        const uint32_t next = Load32(state) * 0x19660D + 0x3C6EF35F, random = next >> 16;
        Store32(state, next);
        Store64(frame.Address(0), random);
        const double luck = Single(ToReal(random) * Real(kRandomToUnit));
        // Each version has up to which number it is taken; go on (+38 is the next one) until it fits
        while (Load16(version + 38) != kNoVersion && luck > Real(version + 4))
        {
            const uint32_t index = Load16(version + 38);
            Store16(keptAt + 2, index);
            version = Version(index);
        }
    }
    Store32(out, Load32(keptAt));
    return out;
})

// Picks one version of an animation at random, for an object's animations.
//   In:  r3 where to put it; r4 the object's animations {+124 graph, +128 flags}; r5 animation
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82101F40, animation_pick_next_random_for, {
    const uint32_t out = ctx.r3.u32, animations = ctx.r4.u32, handle = ctx.r5.u32;
    const uint32_t keptAt = ctx.r1.u32 + 36;  // the original keeps the handle in the caller's part of the stack
    GuestFrame frame(ctx, base, 32);
    Store32(keptAt, handle);
    // Unless something better is found, it stays the same
    Store32(out, handle);
    if ((handle & 0xFFFF) >= 0x8000)
        return out;
    const uint32_t graph = TagData(Load32(animations + 124));
    if (graph == 0)
        return out;
    const uint32_t isForGame = Load16(animations + 128) >> 1 & 1;
    Store32(out, Load32(Call(ctx, base, animation_pick_next_random, frame.Address(0), graph, handle, isForGame)));
    return out;
})

// Starts an animation on a channel.
//   In:  r3 the object's animations; r4 channel; r5 which one {+8 animation, +12 flags, +16 where to begin}
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
H3_REPLACE_INT(82121648, animation_channel_start, {
    const uint32_t animations = ctx.r3.u32, channel = ctx.r4.u32, wish = ctx.r5.u32;
    constexpr uint32_t kAnyVersion = 16, kFromBeginning = 4;
    GuestFrame frame(ctx, base, 64);
    const double zero = Real(kZero);
    // Takes away what plays on the channel
    const auto Empty = [&] {
        Store32(channel, kNone);
        Store32(channel + 4, kNone);
        Store32(channel + 8, kNone);
        Store16(channel + 12, 0);
        Store8(channel + 14, 0);
        StoreFloat(channel + 20, zero);
    };
    bool plays = false;
    if (Load32(animations + 124) != kNone && Load16(wish + 10) < 0x8000)
    {
        // Any version of it is all right: pick one
        if ((Load16(wish + 12) & kAnyVersion) != 0)
            Store32(wish + 8, Load32(Call(ctx, base, animation_pick_next_random_for, frame.Address(0), animations, Load32(wish + 8))));
        if ((Load16(wish + 12) & kFromBeginning) != 0)
            StoreFloat(wish + 16, zero);
        Store32(wish, Load32(animations + 124));
        Empty();
        // Try it. A channel that isn't in use stays empty
        if (True(Call(ctx, base, animation_channel_set_animation, channel, wish)))
            StoreFloat(channel + 20, Real(wish + 16));
        plays = AnimationIsPlaying(channel);
    }
    if (!plays)
        Empty();
    return plays;
})

// Picks new versions for all three animations that are mixed, when it begins again.
//   In:  r3 the object's animations; r4 channel {+8, +28, +32 animations, +12 flags}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(82102A20, animation_record_pick_next_all, {
    const uint32_t animations = ctx.r3.u32, channel = ctx.r4.u32;
    constexpr uint32_t kAnyVersion = 16, kPlaces[] = {8, 28, 32};
    GuestFrame frame(ctx, base, 48);
    if ((Load16(channel + 12) & kAnyVersion) == 0)
        return animations;
    // The main one, and the two that are mixed in
    uint32_t left = animations;
    for (const uint32_t place : kPlaces)
    {
        const uint32_t handle = channel + place;
        // Nothing is there
        if (Load16(handle + 2) >= 0x8000)
            continue;
        left = Call(ctx, base, animation_pick_next_random_for, frame.Address(0), animations, Load32(handle));
        Store32(handle, Load32(left));
    }
    return left;
})
