// Small functions of the menus and the display in the game: bounds, a search for a child, messages.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kMessageSlots = 5;   // 8247AB80: 232-byte slots from +0 (byte +337 used, +340 time)
    constexpr uint32_t kMessageBytes = 232;
}

// Copies the rectangle an element of the menu covers.
//   In:  r3 element {+112 the rectangle, four numbers}; r4 where to put it
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(8248BDC8, ui_record_get_bounds, {
    const uint32_t from = ctx.r3.u32 + 112, out = ctx.r4.u32;
    Copy(out, from, 16);
    return out;
})

// Whether something the menu waits for is ready, and nothing is being done with it.
//   In:  r3 state {+8 mode, +12 ready, +300 what is being done}; r4 where to put whether the mode is 0 to 2, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824923B0, ui_state_is_ready, {
    const uint32_t state = ctx.r3.u32, out = ctx.r4.u32;
    // Read both before storing: "out" could be one of these places
    const int32_t mode = int32_t(Load32(state + 8));
    const uint8_t ready = Load8(state + 12);
    // Tell the caller about the mode, if they want to know
    if (out != 0)
        Store8(out, (mode == 0 || mode == 1 || mode == 2) ? 1 : 0);
    if (ready == 0)
        return 0;
    // Ready, and nobody is doing anything with it (NONE)
    return Load32(state + 300) == 0xFFFFFFFF ? 1 : 0;
})

// Finds an element's child by its key.
//   In:  r3 owner {+404 its children, +532 how many}; r4 key; r5 where to put the child's number, or 0
//   Out: r3 = the child, or 0
// (name unconfirmed)
H3_REPLACE_INT(824865F8, ui_find_child_by_key, {
    const uint32_t owner = ctx.r3.u32, key = ctx.r4.u32, out = ctx.r5.u32;
    if (out != 0)
        Store32(out, 0xFFFFFFFF);
    const int32_t count = int32_t(Load32(owner + 532));
    for (int32_t i = 0; i < count; i++)
    {
        // Is it this child that the caller looks for?
        const uint32_t child = Load32(owner + 404 + 4 * uint32_t(i));
        if (Load32(child + 4) != key)
            continue;
        // Yes: give it out, and which one it is
        const uint32_t result = Load32(owner + (uint32_t(i) + 101) * 4);
        if (out != 0)
            Store32(out, uint32_t(i));
        return result;
    }
    return 0;
})

// Copies one number (+60) into another record (+6796).
//   In:  r3 from; r4 to
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824B5A78, ui_copy_word_60, {
    Store32(ctx.r4.u32 + 6796, Load32(ctx.r3.u32 + 60));
    return ctx.r3.u32;
})

// Puts a message on the player's display. There is room for five; the oldest one makes way.
//   In:  r3 the five messages (232 bytes each); r4 the text (16 bits for each letter); r5 kind
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8247AB80, ui_message_store, {
    uint32_t slots = ctx.r3.u32, text = ctx.r4.u32;
    // The original leaves a register on the stack
    Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    // There is no text
    if (text == 0 || Load16(text) == 0)
        return slots;
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t oldest = -1, chosen = -1;
    int32_t limit = int32_t(Load32(time + 12) + 1);
    for (int32_t i = 0; i < int32_t(kMessageSlots); i++)
    {
        const uint32_t slot = slots + uint32_t(i) * kMessageBytes;
        // A free place
        if (Load8(slot + 337) == 0)
        {
            chosen = i;
            break;
        }
        // Remember the oldest one, in case all are in use
        const int32_t stamp = int32_t(Load32(slot + 340));
        if (stamp < limit)
        {
            limit = stamp;
            oldest = i;
        }
    }
    if (chosen == -1)
        chosen = oldest;
    // Copy the text, 96 letters at most; the 0 ends it
    const uint32_t body = slots + uint32_t(chosen) * kMessageBytes + 144;
    for (uint32_t j = 0; j < 96; j++)
    {
        const uint16_t character = Load16(text);
        Store16(body + 2 * j, character);
        if (character == 0)
            break;
        text += 2;
    }
    // The last letter is always a 0, in case it was too long
    Store16(body + 190, 0);
    Store8(body + 192, 0);
    Store8(body + 193, 1);
    const uint32_t now = Load32(time + 12);
    const uint32_t zero = FloatRegisterBits(Load32(kZero));
    Store32(body + 204, zero);
    Store32(body + 208, zero);
    Store32(body + 228, ctx.r5.u32);
    // When it was put there
    Store32(body + 196, now);
    return slots;
})
