// Small steps for playing animations: finding the data of one, setting a player back, and which nodes (bones) it moves.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(820E2220, animation_movement_has_data);
H3_GAME_FUNCTION(822FCB30, animation_resource_group_get);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

}

// Gets the data ready that says how an animation moves the whole object (its steps forward, for example).
//   In:  r3 graph; r4 animation {+15 and +19 numbers of nodes, +16 how many frames, +40 and +42 where its data is};
//        r5 cursor
//   Out: r3 = 1, or 0 when it has no such data
// (name unconfirmed)
H3_REPLACE_INT(820E2180, animation_channel_frame_cursor_new, {
    const uint32_t graph = ctx.r3.u32, animation = ctx.r4.u32, cursor = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Animations are loaded in packs. Is this one there, and does it have such data?
    const uint32_t data = Call(ctx, base, animation_resource_group_get, graph, SignedShort(animation + 40), SignedShort(animation + 42));
    if (data == 0 || Load32(data + 40) == 0)
        return 0;
    // Set up the cursor: where the data is, and how to go through it
    Store32(cursor, Load32(data + 40));
    Store32(cursor + 4, data + 12);
    Store8(cursor + 9, Load8(animation + 19));
    Store8(cursor + 8, Load8(animation + 15));
    Store16(cursor + 10, Load16(animation + 16));
    return Call(ctx, base, animation_movement_has_data, cursor);
})

// Sets the state of a sound channel back to the beginning.
//   In:  r3 state {+0 and +2 flags, +16 the sound, +20 time}; r4 the sound, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822FA260, sound_channel_state_reset, {
    const uint32_t state = ctx.r3.u32, sound = ctx.r4.u32;
    constexpr uint32_t kHasSound = 0x80, kHasNone = 0x40, kCleared = 0x100 | 0x20 | 8 | 4,
                       kIsNew = 0x2000;  // the last one is in the upper 4 bits of +0
    Store32(state + 16, sound);
    const uint32_t kept = Load16(state + 2) & ~(kHasSound | kHasNone | kCleared);
    Store16(state + 2, kept | 1 | (sound != kNone ? kHasSound : kHasNone));
    Store32(state + 20, 0);
    Store16(state, (Load16(state) & 0xFFF) | kIsNew);
    return state;
})

// Adds the nodes (bones) that an animation moves to a list of bits. It has three lists: those that it turns, those
// that it moves, and those that it makes larger or smaller.
//   In:  r3 animation {+0 data, +4 how large its parts are}; r4 bits, are changed
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822FD070, animation_node_mask_or_planes, {
    const uint32_t animation = ctx.r3.u32, bits = ctx.r4.u32;
    const uint32_t info = Load32(animation + 4);
    if (Load8(info + 1) == 0)
        return animation;
    // The three lists follow each other, and are equally long
    const int32_t listBytes = Byte(info + 1) / 3;
    // They come after the other parts: add up how large those are
    const uint32_t lists = Load32(animation) + Signed8(Load8(info)) + SignedShort(info + 6) + Load32(info + 12);
    for (uint32_t i = 0; int32_t(i) < listBytes; ++i)
    {
        const uint32_t second = lists + uint32_t(listBytes), third = second + uint32_t(listBytes);
        Store8(bits + i, Load8(bits + i) | Load8(lists + i) | Load8(second + i) | Load8(third + i));
    }
    return animation;
})

// Sets two numbers of two bits each in a record.
//   In:  r3 record {+9 limit, +10 and +12, in the upper two bits}; r4 and r5 the numbers; r6 how far it is
//   Out: r3 as it came
// (name unconfirmed: what they mean isn't known)
H3_REPLACE_INT(82259CD8, direction_fields_set, {
    const uint32_t record = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, phase = ctx.r6.u32;
    // Below the limit it is the other way round
    const uint32_t limit = Load8(record + 9), firstNow = (phase & 3) < (limit & 3) ? ~first : first,
                   secondNow = int32_t(phase) < int32_t(limit) ? ~second : second;
    Store16(record + 10, (Load16(record + 10) & 0x3FFF) | firstNow << 14);
    Store16(record + 12, (Load16(record + 12) & 0x3FFF) | secondNow << 14);
    return record;
})
