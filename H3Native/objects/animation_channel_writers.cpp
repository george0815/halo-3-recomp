// Small steps for playing animations: finding the data of one, setting a player back, and which nodes (bones) it moves.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kResourceGlobals = 0x8274B898;  // +8 leads to what is known about the loaded file
    constexpr uint32_t kResourceTables = 0x2AD00;  // where the tables of loaded resources are
}

// Gets the data ready that says how an animation moves the whole object (its steps forward, for example).
//   In:  r3 graph; r4 animation {+15 and +19 numbers of nodes, +16 how many frames, +40 and +42 where its data is};
//        r5 cursor
//   Out: r3 = 1, or 0 when it has no such data
// (name unconfirmed)
H3_REPLACE_STORES(820E2180, animation_channel_frame_cursor_new, {
    uint32_t graph = ctx.r3.u32, channel = ctx.r4.u32, cursor = ctx.r5.u32;
    int32_t animation = objects::LoadS16(channel + 40);
    int32_t element = objects::LoadS16(channel + 42);
    // Nothing plays
    if (animation == -1)
        return std::nullopt;  // the original reads address 4
    // Animations are loaded in packs; which pack, and is it there?
    uint32_t resource = objects::Load32(objects::Load32(graph + 252) + uint32_t(animation) * 12 + 4);
    uint32_t tables = objects::Load32(kResourceGlobals + 8) + kResourceTables;
    if (tables == 0)
        return std::nullopt;  // the original reads address 84
    tables += 800;
    uint32_t thread = objects::TlsSlot(ctx, tls::kThreadIndex);
    uint32_t table = objects::Load32(objects::Load32(objects::Load32(tables + 84) + thread * 4) + 12);
    uint32_t block = objects::Load32(table + ((resource << 2) & 0x3FFFC));
    uint32_t entry = objects::Load32(block + 4) + uint32_t(element) * 48;

    // What the original function leaves on the stack
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    // No entry, or one without frames: nothing to play
    if (entry == 0)
        return 0;
    uint32_t frames = objects::Load32(entry + 40);
    if (frames == 0)
        return 0;
    StoreOverlay memory(stores);
    // Set up the cursor from the channel: where the frames are, and how to go through them
    uint16_t value16 = memory.Load16(channel + 16);
    uint8_t byte19 = memory.Load8(channel + 19);
    uint8_t byte15 = memory.Load8(channel + 15);
    memory.Store32(cursor + 0, frames);
    memory.Store32(cursor + 4, entry + 12);
    memory.Store8(cursor + 9, byte19);
    memory.Store8(cursor + 8, byte15);
    memory.Store16(cursor + 10, value16);
    // At the end of the list
    if (memory.Load32(cursor + 0) == 0)
        return 0;
    uint32_t data = memory.Load32(cursor + 4);
    if (data == 0)
        return 0;
    if (int16_t(memory.Load16(cursor + 10)) <= 0)
        return 0;
    // How much data is there all in all? It has several parts
    uint32_t sum = uint32_t(int32_t(int16_t(memory.Load16(data + 6)))) + uint32_t(int32_t(int16_t(memory.Load16(data + 4))));
    sum += uint32_t(int32_t(int16_t(memory.Load16(data + 2))));
    sum += uint32_t(int32_t(int8_t(memory.Load8(data + 1))));
    sum += memory.Load32(data + 12);
    sum += memory.Load32(data + 8);
    sum += uint32_t(int32_t(int8_t(memory.Load8(data + 0))));
    return int32_t(sum) > 0 ? 1u : 0u;
})

