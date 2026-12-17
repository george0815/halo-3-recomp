// User-interface-range list and table writers (docs/ROADMAP.md 6.4;
// addresses 8244-8248, plus 8208B8A0): a state test with an optional
// flag out, the state table's getter, a node moved to a list's tail,
// table appends (a 16-byte entry table in TLS 740,
// a 40-byte line table in TLS 480, two 8-byte slot counters), a lookup
// test, a three-word reset, a 64-bit range mask and a keyed search of
// the list (82089828), decompiled as
// H3_REPLACE_STORES (replace.h). No float. 8248E050 calls the pure leaf
// 82482AD8 (inlined: its test always passes after the three stores) and
// saves LR / r30 / r31 in its frame (recorded); the others are frameless
// and stack-free. Reads that follow a store go through a StoreOverlay.
// Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;

    // lis -31980 (0x83140000) + 10856 = 0x83142A68: the list globals (+192
    // a cursor, +196 the sentinel node).
    constexpr uint32_t kListGlobals = 0x83142A68;
    // 82089828: a list walk longer than this is stale (declined).
    constexpr uint32_t kMaxListSteps = 0x10000;
    // lis -32015 (0x82F10000) + 4872 = 0x82F11308: a byte flag, +88 a
    // table whose word +0x679F8 (lis 6 | 31224) is a state.
    constexpr uint32_t kStateGlobals = 0x82F11308;
    constexpr uint32_t kStateWord = 0x679F8;
    // lis -31985 (0x830F0000) + 23920 = 0x830F5D70: the slot tables; +
    // 0x47008 (lis 4 | 28680) / + 0x47024 (lis 4 | 28708) the two
    // counters, + 0x30000 - 4088 = + 0x2F008 the 8-byte slots.
    constexpr uint32_t kSlotTables = 0x830F5D70;
    constexpr uint32_t kSlotCounter = 0x47008;
    constexpr uint32_t kSlotBase = 0x47024;
    constexpr uint32_t kSlots = 0x2F008;
    constexpr int32_t kSlotCapacity = 12288;
    // lis -32116 (0x828C0000) + 18168 = 0x828C46F8: the line count (at
    // most 128); + 18068 = 0x828C4694: the pointer to the 64-bit mask.
    constexpr uint32_t kLineCount = 0x828C46F8;
    constexpr uint32_t kLineCapacity = 128;
    constexpr uint32_t kMaskPointer = 0x828C4694;
    // TLS 740's table: 1024 16-byte entries, count +16384, flag byte
    // +0x3C008 (lis 3 | 49160), the entry word +0x3C004.
    constexpr int32_t kEntryCapacity = 1024;
    constexpr uint32_t kEntryCount = 16384;
    constexpr uint32_t kEntryFlag = 0x3C008;
    constexpr uint32_t kEntryWord = 0x3C004;
}

// ui_state_get_ready_flag(r3 state, r4 optional out byte) -> byte +12:
// *out = 1 when word +8 is 0, 1 or 2, else 0 (824923B0's sibling) (name
// unconfirmed).
H3_REPLACE_STORES(8248BD90, ui_state_get_ready_flag, {
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32;
    int32_t mode = int32_t(objects::Load32(state + 8));
    uint8_t flag = objects::Load8(state + 12);
    if (out != 0)
        stores.Store8(out, (mode == 0 || mode == 1 || mode == 2) ? 1 : 0);
    return flag;
})

// list_node_move_to_tail(r4 node) -> node +8 (read on entry): the cursor
// (globals +192) moves to the node's next when it is the node; the node
// is unlinked (next +4 = prev, prev +0 = next), +8 = 0, and linked before
// the sentinel (globals +196): node +0 = the sentinel's +0 as read, the
// sentinel's old first +4 = node, sentinel +0 = node, node +4 = sentinel
// (every word reread as the original does) (name unconfirmed).
H3_REPLACE_STORES(82482B08, list_node_move_to_tail, {
    uint32_t node = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t result = memory.Load32(node + 8);
    uint32_t cursor = memory.Load32(kListGlobals + 192);
    if (node == cursor)
        memory.Store32(kListGlobals + 192, memory.Load32(cursor));
    uint32_t prev = memory.Load32(node + 4);
    memory.Store32(memory.Load32(node + 0) + 4, prev);
    memory.Store32(prev + 0, memory.Load32(node + 0));
    memory.Store32(node + 8, 0);
    uint32_t first = memory.Load32(memory.Load32(kListGlobals + 196));
    memory.Store32(first + 4, node);
    memory.Store32(memory.Load32(kListGlobals + 196), node);
    uint32_t sentinel = memory.Load32(kListGlobals + 196);
    memory.Store32(node + 0, first);
    memory.Store32(node + 4, sentinel);
    return result;
})

