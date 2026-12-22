// Sounds that go on until somebody stops them: music, an engine, the wind.
//
// This function reads the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, it lets the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kNone = 0xFFFFFFFF;
    // Sound classes (the 'snd!' Sound Class enum).
    constexpr int32_t kSoundClassMusic = 32;
    constexpr int32_t kSoundClassCinematicMusic = 38;
}

// Whether a looping sound is music. Music has its own volume setting.
//   In:  r3 looping sound
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82200850, looping_sound_has_music, {
    uint32_t looping = ctx.r3.u32;
    if (looping == kNone)
        return std::nullopt;
    const auto* tag = h3::native::tags::TagBySlotOf<host::sound_looping_tag>(looping & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& tracks = tag->sound_looping.tracks;
    if (tracks.storedCount <= 0)
        return 0u;
    if (tracks.storedCount > tracks.count || tracks.storedCount > 0x7FFF)
        return std::nullopt;  // (the original's index is a short)
    for (int32_t i = 0; i < tracks.count; i++)
    {
        // Is one of its parts of the class music?
        uint32_t sound = tracks[i].loop.datum;
        if (sound == kNone)
            continue;
        // The part is a sound of its own, and that has the class
        const host::sound_tag* soundTag = h3::native::tags::TagBySlotOf<host::sound_tag>(sound & 0xFFFF);
        if (!soundTag)
            return std::nullopt;
        int32_t soundClass = soundTag->sound.sound_class;
        if (soundClass == kSoundClassMusic || soundClass == kSoundClassCinematicMusic)
            return 1u;
    }
    return 0u;
})

#endif
