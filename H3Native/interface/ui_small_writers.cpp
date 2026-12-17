// Small user-interface-range writers (docs/ROADMAP.md 6.4; addresses
// 8247-824B): a 16-byte copy out, a state test with an optional byte out,
// a keyed child lookup with an optional index out, a word copy and a
// five-slot wide string message store, decompiled as H3_REPLACE_STORES
// (replace.h). No float arithmetic, no calls; every original is
// frameless and stack-free but 8247AB80, which saves r31 at -8
// (recorded). Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;

    // 824865F8's child array: +404 up to its count word at +532, 32 words.
    // A larger count is stale state (wide-window snapshots): declined.
    constexpr int32_t kMaxChildren = 32;

    constexpr uint32_t kGameTime = 188;     // TLS 188: +12 game time
    constexpr uint32_t kRealZero = 0x8202251C;  // lis -32254 (0x82020000) + 9500: 0.0
    constexpr uint32_t kMessageSlots = 5;   // 8247AB80: 232-byte slots from +0 (byte +337 used, +340 time)
    constexpr uint32_t kMessageBytes = 232;
}

// ui_record_get_bounds(r3 record, r4 out) -> r4: out = the four words at
// +112 (name unconfirmed).
H3_REPLACE_STORES(8248BDC8, ui_record_get_bounds, {
    uint32_t from = ctx.r3.u32 + 112, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    for (uint32_t o = 0; o < 16; o += 4)
        memory.Store32(out + o, memory.Load32(from + o));
    return out;
})

// ui_state_is_ready(r3 state, r4 optional out byte) -> r3: *out = 1 when
// word +8 is 0, 1 or 2 (else 0); r3 = 1 when byte +12 (read on entry) is
// set and word +300 is NONE (name unconfirmed).
H3_REPLACE_STORES(824923B0, ui_state_is_ready, {
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    int32_t mode = int32_t(memory.Load32(state + 8));
    uint8_t ready = memory.Load8(state + 12);
    if (out != 0)
        memory.Store8(out, (mode == 0 || mode == 1 || mode == 2) ? 1 : 0);
    if (ready == 0)
        return 0;
    return memory.Load32(state + 300) == 0xFFFFFFFF ? 1 : 0;
})

// ui_find_child_by_key(r3 owner, r4 key, r5 optional out index) -> r3:
// *out = NONE first; the children at +404 (count s32 +532): the first
// whose +4 word equals the key -> that child (the +404 + 4i word read
// again) and *out = i; none -> 0 (name unconfirmed).
H3_REPLACE_STORES(824865F8, ui_find_child_by_key, {
    uint32_t owner = ctx.r3.u32, key = ctx.r4.u32, out = ctx.r5.u32;
    StoreOverlay memory(stores);
    if (out != 0)
        memory.Store32(out, 0xFFFFFFFF);
    int32_t count = int32_t(memory.Load32(owner + 532));
    if (count > kMaxChildren)
        return std::nullopt;
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t child = memory.Load32(owner + 404 + 4 * uint32_t(i));
        if (memory.Load32(child + 4) != key)
            continue;
        uint32_t result = memory.Load32(owner + (uint32_t(i) + 101) * 4);
        if (out != 0)
            memory.Store32(out, uint32_t(i));
        return result;
    }
    return 0;
})

// ui_copy_word_60(r3 from, r4 to) -> r3 as it came: to +6796 = from +60
// (name unconfirmed).
H3_REPLACE_STORES(824B5A78, ui_copy_word_60, {
    stores.Store32(ctx.r4.u32 + 6796, objects::Load32(ctx.r3.u32 + 60));
    return ctx.r3.u32;
})

// ui_message_store(r3 slots, r4 wide string, r5 value) -> r3 as it came:
// std r31 -8 (recorded); no string or an empty one -> nothing. Slot = the
// first of five 232-byte slots with byte +337 clear, else the used one
// with the oldest +340 below game time + 1 (signed), or -1 (r3 - 232, as
// the original). Text at slot +144: u16 copy through the first 0, at
// most 96 (six per pass); then u16 +334 = 0 (the 96th), byte +336 = 0,
// byte +337 = 1, +348 / +352 = 0.0 (0x8202251C), +372 = value, +340 =
// game time (name unconfirmed).
H3_REPLACE_STORES(8247AB80, ui_message_store, {
    uint32_t slots = ctx.r3.u32, text = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 4, uint32_t(ctx.r31.u64));
    if (text == 0 || memory.Load16(text) == 0)
        return slots;
    uint32_t time = objects::TlsSlot(ctx, kGameTime);
    int32_t oldest = -1, chosen = -1;
    int32_t limit = int32_t(memory.Load32(time + 12) + 1);
    for (int32_t i = 0; i < int32_t(kMessageSlots); i++)
    {
        uint32_t slot = slots + uint32_t(i) * kMessageBytes;
        if (memory.Load8(slot + 337) == 0)
        {
            chosen = i;
            break;
        }
        int32_t stamp = int32_t(memory.Load32(slot + 340));
        if (stamp < limit)
        {
            limit = stamp;
            oldest = i;
        }
    }
    if (chosen == -1)
        chosen = oldest;
    uint32_t body = slots + uint32_t(chosen) * kMessageBytes + 144;
    for (uint32_t j = 0; j < 96; j++)
    {
        uint16_t character = memory.Load16(text);
        memory.Store16(body + 2 * j, character);
        if (character == 0)
            break;
        text += 2;
    }
    memory.Store16(body + 190, 0);
    memory.Store8(body + 192, 0);
    memory.Store8(body + 193, 1);
    uint32_t now = memory.Load32(time + 12);
    uint32_t zero = objects::FloatRegisterBits(memory.Load32(kRealZero));
    memory.Store32(body + 204, zero);
    memory.Store32(body + 208, zero);
    memory.Store32(body + 228, ctx.r5.u32);
    memory.Store32(body + 196, now);
    return slots;
})
