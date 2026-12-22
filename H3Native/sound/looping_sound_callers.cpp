// Taking a sound off the list of those that belong together.
//
// A looping sound has several parts ("tracks"), and each can play several sounds at once. These form a ring: each knows
// the one before and the next.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kLoopingSounds = 0x827D1F0C;  // the looping sounds, 192 bytes each
    constexpr uint32_t kOwners = 0x827E3650;  // the sounds that play, 292 bytes each
    constexpr uint32_t kCounted = 0x827E364C;  // an array of what is counted, 28 bytes each

    // datum_try_and_get (sub_820AC7C0) through memory.
    uint32_t TryAndGet(const StoreOverlay& memory, uint32_t array, uint32_t handle)
    {
        if (handle == 0xFFFFFFFF)
            return 0;
        int32_t index = int32_t(handle & 0xFFFF);
        if (index >= int32_t(memory.Load32(array + 56)))
            return 0;
        uint32_t element = memory.Load32(array + 36) * uint32_t(index) + memory.Load32(array + kElements);
        // The upper half of a handle has to be the element's number (salt), or it is an old handle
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

// Takes a sound that is over off its looping sound.
//   In:  r3 looping sound; r4 sound {+100 what it is counted for, +104 which part, +116 and +120 before and next}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821F81F8, looping_sound_unlink_release, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, handle = ctx.r4.u32;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    uint32_t owner = TryAndGet(memory, memory.Load32(kOwners), ctx.r3.u32);
    uint32_t record = Sound(memory, handle) + 100;
    int32_t slot = int8_t(memory.Load8(record + 4));
    uint32_t replacement = 0xFFFFFFFF;
    // Is it the only one in the ring? If not, let its two neighbors point to each other
    uint32_t previous = memory.Load32(record + 16);
    if (previous != handle)
    {
        uint32_t next = memory.Load32(record + 20);
        memory.Store32(Sound(memory, next) + 116, previous);
        memory.Store32(Sound(memory, previous) + 120, memory.Load32(record + 20));
        replacement = memory.Load32(record + 16);
    }
    // One less. If the part pointed to this one, let it point to another
    if (owner != 0)
    {
        memory.Store8(owner + 93, uint8_t(memory.Load8(owner + 93) - 1));
        uint32_t entry = owner + uint32_t(slot) * 36;
        if (memory.Load32(entry + 148) == handle)
            memory.Store32(entry + 148, replacement);
    }
    uint32_t result = ctx.r3.u32;
    // Some are counted as well, so that not too many of the same kind play at once
    uint32_t counted = memory.Load32(record + 0);
    if (counted == 0xFFFFFFFF)
        return result;
    result = TryAndGet(memory, memory.Load32(kCounted), counted);
    if (result == 0 || memory.Load8(record + 6) != 255 || memory.Load32(result + 4) == 0xFFFFFFFF)
        return result;
    uint32_t byte = memory.Load8(result + 3);
    // The upper 6 bits of this byte are the count
    uint32_t count = (byte >> 2) - 1;
    byte = (byte & ~0xFCu) | ((count << 2) & 0xFC);
    memory.Store8(result + 3, uint8_t(byte & 0xFE));
    return result;
})