// tls740_entry_append() -> the new entry's index, -1 when full: table =
// TLS 740; byte +0x3C008 = 1; count s32 +16384 at or above 1024 -> -1
// (signed: a negative count appends); entry (16 bytes at +16 count): +8 /
// +12 = 0, u16 +0 = the word +0x3C004's low half, then word +0 &=
// 0xFFFF0001 (`rlwinm 0,31,15`); count + 1 (reread) (name unconfirmed).
H3_REPLACE_STORES(82468F00, tls740_entry_append, {
    uint32_t table = objects::TlsSlot(ctx, 740);
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(table + kEntryCount));
    memory.Store8(table + kEntryFlag, 1);
    if (count >= kEntryCapacity)
        return 0xFFFFFFFF;
    uint32_t entry = table + (uint32_t(count) << 4);
    uint32_t word = memory.Load32(table + kEntryWord);
    memory.Store32(entry + 8, 0);
    memory.Store32(entry + 12, 0);
    memory.Store16(entry + 0, uint16_t(word));
    memory.Store32(entry + 0, memory.Load32(entry + 0) & 0xFFFF0001);
    uint32_t index = memory.Load32(table + kEntryCount);
    memory.Store32(table + kEntryCount, index + 1);
    return index;
})

// ui_state_table_ready(r3 optional out table) -> bool: the globals' byte
// +0 set and their table (+88)'s word +0x679F8 nonzero -> *out = the
// table (when out is given), then the state word (read through *out,
// guest address 0 when out is null, as the original) unsigned >= 4 -> 1;
// else 0 (name unconfirmed).
H3_REPLACE_STORES(8246DDD8, ui_state_table_ready, {
    uint32_t out = ctx.r3.u32;
    StoreOverlay memory(stores);
    bool found = false;
    if (memory.Load8(kStateGlobals) != 0)
    {
        uint32_t table = memory.Load32(kStateGlobals + 88);
        if (memory.Load32(table + kStateWord) != 0)
        {
            if (out != 0)
                memory.Store32(out, table);
            found = true;
        }
    }
    if (!found)
        return 0;
    uint32_t table = memory.Load32(out);
    return memory.Load32(table + kStateWord) >= 4 ? 1 : 0;
})

// ui_state_table_get(r3 out) -> 1 / 0: the 8246DDD8 test without its
// count: flag byte 0x82F11308 clear or (table = +88) +0x679F8 zero -> 0;
// else *out = table when out isn't null, 1 (name unconfirmed).
H3_REPLACE_STORES(8208B8A0, ui_state_table_get, {
    uint32_t out = ctx.r3.u32;
    if (objects::Load8(kStateGlobals) == 0)
        return 0u;
    uint32_t table = objects::Load32(kStateGlobals + 88);
    if (objects::Load32(table + kStateWord) == 0)
        return 0u;
    if (out != 0)
        stores.Store32(out, table);
    return 1u;
})

// triple_reset(r3 triple, r4 value) -> 1: +0 / +4 / +8 = value until
// 82482AD8 (all three equal) holds, which it does at once. Frame: LR at
// -8, r30 / r31 at -24 / -16, back chain at -112 (recorded) (name
// unconfirmed).
H3_REPLACE_STORES(8248E050, triple_reset, {
    uint32_t triple = ctx.r3.u32, value = ctx.r4.u32, sp = ctx.r1.u32;
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store64(sp - 24, ctx.r30.u64);
    stores.Store64(sp - 16, ctx.r31.u64);
    stores.Store32(sp - 112, sp);
    StoreOverlay memory(stores);
    for (int attempt = 0;; attempt++)
    {
        if (attempt > 1)
            return std::nullopt;
        memory.Store32(triple + 0, value);
        memory.Store32(triple + 4, value);
        memory.Store32(triple + 8, value);
        uint32_t a = memory.Load32(triple + 0);
        if (a == memory.Load32(triple + 4) && a == memory.Load32(triple + 8))
            return 1;
    }
})

// slot_table_allocate(r4 owner) -> an 8-byte slot or 0: owner +12's bits
// 0x03800000 clear -> counter (tables + 0x47008) at or above 12288
// (signed) -> 0; else counter + 1 stored, -1 -> 0, else owner u16 +18 + 1
// and the slot at + 0x2F008 + 8 counter. Bits set -> slot (u16 +16 +
// base word + 0x47024), base + 1 stored, no capacity test (name
// unconfirmed).
H3_REPLACE_STORES(824572C8, slot_table_allocate, {
    uint32_t owner = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t slots = kSlotTables + kSlots;
    if ((memory.Load32(owner + 12) & 0x03800000) == 0)
    {
        int32_t counter = int32_t(memory.Load32(kSlotTables + kSlotCounter));
        if (counter >= kSlotCapacity)
            return 0;
        memory.Store32(kSlotTables + kSlotCounter, uint32_t(counter + 1));
        if (counter == -1)
            return 0;
        memory.Store16(owner + 18, uint16_t(memory.Load16(owner + 18) + 1));
        return (uint32_t(counter) << 3) + slots;
    }
    uint32_t first = memory.Load16(owner + 16);
    uint32_t base = memory.Load32(kSlotTables + kSlotBase);
    uint32_t index = first + base;
    memory.Store32(kSlotTables + kSlotBase, base + 1);
    return (index << 3) + slots;
})

