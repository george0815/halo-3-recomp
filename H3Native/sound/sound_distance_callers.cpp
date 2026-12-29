// From how far away a sound can be heard.
//
// There are several distances: right next to it (not at all), from there on (it gets louder), full, and the farthest at
// which it can still be heard. A sound can have its own, or those of its class (footsteps, voices, music...).
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cstdint>

H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F8B88, sound_get_maximum_distance);
H3_GAME_FUNCTION(820F8C08, sound_get_dont_play_distance);
H3_GAME_FUNCTION(820F9298, sound_get_minimum_distance);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
}

// Gives the four distances of a sound.
//   In:  r3 how it plays {+0 flags, +60 up to where it is at its loudest, +64 the farthest}; r4 sound; r5 where to put the four {below which
//          it isn't played, from where on it is at its loudest, up to where, and the farthest at which it can be heard}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820F9188, sound_distances_get, {
    const uint32_t plays = ctx.r3.u32, sound = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // The caller can give two of them
    constexpr uint32_t kHasLoudest = 4, kHasFarthest = 8, kPlaybackBytes = 68;
    const auto Has = [&](uint32_t flag) { return (Load16(plays) & flag) != 0; };
    if (Has(kHasFarthest))
    {
        // Then it can be heard right next to it, too
        StoreFloat(out, Real(kZero));
        StoreFloat(out + 4, Real(kZero));
    }
    else
    {
        Call(ctx, base, sound_get_dont_play_distance, sound);
        StoreFloat(out, ctx.f1.f64);
        // The sound's own settings, or those of its class when it has none
        const uint32_t tag = TagData(sound), playback = Load32(Load32(kSoundTags) + 16) + SignedShort(tag + 12) * kPlaybackBytes;
        const bool isOfClass = (Load32(playback) & 2) != 0;
        StoreFloat(out + 4, Real(isOfClass ? Call(ctx, base, sound_class_get, Signed8(Load8(tag + 2))) + 56 : playback + 8));
    }
    if (Has(kHasLoudest))
        StoreFloat(out + 8, Real(plays + 60));
    else
    {
        Call(ctx, base, sound_get_minimum_distance, sound);
        StoreFloat(out + 8, ctx.f1.f64);
    }
    if (Has(kHasFarthest))
        StoreFloat(out + 12, Real(plays + 64));
    else
    {
        Call(ctx, base, sound_get_maximum_distance, sound);
        StoreFloat(out + 12, ctx.f1.f64);
    }
    return ctx.r3.u32;
})
