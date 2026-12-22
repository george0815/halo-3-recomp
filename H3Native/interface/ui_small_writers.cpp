// Small functions of the menus and the display in the game: bounds, a search for a child, messages.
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

    // Room for 32 children. A higher count can't be right: then the original function handles it
    constexpr int32_t kMaxChildren = 32;

    constexpr uint32_t kGameTime = 188;     // TLS 188: +12 game time
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kMessageSlots = 5;   // 8247AB80: 232-byte slots from +0 (byte +337 used, +340 time)
    constexpr uint32_t kMessageBytes = 232;
}

// Copies the rectangle an element of the menu covers.
//   In:  r3 element {+112 the rectangle, four numbers}; r4 where to put it
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(8248BDC8, ui_record_get_bounds, {
    uint32_t from = ctx.r3.u32 + 112, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    for (uint32_t o = 0; o < 16; o += 4)
        memory.Store32(out + o, memory.Load32(from + o));
    return out;
})

// Whether something the menu waits for is ready, and nothing is being done with it.
//   In:  r3 state {+8 mode, +12 ready, +300 what is being done}; r4 where to put whether the mode is 0 to 2, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(824923B0, ui_state_is_ready, {
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    // Read both before storing: "out" could be one of these places
    int32_t mode = int32_t(memory.Load32(state + 8));
    uint8_t ready = memory.Load8(state + 12);
    // Tell the caller about the mode, if they want to know
    if (out != 0)
        memory.Store8(out, (mode == 0 || mode == 1 || mode == 2) ? 1 : 0);
    if (ready == 0)
        return 0;
    // Ready, and nobody is doing anything with it (NONE)
    return memory.Load32(state + 300) == 0xFFFFFFFF ? 1 : 0;
})

// Finds an element's child by its key.
//   In:  r3 owner {+404 its children, +532 how many}; r4 key; r5 where to put the child's number, or 0
//   Out: r3 = the child, or 0
// (name unconfirmed)
H3_REPLACE_STORES(824865F8, ui_find_child_by_key, {
    uint32_t owner = ctx.r3.u32, key = ctx.r4.u32, out = ctx.r5.u32;
    StoreOverlay memory(stores);
    if (out != 0)
        memory.Store32(out, 0xFFFFFFFF);
    int32_t count = int32_t(memory.Load32(owner + 532));
    // Can't be right: let the original function handle it
    if (count > kMaxChildren)
        return std::nullopt;
    for (int32_t i = 0; i < count; i++)
    {
        // Is it this child that the caller looks for?
        uint32_t child = memory.Load32(owner + 404 + 4 * uint32_t(i));
        if (memory.Load32(child + 4) != key)
            continue;
        // Yes: give it out, and which one it is
        uint32_t result = memory.Load32(owner + (uint32_t(i) + 101) * 4);
        if (out != 0)
            memory.Store32(out, uint32_t(i));
        return result;
    }
    return 0;
})

// Copies one number (+60) into another record (+6796).
//   In:  r3 from; r4 to
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824B5A78, ui_copy_word_60, {
    stores.Store32(ctx.r4.u32 + 6796, objects::Load32(ctx.r3.u32 + 60));
    return ctx.r3.u32;
})

// Puts a message on the player's display. There is room for five; the oldest one makes way.
//   In:  r3 the five messages (232 bytes each); r4 the text (16 bits for each letter); r5 kind
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8247AB80, ui_message_store, {
    uint32_t slots = ctx.r3.u32, text = ctx.r4.u32;
    StoreOverlay memory(stores);
    // The original leaves a register on the stack
    memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 4, uint32_t(ctx.r31.u64));
    // There is no text
    if (text == 0 || memory.Load16(text) == 0)
        return slots;
    uint32_t time = objects::TlsSlot(ctx, kGameTime);
    int32_t oldest = -1, chosen = -1;
    int32_t limit = int32_t(memory.Load32(time + 12) + 1);
    for (int32_t i = 0; i < int32_t(kMessageSlots); i++)
    {
        uint32_t slot = slots + uint32_t(i) * kMessageBytes;
        // A free place
        if (memory.Load8(slot + 337) == 0)
        {
            chosen = i;
            break;
        }
        // Remember the oldest one, in case all are in use
        int32_t stamp = int32_t(memory.Load32(slot + 340));
        if (stamp < limit)
        {
            limit = stamp;
            oldest = i;
        }
    }
    if (chosen == -1)
        chosen = oldest;
    // Copy the text, 96 letters at most; the 0 ends it
    uint32_t body = slots + uint32_t(chosen) * kMessageBytes + 144;
    for (uint32_t j = 0; j < 96; j++)
    {
        uint16_t character = memory.Load16(text);
        memory.Store16(body + 2 * j, character);
        if (character == 0)
            break;
        text += 2;
    }
    // The last letter is always a 0, in case it was too long
    memory.Store16(body + 190, 0);
    memory.Store8(body + 192, 0);
    memory.Store8(body + 193, 1);
    uint32_t now = memory.Load32(time + 12);
    uint32_t zero = objects::FloatRegisterBits(memory.Load32(kRealZero));
    memory.Store32(body + 204, zero);
    memory.Store32(body + 208, zero);
    memory.Store32(body + 228, ctx.r5.u32);
    // When it was put there
    memory.Store32(body + 196, now);
    return slots;
})
