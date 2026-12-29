// Sounds that have to be the same for everybody ("deterministic"): their length matters to the game, so the player's own
// language must not change them.
//
// These functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game_function.h"
#include "guest_call.h"
#include "memory.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/variables_sound.h"

H3_GAME_FUNCTION(820FA480, sound_get_nondeterministic_value);

namespace
{
    using namespace h3::native::vars;
    namespace host = h3::native::tags::host;
    constexpr uint16_t kDeterministic = 1u << 5;  // sound class flags (Assembly's sncl plugin)
    constexpr uint32_t kSoundClassIndex = 2;      // sound definition: s8 class
    constexpr uint32_t kPlaybackValue = 4;        // r3's s8 at +4
}

// Gives a byte of a sound's data, unless the sound has to be the same for everybody.
//   In:  r3 the data {+4 the byte}; r4 the sound's definition {+2 class}
//   Out: r3 = the byte, or -1
// (name unconfirmed)
H3_REPLACE_INT(820FA480, sound_get_nondeterministic_value, {
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals || globals->globals.sound_globals.storedCount == 0 || globals->globals.sound_globals.count <= 0)
        return std::nullopt;  // the original reads through a null element then
    // The game's globals name the tag with all classes of sounds
    uint32_t datum = globals->globals.sound_globals[0].sound_classes.datum;
    const auto* classes = h3::native::tags::TagBySlotOf<host::sound_classes_tag>(datum & 0xFFFF);
    if (!classes)
        return std::nullopt;
    int32_t index = int8_t(uint8_t(h3::GuestRef<uint8_t>(ctx.r4.u32 + kSoundClassIndex)));
    const auto& block = classes->sound_classes.sound_classes;
    if (index < 0 || index >= block.count)
        return std::nullopt;
    // Its class says so
    if (block[index].flags & kDeterministic)
        return 0xFFFFFFFFu;
    return uint32_t(int32_t(int8_t(uint8_t(h3::GuestRef<uint8_t>(ctx.r3.u32 + kPlaybackValue)))));
})

// The same for one of the pitch ranges of a sound.
//   In:  r3 the sound's definition; r4 address of flags; r5 which pitch range
//   Out: r3 = the byte, or -1
// (name unconfirmed)
H3_REPLACE_INT(821F96C8, sound_permutation_get_nondeterministic_value, {
    uint32_t sound = ctx.r3.u32;
    uint32_t flags = h3::GuestRef<uint32_t>(ctx.r4.u32);
    // The caller doesn't want any
    if (flags & 0x30)
        return 0xFFFFFFFFu;
    // 12 bytes for each pitch range; the sound says where its first one is
    uint32_t entries = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(kSoundTags)) + 64);
    uint32_t index = uint32_t(int32_t(int16_t(uint16_t(h3::GuestRef<uint16_t>(sound + 6))))) + ctx.r5.u32;
    uint32_t value = h3::native::Call(ctx, base, sound_get_nondeterministic_value, entries + index * 12, sound);
    return uint32_t(int32_t(int16_t(uint16_t(value))));
})

#endif
