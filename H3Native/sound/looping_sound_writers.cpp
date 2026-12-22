// Counting the sounds of a looping sound.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    constexpr uint32_t kSoundArray = 0x827D1F0C;  // the looping sounds, 192 bytes each
    constexpr uint32_t kOwnerArray = 0x827E3650;  // the sounds that play, 292 bytes each
}

// Counts one more sound for a part of a looping sound, unless that sound has run too long.
//   In:  r3 looping sound; r5 sound {+4 flags, +184 and +188 how long and how long at most}; r6 {+4 which part}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821F8030, looping_sound_count_reference, {
    // What the original function leaves on the stack
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    uint32_t sound = objects::Load32(objects::Load32(kSoundArray) + 68) + (ctx.r5.u32 & 0xFFFF) * 192;
    bool full = ((objects::Load16(sound + 4) >> 7) & 1) != 0
        && int32_t(objects::Load32(sound + 184)) > int32_t(objects::Load32(sound + 188));
    if (full)
        return ctx.r3.u32;
    // Does the looping sound still exist?
    uint32_t owner = h3::native::cseries::DatumTryAndGet(objects::Load32(kOwnerArray), ctx.r3.u32);
    if (owner == 0)
        return 0u;
    int32_t slot = objects::LoadS8(ctx.r6.u32 + 4);
    uint32_t counter = owner + uint32_t(slot) * 36 + 162;
    stores.Store8(counter, uint8_t(objects::Load8(counter) + 1));
    return owner;
})
