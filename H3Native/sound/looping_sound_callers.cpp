// A looping-sound unlink over datum_try_and_get (docs/ROADMAP.md 6.4
// sound state; address 821F81F8), decompiled as H3_REPLACE_STORES
// (replace.h). datum_try_and_get (sub_820AC7C0, a verified H3_REPLACE_INT
// native, data_array.cpp) is a frameless leaf, inlined as its original
// reads guest memory (the owner lookup at the top is the same test
// written out by the compiler). The frame (LR, r31, back chain) is
// recorded. Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kElements = 68;  // data array: the elements

    // lis -32131 + 7948 = 0x827D1F0C: the looping sounds array (192-byte
    // elements; +116 / +120 the list links). lis -32130 + 13904 / 13900 =
    // 0x827E3650 / 0x827E364C: the owners array (+93 a count, 36-byte slots
    // from +148) and the counted array (28 bytes, byte +3 bits 2..7 a count).
    constexpr uint32_t kLoopingSounds = 0x827D1F0C;
    constexpr uint32_t kOwners = 0x827E3650;
    constexpr uint32_t kCounted = 0x827E364C;

    // datum_try_and_get (sub_820AC7C0) through memory.
    uint32_t TryAndGet(const StoreOverlay& memory, uint32_t array, uint32_t handle)
    {
        if (handle == 0xFFFFFFFF)
            return 0;
        int32_t index = int32_t(handle & 0xFFFF);
        if (index >= int32_t(memory.Load32(array + 56)))
            return 0;
        uint32_t element = memory.Load32(array + 36) * uint32_t(index) + memory.Load32(array + kElements);
        int32_t salt = int16_t(memory.Load16(element));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        return element;
    }

    uint32_t Sound(const StoreOverlay& memory, uint32_t handle)
    {
        return memory.Load32(memory.Load32(kLoopingSounds) + kElements) + (handle & 0xFFFF) * 192;
    }
}

// looping_sound_unlink_release(r3 owner, r4 sound) -> r3 as it came, or
// datum_try_and_get's result: LR, r31 and the 96-byte frame recorded.
// owner = the owners array's element r3 (or none); s = sound r4's +100
// record: its +16 != r4 -> unlinked (the +20 sound's +116 = +16, the +16
// sound's +120 = +20 (re-read)), replacement = +16 (re-read), else NONE;
// owner: byte +93 - 1, its slot s8 s +4 (36 bytes from +148) == r4 ->
// replacement. s +0 not NONE: the counted array's element with s byte +6
// == 255 and its +4 not NONE -> byte +3 count (bits 2..7) - 1, bit 0
// cleared (name unconfirmed).
H3_REPLACE_STORES(821F81F8, looping_sound_unlink_release, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, handle = ctx.r4.u32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    uint32_t owner = TryAndGet(memory, memory.Load32(kOwners), ctx.r3.u32);
    uint32_t record = Sound(memory, handle) + 100;
    int32_t slot = int8_t(memory.Load8(record + 4));
    uint32_t replacement = 0xFFFFFFFF;
    uint32_t previous = memory.Load32(record + 16);
    if (previous != handle)
    {
        uint32_t next = memory.Load32(record + 20);
        memory.Store32(Sound(memory, next) + 116, previous);
        memory.Store32(Sound(memory, previous) + 120, memory.Load32(record + 20));
        replacement = memory.Load32(record + 16);
    }
    if (owner != 0)
    {
        memory.Store8(owner + 93, uint8_t(memory.Load8(owner + 93) - 1));
        uint32_t entry = owner + uint32_t(slot) * 36;
        if (memory.Load32(entry + 148) == handle)
            memory.Store32(entry + 148, replacement);
    }
    uint32_t result = ctx.r3.u32;
    uint32_t counted = memory.Load32(record + 0);
    if (counted == 0xFFFFFFFF)
        return result;
    result = TryAndGet(memory, memory.Load32(kCounted), counted);
    if (result == 0 || memory.Load8(record + 6) != 255 || memory.Load32(result + 4) == 0xFFFFFFFF)
        return result;
    uint32_t byte = memory.Load8(result + 3);
    uint32_t count = (byte >> 2) - 1;
    byte = (byte & ~0xFCu) | ((count << 2) & 0xFC);
    memory.Store8(result + 3, uint8_t(byte & 0xFE));
    return result;
})