// line_table_add(r3 value, r4 / r5 / r6 points) -> r3 as it came: count
// (0x828C46F8) unsigned at or above 128 -> nothing; else count + 1, entry
// = TLS 480 + 40 count: +36 = r3, +0 / +12 / +24 = the three points
// (words) (name unconfirmed).
H3_REPLACE_STORES(8244AD78, line_table_add, {
    StoreOverlay memory(stores);
    uint32_t count = memory.Load32(kLineCount);
    if (count >= kLineCapacity)
        return ctx.r3.u32;
    memory.Store32(kLineCount, count + 1);
    uint32_t entry = memory.Load32(memory.Load32(ctx.r13.u32) + 480) + count * 40;
    memory.Store32(entry + 36, ctx.r3.u32);
    const uint32_t points[] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32 };
    for (uint32_t p = 0; p < 3; p++)
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(entry + 12 * p + o, memory.Load32(points[p] + o));
    return ctx.r3.u32;
})

// range_mask_mark(r3 address, r4 size) -> r3 as it came: first = address
// >> 2, last = (address + size - 1, low word) >> 2; the 64-bit mask at
// *0x828C4694 |= srd(sign-filled 0x8000000000000000 >> (last - first,
// capped at 63), first) (srad / srd as recompiled: a first with bit 0x40
// gives 0) (name unconfirmed).
H3_REPLACE_STORES(8244CC78, range_mask_mark, {
    uint32_t first = ctx.r3.u32 >> 2;
    uint32_t last = uint32_t(ctx.r3.u64 + ctx.r4.u64 - 1) >> 2;
    uint64_t count = uint64_t(last - first) & 0x7F;
    if (count > 0x3F)
        count = 0x3F;
    uint64_t span = uint64_t(int64_t(0x8000000000000000ull) >> count);
    uint32_t mask = objects::Load32(kMaskPointer);
    uint64_t bits = ppc::Srd(span, first & 0x7F) | ppc::Load64(mask);
    stores.Store64(mask, bits);
    return ctx.r3.u32;
})

// ui_list_find_next(r4 key or -1, r6 kind (255 / -1: any), r7 cursor
// in / out) -> r3 as the original leaves it (the last item +12 read, or
// r3 as it came): over the list at 0x83142A68 (head +192, sentinel node
// +196; nodes: +0 next, +8 item). *cursor 0 -> the scan starts at the
// head; else the nodes are walked from the head to the one whose item is
// the cursor (null item skipped) and the scan starts after it (the list's
// end -> *cursor = 0; the sentinel -> 0). The scan: the first node's item
// (non-null) whose +12 is the key (unless -1) and +20 the kind (unless
// 255 / -1); *cursor = that item or 0 (name unconfirmed).
H3_REPLACE_STORES(82089828, ui_list_find_next, {
    uint32_t cursor = ctx.r7.u32, result = ctx.r3.u32;
    int32_t key = int32_t(ctx.r4.u32), kind = int32_t(ctx.r6.u32);
    uint32_t sentinel = objects::Load32(kListGlobals + 196);
    uint32_t start = objects::Load32(cursor);
    uint32_t node;
    if (start == 0)
        node = objects::Load32(kListGlobals + 192);
    else
    {
        uint32_t at = objects::Load32(kListGlobals + 192);
        for (uint32_t step = 0;; step++)
        {
            if (at == 0 || at == sentinel)
            {
                stores.Store32(cursor, 0);
                return result;
            }
            if (step >= kMaxListSteps)
                return std::nullopt;
            uint32_t item = objects::Load32(at + 8);
            if (item != 0 && item == start)
                break;
            at = objects::Load32(at + 0);
        }
        node = objects::Load32(at + 0);
    }
    uint32_t found = 0;
    for (uint32_t step = 0; node != 0 && node != sentinel; step++)
    {
        if (step >= kMaxListSteps)
            return std::nullopt;
        uint32_t item = objects::Load32(node + 8);
        if (item != 0)
        {
            bool match = true;
            if (key != -1)
            {
                result = objects::Load32(item + 12);
                match = int32_t(result) == key;
            }
            if (match && kind != 255 && kind != -1)
                match = int32_t(objects::Load32(item + 20)) == kind;
            if (match)
            {
                found = item;
                break;
            }
        }
        node = objects::Load32(node + 0);
    }
    stores.Store32(cursor, found);
    return result;
})
