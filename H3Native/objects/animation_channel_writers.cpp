// Animation channel writers (docs/ROADMAP.md 6.4 simulation, animation):
// a channel's frame cursor set up from the per-thread animation resource
// table, a channel state reset, a three-plane node mask OR and a pair of
// two-bit direction fields, decompiled as H3_REPLACE_STORES (replace.h).
// 820E2180's callees (822FCB30, 820E2220) are pure leaves, inlined. Reads
// that follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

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

    // lis -32139 (0x82750000) - 18280: a globals block whose +8 word (+
    // 0x2AD00, then + 800 unless that is 0) holds at +84 the per-thread
    // tables of animation resources.
    constexpr uint32_t kResourceGlobals = 0x8274B898;
    constexpr uint32_t kResourceTables = 0x2AD00;  // addis 3 - 21248
}

// animation_channel_frame_cursor_new(r3 graph, r4 channel, r5 cursor) ->
// r3: the resource entry for the channel's s16 +40 (animation; the
// graph's +252 12-byte table, +4 the resource index) and s16 +42 (48-byte
// element) through this thread's table (822FCB30); 0 when that is 0 or
// its +40 word is 0. Else cursor +0 = that word, +4 = entry + 12, +8 /
// +9 = channel bytes +15 / +19, +10 = channel u16 +16, and r3 =
// 820E2220(cursor): 1 when +0 and +4 are set, s16 +10 > 0 and the sum of
// entry + 12's s16 +2 / +4 / +6, s8 +0 / +1 and words +8 / +12 is above 0.
// Declines where the original would read near address 0 (animation -1,
// no resource globals). Its frame (LR, r31 at -16, back chain at -96) is
// recorded (name unconfirmed).
H3_REPLACE_STORES(820E2180, animation_channel_frame_cursor_new, {
    uint32_t graph = ctx.r3.u32, channel = ctx.r4.u32, cursor = ctx.r5.u32;
    int32_t animation = objects::LoadS16(channel + 40);
    int32_t element = objects::LoadS16(channel + 42);
    // 822FCB30
    if (animation == -1)
        return std::nullopt;  // the original reads address 4
    uint32_t resource = objects::Load32(objects::Load32(graph + 252) + uint32_t(animation) * 12 + 4);
    uint32_t tables = objects::Load32(kResourceGlobals + 8) + kResourceTables;
    if (tables == 0)
        return std::nullopt;  // the original reads address 84
    tables += 800;
    uint32_t thread = objects::TlsSlot(ctx, tls::kThreadIndex);
    uint32_t table = objects::Load32(objects::Load32(objects::Load32(tables + 84) + thread * 4) + 12);
    uint32_t block = objects::Load32(table + ((resource << 2) & 0x3FFFC));
    uint32_t entry = objects::Load32(block + 4) + uint32_t(element) * 48;

    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    if (entry == 0)
        return 0;
    uint32_t frames = objects::Load32(entry + 40);
    if (frames == 0)
        return 0;
    StoreOverlay memory(stores);
    uint16_t value16 = memory.Load16(channel + 16);
    uint8_t byte19 = memory.Load8(channel + 19);
    uint8_t byte15 = memory.Load8(channel + 15);
    memory.Store32(cursor + 0, frames);
    memory.Store32(cursor + 4, entry + 12);
    memory.Store8(cursor + 9, byte19);
    memory.Store8(cursor + 8, byte15);
    memory.Store16(cursor + 10, value16);
    // 820E2220
    if (memory.Load32(cursor + 0) == 0)
        return 0;
    uint32_t data = memory.Load32(cursor + 4);
    if (data == 0)
        return 0;
    if (int16_t(memory.Load16(cursor + 10)) <= 0)
        return 0;
    uint32_t sum = uint32_t(int32_t(int16_t(memory.Load16(data + 6)))) + uint32_t(int32_t(int16_t(memory.Load16(data + 4))));
    sum += uint32_t(int32_t(int16_t(memory.Load16(data + 2))));
    sum += uint32_t(int32_t(int8_t(memory.Load8(data + 1))));
    sum += memory.Load32(data + 12);
    sum += memory.Load32(data + 8);
    sum += uint32_t(int32_t(int8_t(memory.Load8(data + 0))));
    return int32_t(sum) > 0 ? 1u : 0u;
})