// Sets the state of something that plays back to the beginning.
//   In:  r3 state {+0 and +2 flags, +16 what plays, +20 time}; r4 what plays, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822FA260, animation_channel_state_reset, {
    uint32_t state = ctx.r3.u32, handle = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store32(state + 16, handle);
    uint16_t flags = memory.Load16(state + 2);
    // 0x80: there is something, 0x40: there is nothing
    flags = handle != objects::kNone ? uint16_t(flags | 0x80) : uint16_t(flags & 0xFF7F);
    memory.Store16(state + 2, flags);
    flags = memory.Load16(state + 2);
    flags = (flags & 0x80) == 0 ? uint16_t(flags | 0x40) : uint16_t(flags & 0xFFBF);
    memory.Store16(state + 2, flags);
    flags = memory.Load16(state + 2);
    // Each of these flags is cleared by itself, as in the original
    for (uint16_t mask : { uint16_t(0xFFFB), uint16_t(0xFFF7), uint16_t(0xFFDF) })
    {
        flags &= mask;
        memory.Store16(state + 2, flags);
    }
    // And this one is set
    flags |= 1;
    memory.Store16(state + 2, flags);
    flags &= 0xFEFF;
    memory.Store16(state + 2, flags);
    uint16_t first = memory.Load16(state + 0);
    memory.Store32(state + 20, 0);
    // The upper four bits say what the state is: 2
    memory.Store16(state + 0, uint16_t((first & 0x0FFF) | 0x2000));
    return ctx.r3.u32;
})

// Adds the nodes (bones) that an animation moves to a list of bits. It has three lists: those that it turns, those
// that it moves, and those that it makes larger or smaller.
//   In:  r3 animation {+0 data, +4 how large its parts are}; r4 bits, are changed
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822FD070, animation_node_mask_or_planes, {
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t info = memory.Load32(source + 4);
    if (memory.Load8(info + 1) == 0)
        return ctx.r3.u32;
    int32_t bytes = int8_t(memory.Load8(info + 1));
    // The three lists follow each other
    int32_t count = bytes / 3;  // mulhw 0x55555556 + the sign bit: truncation
    // Where do they begin? Add up the parts before them
    uint32_t planes = uint32_t(int32_t(int16_t(memory.Load16(info + 6)))) + memory.Load32(info + 12) +
        uint32_t(int32_t(int8_t(memory.Load8(info + 0)))) + memory.Load32(source + 0);
    // For each byte: whatever is on in one of the three parts is on in the result
    for (int32_t i = 0; i < count; i++)
    {
        // The parts lie one behind the other, "count" bytes each. The original writes the result after every step
        uint32_t at = out + uint32_t(i);
        uint8_t value = uint8_t(memory.Load8(at) | memory.Load8(planes + uint32_t(i)));
        memory.Store8(at, value);
        value = uint8_t(value | memory.Load8(planes + uint32_t(count) + uint32_t(i)));
        memory.Store8(at, value);
        value = uint8_t(value | memory.Load8(planes + uint32_t(2 * count) + uint32_t(i)));
        memory.Store8(at, value);
    }
    return ctx.r3.u32;
})

// Sets two numbers of two bits each in a record.
//   In:  r3 record {+9 limit, +10 and +12, in the upper two bits}; r4 and r5 the numbers; r6 how far it is
//   Out: r3 as it came
// (name unconfirmed: what they mean isn't known)
H3_REPLACE_STORES(82259CD8, direction_fields_set, {
    uint32_t record = ctx.r3.u32, phase = ctx.r6.u32;
    uint32_t limit = objects::Load8(record + 9);
    // Below the limit it is the other way round
    uint32_t first = (phase & 3) < (limit & 3) ? ~ctx.r4.u32 : ctx.r4.u32;
    uint32_t second = int32_t(phase) < int32_t(limit) ? ~ctx.r5.u32 : ctx.r5.u32;
    uint16_t at10 = objects::Load16(record + 10), at12 = objects::Load16(record + 12);
    stores.Store16(record + 10, uint16_t((at10 & 0x3FFF) | (first << 14)));
    stores.Store16(record + 12, uint16_t((at12 & 0x3FFF) | (second << 14)));
    return ctx.r3.u32;
})
