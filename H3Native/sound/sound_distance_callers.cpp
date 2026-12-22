// From how far away a sound can be heard.
//
// There are several distances: right next to it (not at all), from there on (it gets louder), full, and the farthest at
// which it can still be heard. A sound can have its own, or those of its class (footsteps, voices, music...).
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;

    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kSoundGestalt = 0x827E3640;  // the file with what is known about all sounds; +4 which way its numbers are stored
    constexpr uint32_t kGameGlobals = 0x827CF604;  // the game's globals: values that count for the whole game
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0

    uint32_t TagAddress(const StoreOverlay& memory, uint32_t datum)
    {
        return memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x0007FFF8) + 4);
    }

    // The settings of a class of sounds (152 bytes each). No value when there are none
    std::optional<uint32_t> SoundClass(const StoreOverlay& memory, int32_t soundClass)
    {
        // From the game's globals to the list of classes
        uint32_t globals = memory.Load32(kGameGlobals);
        if (memory.Load32(globals + 188) == 0)
            return std::nullopt;
        uint32_t element = memory.Load32(globals + 192);
        uint32_t classes = TagAddress(memory, memory.Load32(element + 12));
        return memory.Load32(classes + 4) + uint32_t(soundClass * 152);
    }

    // How a sound is to be played. Its definition says which entry of the table it is
    uint32_t Playback(const StoreOverlay& memory, uint32_t tag)
    {
        return memory.Load32(memory.Load32(kSoundGestalt) + 16) + uint32_t(int32_t(int16_t(memory.Load16(tag + 12))) * 68);
    }

    // A value of a sound: a bit says whether it comes from its class, or whether it has its own
    std::optional<uint32_t> SoundValue(const StoreOverlay& memory, uint32_t sound, uint32_t bit, uint32_t playbackOffset,
        uint32_t classOffset, uint32_t& r3)
    {
        uint32_t tag = TagAddress(memory, sound);
        // A bit for each distance says: from the class, or its own
        uint32_t playback = Playback(memory, tag);
        if (((memory.Load32(playback) >> bit) & 1) == 0)
            return FloatRegisterBits(memory.Load32(playback + playbackOffset));
        std::optional<uint32_t> soundClass = SoundClass(memory, int8_t(memory.Load8(tag + 2)));
        if (!soundClass)
            return std::nullopt;
        r3 = *soundClass;
        return FloatRegisterBits(memory.Load32(*soundClass + classOffset));
    }

    // One of the distance getters called below our frame: its LR and back chain (96-byte frame).
    void GetterFrame(StoreOverlay& memory, uint32_t frame, uint32_t lr)
    {
        // What the function that is called here in the original leaves on the stack
        memory.Store32(frame - 8, lr);
        memory.Store32(frame - 96, frame);
    }
}

// Gives the four distances of a sound.
//   In:  r3 how it plays {+0 flags, +60 and +64 its own distances}; r4 sound; r5 where to put the four
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820F9188, sound_distances_get, {
    uint32_t record = ctx.r3.u32, sound = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t r3 = record;
    uint32_t second;
    // Flag 8: the caller gives the farthest one; then it can be heard right next to it, too
    if (((memory.Load16(record) >> 3) & 1) == 0)
    {
        // Else take both from the sound's own settings
        r3 = sound;
        GetterFrame(memory, frame, 0x820F91B4);
        std::optional<uint32_t> value = SoundValue(memory, sound, 0, 4, 52, r3);
        if (!value)
            return std::nullopt;
        memory.Store32(out + 0, *value);
        std::optional<uint32_t> next = SoundValue(memory, sound, 1, 8, 56, r3);
        if (!next)
            return std::nullopt;
        second = *next;
    }
    else
    {
        // 0: it can be heard at its loudest right away
        second = FloatRegisterBits(objects::Load32(kRealZero));
        memory.Store32(out + 0, second);
    }
    memory.Store32(out + 4, second);
    uint32_t value;
    // Flag 4: the caller gives this one
    if (((memory.Load16(record) >> 2) & 1) != 0)
        value = FloatRegisterBits(memory.Load32(record + 60));
    else
    {
        // Otherwise ask the sound's definition: from how near on it is at its loudest
        r3 = sound;
        GetterFrame(memory, frame, 0x820F9248);
        std::optional<uint32_t> minimum = SoundValue(memory, sound, 2, 12, 60, r3);
        if (!minimum)
            return std::nullopt;
        value = *minimum;
    }
    memory.Store32(out + 8, value);
    // The same for how far away it can still be heard: flag 8 when the caller gives it
    if (((memory.Load16(record) >> 3) & 1) != 0)
        value = FloatRegisterBits(memory.Load32(record + 64));
    else
    {
        // Else take it from the sound's own settings
        r3 = sound;
        GetterFrame(memory, frame, 0x820F9280);
        std::optional<uint32_t> maximum = SoundValue(memory, sound, 3, 16, 64, r3);
        if (!maximum)
            return std::nullopt;
        value = *maximum;
    }
    memory.Store32(out + 12, value);
    return r3;
})
