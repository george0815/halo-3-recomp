// Which variants of a sound may play. A sound has several recordings (variants, or "permutations"), so that it isn't
// always just the same.
//
// The numbers are stored one after the other with only as many bits as each needs.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/guest_memcpy.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::cseries::Memcpy;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kPacked = 0x827E3640;  // the file with what is known about all sounds; +4 which way its numbers are stored
    constexpr uint32_t kCurrent = 0x827CF604;  // the game's globals: values that count for the whole game
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is

    constexpr uint32_t kFrame = 96;

    // The bits for a sound's variants from the table. The original calls a function for this, which leaves some
    // registers on the stack; so do we. How many bits there are is in the sound's entry; they are copied to the
    // stack, and put in the right order
    std::optional<uint32_t> PackedValue(StoreOverlay& memory, GuestStores& stores, uint32_t lr, uint64_t stack, uint32_t source,
        uint32_t entry)
    {
        uint32_t top = uint32_t(stack);
        // What the original function leaves on the stack
        stores.Store32(top - 8, lr);
        uint64_t sp = stack - kFrame;
        memory.Store32(uint32_t(sp), top);
        // Which class does the sound have? Some classes don't do this
        uint32_t current = memory.Load32(kCurrent);
        uint32_t definition = memory.Load32(current + 188) != 0 ? memory.Load32(current + 192) : 0;
        uint32_t tagIndex = memory.Load32(definition + 12);
        int32_t index = int8_t(memory.Load8(source + 2));
        uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((tagIndex << 3) & 0x7FFF8) + 4);
        uint32_t element = memory.Load32(tag + 4) + uint32_t(index * 152);
        // The original sets this word to 0 first. Note that in the same pieces in which the copy will go over it,
        // because the check compares stores by address and size
        uint32_t zero = uint32_t(sp) + 80;
        if (((memory.Load16(element + 10) >> 5) & 1) != 0)
        {
            memory.Store32(zero, 0);
            return 0u;
        }
        uint32_t bits = memory.Load32(entry + 8);
        // How many bits does it have? One for each variant; there are two sets of numbers, for two languages or
        // settings
        uint32_t width = memory.Load8(kPacked + 4) != 0 ? (bits >> 26) & 0x3F : (bits >> 20) & 0x3F;
        // Only one variant: nothing to choose
        if (int32_t(width) <= 1)
        {
            memory.Store32(zero, 0);
            return 0u;
        }
        // How many bytes is that? Rounded up. (8 bits in each)
        uint32_t size = ((width + 7) >> 3) & 0x1FFFFFFF;
        if (size >= 4)
            memory.Store32(zero, 0);
        else
            for (uint32_t i = 0; i < 4; i++)
                memory.Store8(zero + i, 0);
        uint32_t from = ((uint32_t(memory.Load16(entry + 6)) >> 3) & 0x1FFFFFFF) + memory.Load32(memory.Load32(kPacked) + 112);
        if (!Memcpy(memory, uint32_t(sp), sp + 80, from, size))
            return std::nullopt;
        // The lowest byte is stored first; this processor wants it last
        return __builtin_bswap32(memory.Load32(uint32_t(sp) + 80));
    }
}

// Gives the bits for a sound's variants from the table.
//   In:  r3 sound; r4 which entry of it
//   Out: r3 = bits, or 0
// (name unconfirmed)
H3_REPLACE_STORES(820FA378, sound_packed_value_get, {
    StoreOverlay memory(stores);
    return PackedValue(memory, stores, uint32_t(ctx.lr), ctx.r1.u64, ctx.r3.u32, ctx.r4.u32);
})

// Gives the bits for a sound's variants: those that were noted when it began, or else from the table.
//   In:  r3 sound; r4 flags; r5 the sound that plays {+96, +152 notes}; r6 which note; r7 which entry; r8 1 clear
//        the note
//   Out: r3 = bits, or 0
// (name unconfirmed)
H3_REPLACE_STORES(821F9590, sound_record_value_get, {
    uint32_t source = ctx.r3.u32, record = ctx.r5.u32;
    StoreOverlay memory(stores);
    uint32_t flags = memory.Load32(ctx.r4.u32);
    // Were notes made for this sound when it began?
    if ((flags & 0x30) != 0 && memory.Load32(record + 96) != 0xFFFFFFFF)
    {
        // Is there a note?
        uint32_t slot = ((ctx.r6.u32 * 9) << 2) + record + 152;
        uint32_t value = memory.Load32(slot);
        if ((ctx.r8.u32 & 0xFF) != 0)
            memory.Store32(slot, 0);
        return value;
    }
    // No: look it up. The sound says where its part of the table begins, 12 bytes for each entry
    int32_t index = int32_t(int16_t(memory.Load16(source + 6))) + int32_t(int16_t(ctx.r7.u32));
    uint32_t entry = ((uint32_t(index) * 3) << 2) + memory.Load32(memory.Load32(kPacked) + 64);
    return PackedValue(memory, stores, uint32_t(ctx.lr), ctx.r1.u64, source, entry);
})
