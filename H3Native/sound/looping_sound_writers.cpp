// Counting the sounds of a looping sound.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_sound.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS8;
    using namespace h3::native::vars;
}

// Counts one more sound for a part of a looping sound, unless that sound has run too long.
//   In:  r3 looping sound; r5 sound {+4 flags, +184 and +188 how long and how long at most}; r6 {+4 which part}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(821F8030, looping_sound_count_reference, {
    // The original leaves this on the stack too
    Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    const uint32_t sound = Load32(Load32(kPlayedSounds) + 68) + (ctx.r5.u32 & 0xFFFF) * 192;
    const bool full = ((Load16(sound + 4) >> 7) & 1) != 0
        && int32_t(Load32(sound + 184)) > int32_t(Load32(sound + 188));
    if (full)
        return ctx.r3.u32;
    // Does the looping sound still exist?
    const uint32_t owner = cseries::DatumTryAndGet(Load32(kLoopingSoundTable), ctx.r3.u32);
    if (owner == 0)
        return 0u;
    const int32_t slot = LoadS8(ctx.r6.u32 + 4);
    const uint32_t counter = owner + uint32_t(slot) * 36 + 162;
    Store8(counter, uint8_t(Load8(counter) + 1));
    return owner;
})
