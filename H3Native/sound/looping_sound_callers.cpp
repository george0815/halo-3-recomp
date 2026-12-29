// Taking a sound off the list of those that belong together.
//
// A looping sound has several parts ("tracks"), and each can play several sounds at once. These form a ring: each knows
// the one before and the next.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_sound.h"

#include <cstdint>

H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load32;
    using objects::Load8;
}

// Takes a sound that is over off its looping sound.
//   In:  r3 looping sound; r4 sound {+100 what it is counted for, +104 which part, +106 a byte, +116 and +120 the one before and the next}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821F81F8, looping_sound_unlink_release, {
    const uint32_t looping = ctx.r3.u32, sound = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kSoundBytes = 192, kPartBytes = 36;
    const auto Sound = [](uint32_t handle) { return Element(Load32(kPlayedSounds), handle, kSoundBytes); };
    const uint32_t owner = cseries::DatumTryAndGet(Load32(kLoopingSoundTable), looping), data = Sound(sound), part = Signed8(Load8(data + 104));
    // Is it the only one in the ring? If not, let its two neighbors point to each other
    uint32_t other = kNone;
    if (const uint32_t before = Load32(data + 116); before != sound)
    {
        Store32(Sound(Load32(data + 120)) + 116, before);
        Store32(Sound(before) + 120, Load32(data + 120));
        other = Load32(data + 116);
    }
    // One less {+93 how many}. If the part pointed to this one, let it point to another
    if (owner != 0)
    {
        Store8(owner + 93, Load8(owner + 93) - 1);
        const uint32_t first = owner + 148 + part * kPartBytes;
        if (Load32(first) == sound)
            Store32(first, other);
    }
    // Some are counted as well, so that not too many of the same kind play at once {+3 flags in the lower 2 bits, the count in the others}
    const uint32_t counted = Load32(data + 100);
    if (counted == kNone)
        return ctx.r3.u32;
    const uint32_t entry = Call(ctx, base, datum_try_and_get, Load32(kSoundImpulses), counted);
    if (entry != 0 && Load8(data + 106) == 0xFF && Load32(entry + 4) != kNone)
        Store8(entry + 3, ((Load8(entry + 3) - 4) & 0xFC) | (Load8(entry + 3) & 2));
    return ctx.r3.u32;
})
