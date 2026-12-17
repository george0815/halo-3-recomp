// A sound source's distance parameters (docs/ROADMAP.md 6.4 sound state;
// address 820F9188), decompiled as H3_REPLACE_STORES (replace.h). Its
// callees are verified natives (sound_definitions.cpp: dont-play /
// minimum / maximum distance 820F8C08 / 820F9298 / 820F8B88, each with LR
// and a 96-byte frame; sound_classes.cpp: sound_class_get 820F8500,
// frameless), inlined as their originals read guest memory: the sound's
// tag (+12 s16 playback index into the gestalt at 0x827E3640 +16, 68-byte
// playbacks; +2 s8 class), the playback's internal flag word choosing the
// class's value. Their frames and ours are recorded. Values are lfs /
// stfs copies (objects::FloatRegisterBits); no float arithmetic. Reads
// that follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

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

    // lis -32131 - 244 = 0x827CFF0C: the tag table (+4 a tag's address);
    // lis -32130 + 13888 = 0x827E3640: the sound gestalt (+16 playbacks);
    // lis -32131 - 2556 = 0x827CF604: the game globals (+188 count / +192
    // the sound globals element: +12 the sound classes datum); lis -32254
    // + 9500 = 0x8202251C: 0.0.
    constexpr uint32_t kTagTable = 0x827CFF0C;
    constexpr uint32_t kSoundGestalt = 0x827E3640;
    constexpr uint32_t kGameGlobals = 0x827CF604;
    constexpr uint32_t kRealZero = 0x8202251C;

    uint32_t TagAddress(const StoreOverlay& memory, uint32_t datum)
    {
        return memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x0007FFF8) + 4);
    }

    // sound_class_get (820F8500, frameless): the sound classes block (the
    // classes tag's +4) + 152 x class; nullopt when the globals have no
    // sound globals element (the original reads address 12 then).
    std::optional<uint32_t> SoundClass(const StoreOverlay& memory, int32_t soundClass)
    {
        uint32_t globals = memory.Load32(kGameGlobals);
        if (memory.Load32(globals + 188) == 0)
            return std::nullopt;
        uint32_t element = memory.Load32(globals + 192);
        uint32_t classes = TagAddress(memory, memory.Load32(element + 12));
        return memory.Load32(classes + 4) + uint32_t(soundClass * 152);
    }

    // The playback word of sound (its tag's s16 +12 into the gestalt's
    // 68-byte playbacks) and the tag.
    uint32_t Playback(const StoreOverlay& memory, uint32_t tag)
    {
        return memory.Load32(memory.Load32(kSoundGestalt) + 16) + uint32_t(int32_t(int16_t(memory.Load16(tag + 12))) * 68);
    }

    // A playback / class value: bit of the playback word set -> the class's
    // word at classOffset (r3 = the class), else the playback's at
    // playbackOffset (r3 untouched), as lfs leaves it.
    std::optional<uint32_t> SoundValue(const StoreOverlay& memory, uint32_t sound, uint32_t bit, uint32_t playbackOffset,
        uint32_t classOffset, uint32_t& r3)
    {
        uint32_t tag = TagAddress(memory, sound);
        uint32_t playback = Playback(memory, tag);
        if (((memory.Load32(playback) >> bit) & 1) == 0)
            return FloatRegisterBits(memory.Load32(playback + playbackOffset));
        std::optional<uint32_t> soundClass = SoundClass(memory, int8_t(memory.Load8(tag + 2)));
        if (!soundClass)
            return std::nullopt;
        r3 = *soundClass;
        return FloatRegisterBits(memory.Load32(*soundClass + classOffset));
    }

    // One of the distance getters called below our frame: its LR and back
    // chain (96-byte frame).
    void GetterFrame(StoreOverlay& memory, uint32_t frame, uint32_t lr)
    {
        memory.Store32(frame - 8, lr);
        memory.Store32(frame - 96, frame);
    }
}

// sound_distances_get(r3 record, r4 sound datum, r5 out) -> r3 as the
// last getter leaves it (the sound, its class, or the record): record u16
// +0 bit 3 clear -> out +0 = sound_get_dont_play_distance(r4) (playback
// +4 / class +52 by playback bit 0), out +4 = playback +8 / class +56 by
// playback bit 1; set -> out +0 / +4 = 0.0. Bit 2 -> out +8 = record +60,
// else sound_get_minimum_distance (playback +12 / class +60, bit 2). Bit 3
// -> out +12 = record +64, else sound_get_maximum_distance (playback +16 /
// class +64, bit 3). LR and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(820F9188, sound_distances_get, {
    uint32_t record = ctx.r3.u32, sound = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t r3 = record;
    uint32_t second;
    if (((memory.Load16(record) >> 3) & 1) == 0)
    {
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
        second = FloatRegisterBits(objects::Load32(kRealZero));
        memory.Store32(out + 0, second);
    }
    memory.Store32(out + 4, second);
    uint32_t value;
    if (((memory.Load16(record) >> 2) & 1) != 0)
        value = FloatRegisterBits(memory.Load32(record + 60));
    else
    {
        r3 = sound;
        GetterFrame(memory, frame, 0x820F9248);
        std::optional<uint32_t> minimum = SoundValue(memory, sound, 2, 12, 60, r3);
        if (!minimum)
            return std::nullopt;
        value = *minimum;
    }
    memory.Store32(out + 8, value);
    if (((memory.Load16(record) >> 3) & 1) != 0)
        value = FloatRegisterBits(memory.Load32(record + 64));
    else
    {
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
