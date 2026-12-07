// Looping sound writers (docs/ROADMAP.md 6.4 simulation, sound): a
// reference count bump on a looping sound's owner record, decompiled as
// H3_REPLACE_STORES (replace.h). Its callee datum_try_and_get (820AC7C0,
// verified) is inlined as its native computes it (DatumTryAndGet), so the
// body calls nothing. Its frame (LR at -8, back chain at -96) is recorded.
// Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    // lis -32131 (0x827D0000) + 7948: the looping sounds array (192-byte
    // elements; object_state_writers.cpp's 82200008); lis -32130
    // (0x827E0000) + 13904: the owners' data array.
    constexpr uint32_t kSoundArray = 0x827D1F0C;
    constexpr uint32_t kOwnerArray = 0x827E3650;
}

// looping_sound_count_reference(r3 owner handle, r5 sound, r6 record) ->
// r3: nothing (r3 as it came) when the sound's u16 +4 has bit 0x80 and
// its s32 +184 is above +188; else r3 = datum_try_and_get(owners, r3)
// and, when found, the byte at owner + 162 + 36 x s8 (record +4) += 1
// (name unconfirmed).
H3_REPLACE_STORES(821F8030, looping_sound_count_reference, {
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    uint32_t sound = objects::Load32(objects::Load32(kSoundArray) + 68) + (ctx.r5.u32 & 0xFFFF) * 192;
    bool full = ((objects::Load16(sound + 4) >> 7) & 1) != 0
        && int32_t(objects::Load32(sound + 184)) > int32_t(objects::Load32(sound + 188));
    if (full)
        return ctx.r3.u32;
    uint32_t owner = h3::native::cseries::DatumTryAndGet(objects::Load32(kOwnerArray), ctx.r3.u32);
    if (owner == 0)
        return 0u;
    int32_t slot = objects::LoadS8(ctx.r6.u32 + 4);
    uint32_t counter = owner + uint32_t(slot) * 36 + 162;
    stores.Store8(counter, uint8_t(objects::Load8(counter) + 1));
    return owner;
})