// animation_channel_state_reset(r3 state, r4 handle) -> r3 as it came:
// +16 = r4; u16 +2: 0x80 set iff r4 isn't NONE, then 0x40 = !0x80, 0x4 /
// 0x8 / 0x20 cleared, 0x1 set, 0x100 cleared (each stored); +20 = 0; u16
// +0 = its low 12 bits | 0x2000 (rlwimi) (name unconfirmed).
H3_REPLACE_STORES(822FA260, animation_channel_state_reset, {
    uint32_t state = ctx.r3.u32, handle = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store32(state + 16, handle);
    uint16_t flags = memory.Load16(state + 2);
    flags = handle != objects::kNone ? uint16_t(flags | 0x80) : uint16_t(flags & 0xFF7F);
    memory.Store16(state + 2, flags);
    flags = memory.Load16(state + 2);
    flags = (flags & 0x80) == 0 ? uint16_t(flags | 0x40) : uint16_t(flags & 0xFFBF);
    memory.Store16(state + 2, flags);
    flags = memory.Load16(state + 2);
    for (uint16_t mask : { uint16_t(0xFFFB), uint16_t(0xFFF7), uint16_t(0xFFDF) })
    {
        flags &= mask;
        memory.Store16(state + 2, flags);
    }
    flags |= 1;
    memory.Store16(state + 2, flags);
    flags &= 0xFEFF;
    memory.Store16(state + 2, flags);
    uint16_t first = memory.Load16(state + 0);
    memory.Store32(state + 20, 0);
    memory.Store16(state + 0, uint16_t((first & 0x0FFF) | 0x2000));
    return ctx.r3.u32;
})

// animation_node_mask_or_planes(r3 source, r4 out) -> r3 as it came: the
// source's +4 info: when its s8 +1 (bytes) is nonzero, count = s8 +1 / 3
// (truncated); the planes start at source +0 + s16 info +6 + info word
// +12 + s8 info +0, count bytes each; out byte i |= plane 0, 1, 2 byte i,
// stored after each OR (name unconfirmed).
H3_REPLACE_STORES(822FD070, animation_node_mask_or_planes, {
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t info = memory.Load32(source + 4);
    if (memory.Load8(info + 1) == 0)
        return ctx.r3.u32;
    int32_t bytes = int8_t(memory.Load8(info + 1));
    int32_t count = bytes / 3;  // mulhw 0x55555556 + the sign bit: truncation
    uint32_t planes = uint32_t(int32_t(int16_t(memory.Load16(info + 6)))) + memory.Load32(info + 12) +
        uint32_t(int32_t(int8_t(memory.Load8(info + 0)))) + memory.Load32(source + 0);
    for (int32_t i = 0; i < count; i++)
    {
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

// direction_fields_set(r3 record, r4, r5, r6 phase) -> r3 as it came: the
// top two bits of u16 +10 = r4 (inverted when r6's low two bits are below
// the record's byte +9's, unsigned), of u16 +12 = r5 (inverted when r6 is
// below byte +9, signed) (name unconfirmed).
H3_REPLACE_STORES(82259CD8, direction_fields_set, {
    uint32_t record = ctx.r3.u32, phase = ctx.r6.u32;
    uint32_t limit = objects::Load8(record + 9);
    uint32_t first = (phase & 3) < (limit & 3) ? ~ctx.r4.u32 : ctx.r4.u32;
    uint32_t second = int32_t(phase) < int32_t(limit) ? ~ctx.r5.u32 : ctx.r5.u32;
    uint16_t at10 = objects::Load16(record + 10), at12 = objects::Load16(record + 12);
    stores.Store16(record + 10, uint16_t((at10 & 0x3FFF) | (first << 14)));
    stores.Store16(record + 12, uint16_t((at12 & 0x3FFF) | (second << 14)));
    return ctx.r3.u32;
})
