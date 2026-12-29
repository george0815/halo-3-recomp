// Which variants of a sound may play. A sound has several recordings (variants, or "permutations"), so that it isn't
// always just the same.
//
// The numbers are stored one after the other with only as many bits as each needs.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cstdint>

H3_GAME_FUNCTION(820FA378, sound_packed_value_get);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
}

// Gives which variants of a sound may play, one bit each, from the table of all sounds.
//   In:  r3 sound {+2 class}; r4 its entry {+6 where its bits begin in the table, counted in bits, +8 how many bits there are, for two
//          languages}
//   Out: r3 = the bits, or 0 when there is nothing to choose
// (name unconfirmed)
H3_REPLACE_INT(820FA378, sound_packed_value_get, {
    const uint32_t sound = ctx.r3.u32, entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t bitsAt = frame.Address(0);
    Store32(bitsAt, 0);
    // Which class does the sound have? Some classes don't do this
    const uint32_t globals = Load32(kGameGlobalsTag);
    const uint32_t classesTag = Load32((Load32(globals + 188) != 0 ? Load32(globals + 192) : 0) + 12);
    const uint32_t soundClass = Load32(TagData(classesTag) + 4) + Signed8(Load8(sound + 2)) * 152;
    if ((Load16(soundClass + 10) >> 5 & 1) != 0)
        return 0;
    // One bit for each variant. There are two counts, for two languages or settings
    const uint32_t counts = Load32(entry + 8);
    const uint32_t variants = Load8(kSoundTags + 4) != 0 ? counts >> 26 : counts >> 20 & 0x3F;
    // Only one variant: nothing to choose
    if (variants <= 1)
        return 0;
    // Whole bytes, rounded up (8 bits in each)
    Call(ctx, base, memory_copy, bitsAt, Load32(Load32(kSoundTags) + 112) + (Load16(entry + 6) >> 3), (variants + 7) >> 3);
    // The table keeps the lowest byte first; this processor wants it last
    return __builtin_bswap32(Load32(bitsAt));
})

// Gives which variants of a sound may play: those that were noted when it began, or else from the table of all sounds.
//   In:  r3 sound {+6 its first entry}; r4 where its flags are; r5 the sound that plays {+96, +152 notes, 36 bytes each}; r6 which note; r7
//          which entry; r8 1 to clear the note
//   Out: r3 = the bits, or 0
// (name unconfirmed)
H3_REPLACE_INT(821F9590, sound_record_value_get, {
    const uint32_t sound = ctx.r3.u32, flagsAt = ctx.r4.u32, playing = ctx.r5.u32, note = ctx.r6.u32, entry = ctx.r7.u32, clearsNote = ctx.r8.u32;
    // Were notes made for this sound when it began?
    if ((Load32(flagsAt) & 0x30) != 0 && Load32(playing + 96) != kNone)
    {
        const uint32_t noteAt = playing + note * 36 + 152, bits = Load32(noteAt);
        if (True(clearsNote))
            Store32(noteAt, 0);
        return bits;
    }
    // No: look it up. The sound says where its part of the table begins, 12 bytes for each entry
    const uint32_t index = SignedShort(sound + 6) + Signed16(entry);
    return Call(ctx, base, sound_packed_value_get, sound, Load32(Load32(kSoundTags) + 64) + index * 12);
})
