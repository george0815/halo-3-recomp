// Small functions about lists and tables. Most belong to the menus or to drawing; one of them asks whether there is a
// network session.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kListGlobals = 0x83142A68;  // the list of texts
    // A longer list can't be right: then the original function handles it
    constexpr uint32_t kMaxListSteps = 0x10000;
    constexpr uint32_t kStateGlobals = 0x82F11308;  // the network games: whether there are any, +88 the first
    constexpr uint32_t kStateWord = 0x679F8;
    constexpr uint32_t kSlotTables = 0x830F5D70;  // tables for drawing: entries, and how many
    constexpr uint32_t kSlotCounter = 0x47008;
    constexpr uint32_t kSlotBase = 0x47024;
    constexpr uint32_t kSlots = 0x2F008;
    constexpr int32_t kSlotCapacity = 12288;
    constexpr uint32_t kLineCount = 0x828C46F8;  // how many lines there are, 128 at most
    constexpr uint32_t kLineCapacity = 128;
    constexpr uint32_t kMaskPointer = 0x828C4694;  // the graphics chip's data
    constexpr int32_t kEntryCapacity = 1024;
    constexpr uint32_t kEntryCount = 16384;
    constexpr uint32_t kEntryFlag = 0x3C008;
    constexpr uint32_t kEntryWord = 0x3C004;
}

// Gives whether something is ready, and if wanted whether it is still in one of its first states.
//   In:  r3 state {+8 number, +12 flag}; r4 where to put the second answer, or 0
//   Out: r3 = the flag
// (name unconfirmed)
H3_REPLACE_STORES(8248BD90, ui_state_get_ready_flag, {
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32;
    int32_t mode = int32_t(objects::Load32(state + 8));
    uint8_t flag = objects::Load8(state + 12);
    // States 0, 1 and 2 are the first ones
    if (out != 0)
        stores.Store8(out, (mode == 0 || mode == 1 || mode == 2) ? 1 : 0);
    return flag;
})

// Empties a line of a list, and moves it to the list's end so that it can be used again.
//   In:  r4 the line {+0 next, +4 previous, +8 what it holds}
//   Out: r3 = what it held
// (name unconfirmed)
H3_REPLACE_STORES(82482B08, list_node_move_to_tail, {
    uint32_t node = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t result = memory.Load32(node + 8);
    uint32_t cursor = memory.Load32(kListGlobals + 192);
    // It was the first: now the next one is
    if (node == cursor)
        memory.Store32(kListGlobals + 192, memory.Load32(cursor));
    // Take it out: its two neighbours now point at each other
    uint32_t prev = memory.Load32(node + 4);
    memory.Store32(memory.Load32(node + 0) + 4, prev);
    memory.Store32(prev + 0, memory.Load32(node + 0));
    // It is empty
    memory.Store32(node + 8, 0);
    // Hang it in at the end. The end is marked by a line of its own (+196), which is never used
    uint32_t first = memory.Load32(memory.Load32(kListGlobals + 196));
    memory.Store32(first + 4, node);
    memory.Store32(memory.Load32(kListGlobals + 196), node);
    // Now the line itself has to know its new neighbours
    uint32_t sentinel = memory.Load32(kListGlobals + 196);
    memory.Store32(node + 0, first);
    memory.Store32(node + 4, sentinel);
    return result;
})

// Adds an entry to the table of what is to be drawn in this frame (1024 at most).
//   In:  nothing (the table is in TLS 740)
//   Out: r3 = the new entry's index, or -1 when the table is full
// (name unconfirmed)
H3_REPLACE_STORES(82468F00, render_object_append, {
    uint32_t table = objects::TlsSlot(ctx, 740);
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(table + kEntryCount));
    memory.Store8(table + kEntryFlag, 1);
    // No room
    if (count >= kEntryCapacity)
        return 0xFFFFFFFF;
    // 16 bytes for each: << 4 multiplies by 16
    uint32_t entry = table + (uint32_t(count) << 4);
    uint32_t word = memory.Load32(table + kEntryWord);
    memory.Store32(entry + 8, 0);
    memory.Store32(entry + 12, 0);
    // The upper half gets the number of the present object, the lower half only keeps its last bit
    memory.Store16(entry + 0, uint16_t(word));
    memory.Store32(entry + 0, memory.Load32(entry + 0) & 0xFFFF0001);
    uint32_t index = memory.Load32(table + kEntryCount);
    memory.Store32(table + kEntryCount, index + 1);
    return index;
})

// Whether there is a network session, and it has come far enough to be used (state 4 or more).
//   In:  r3 where to put the session's address, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8246DDD8, ui_state_table_ready, {
    uint32_t out = ctx.r3.u32;
    StoreOverlay memory(stores);
    bool found = false;
    // The network is running
    if (memory.Load8(kStateGlobals) != 0)
    {
        uint32_t table = memory.Load32(kStateGlobals + 88);
        // State 0 is "no session"
        if (memory.Load32(table + kStateWord) != 0)
        {
            if (out != 0)
                memory.Store32(out, table);
            found = true;
        }
    }
    if (!found)
        return 0;
    // Read the address back from where it was put, even when that is 0: the original does so too
    uint32_t table = memory.Load32(out);
    return memory.Load32(table + kStateWord) >= 4 ? 1 : 0;
})

// Gives the network session, if there is one. It doesn't matter how far it is.
//   In:  r3 where to put its address, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8208B8A0, ui_state_table_get, {
    uint32_t out = ctx.r3.u32;
    // The network isn't running
    if (objects::Load8(kStateGlobals) == 0)
        return 0u;
    uint32_t table = objects::Load32(kStateGlobals + 88);
    // State 0 is "no session"
    if (objects::Load32(table + kStateWord) == 0)
        return 0u;
    if (out != 0)
        stores.Store32(out, table);
    return 1u;
})

// Sets three numbers to the same value.
//   In:  r3 the three; r4 value
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(8248E050, triple_reset, {
    uint32_t triple = ctx.r3.u32, value = ctx.r4.u32, sp = ctx.r1.u32;
    // The original leaves its registers on the stack; so do we
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store64(sp - 24, ctx.r30.u64);
    stores.Store64(sp - 16, ctx.r31.u64);
    stores.Store32(sp - 112, sp);
    StoreOverlay memory(stores);
    // The original does it again until all three are the same. (Another thread could change them in between.) The
    // first time is enough; if not, let the original function handle it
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

// Takes the next free place (8 bytes) in one of two tables.
//   In:  r4 who wants it {+12 flags, +16 where its places begin, +18 how many it has}
//   Out: r3 = the place's address, or 0 when the table is full
// (name unconfirmed)
H3_REPLACE_STORES(824572C8, slot_table_allocate, {
    uint32_t owner = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t slots = kSlotTables + kSlots;
    // Without these flags: from the common table, and count one more for the owner
    if ((memory.Load32(owner + 12) & 0x03800000) == 0)
    {
        int32_t counter = int32_t(memory.Load32(kSlotTables + kSlotCounter));
        if (counter >= kSlotCapacity)
            return 0;
        memory.Store32(kSlotTables + kSlotCounter, uint32_t(counter + 1));
        // Can't be right, but the original checks it too
        if (counter == -1)
            return 0;
        memory.Store16(owner + 18, uint16_t(memory.Load16(owner + 18) + 1));
        return (uint32_t(counter) << 3) + slots;
    }
    // With them: from the owner's own part. << 3 multiplies by 8, the size of a place
    uint32_t first = memory.Load16(owner + 16);
    uint32_t base = memory.Load32(kSlotTables + kSlotBase);
    uint32_t index = first + base;
    memory.Store32(kSlotTables + kSlotBase, base + 1);
    return (index << 3) + slots;
})

// Adds a triangle to a table (128 at most).
//   In:  r3 a value that belongs to it; r4, r5 and r6 its three corners
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8244AD78, line_table_add, {
    StoreOverlay memory(stores);
    uint32_t count = memory.Load32(kLineCount);
    // No room
    if (count >= kLineCapacity)
        return ctx.r3.u32;
    memory.Store32(kLineCount, count + 1);
    // 40 bytes for each: three points of 12 bytes, then the value
    uint32_t entry = memory.Load32(memory.Load32(ctx.r13.u32) + 480) + count * 40;
    memory.Store32(entry + 36, ctx.r3.u32);
    const uint32_t points[] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32 };
    for (uint32_t p = 0; p < 3; p++)
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(entry + 12 * p + o, memory.Load32(points[p] + o));
    return ctx.r3.u32;
})

// Marks which of the GPU's constants have changed, so that they are sent to it before the next thing is drawn.
//   In:  r3 the first one; r4 how many
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8244CC78, range_mask_mark, {
    // One bit stands for 4 constants: >> 2 divides by 4
    uint32_t first = ctx.r3.u32 >> 2;
    uint32_t last = uint32_t(ctx.r3.u64 + ctx.r4.u64 - 1) >> 2;
    uint64_t count = uint64_t(last - first) & 0x7F;
    // There are 64 bits in all
    if (count > 0x3F)
        count = 0x3F;
    // So many bits in a row, beginning at the top...
    uint64_t span = uint64_t(int64_t(0x8000000000000000ull) >> count);
    uint32_t mask = objects::Load32(kMaskPointer);
    // ... moved to where they belong, and added to those that are set already
    uint64_t bits = ppc::Srd(span, first & 0x7F) | ppc::Load64(mask);
    stores.Store64(mask, bits);
    return ctx.r3.u32;
})

// Goes through a list for one that fits. Called again and again, it gives them all, one after the other.
//   In:  r4 which owner, or -1 for any; r6 which kind, or 255 or -1 for any; r7 {the last one found, or 0 to begin}
//   Out: r7 = the next one, or 0 when there is none; r3 is the last value that was looked at
// (name unconfirmed)
H3_REPLACE_STORES(82089828, ui_list_find_next, {
    uint32_t cursor = ctx.r7.u32, result = ctx.r3.u32;
    int32_t key = int32_t(ctx.r4.u32), kind = int32_t(ctx.r6.u32);
    uint32_t sentinel = objects::Load32(kListGlobals + 196);
    uint32_t start = objects::Load32(cursor);
    uint32_t node;
    // Begin with the first
    if (start == 0)
        node = objects::Load32(kListGlobals + 192);
    else
    {
        uint32_t at = objects::Load32(kListGlobals + 192);
        for (uint32_t step = 0;; step++)
        {
            // Otherwise look for the last one first. It isn't in the list any more
            if (at == 0 || at == sentinel)
            {
                stores.Store32(cursor, 0);
                return result;
            }
            // Too many: the list must be going round in a circle
            if (step >= kMaxListSteps)
                return std::nullopt;
            uint32_t item = objects::Load32(at + 8);
            if (item != 0 && item == start)
                break;
            at = objects::Load32(at + 0);
        }
        // Go on behind it
        node = objects::Load32(at + 0);
    }
    // Now look for one that fits
    uint32_t found = 0;
    for (uint32_t step = 0; node != 0 && node != sentinel; step++)
    {
        if (step >= kMaxListSteps)
            return std::nullopt;
        uint32_t item = objects::Load32(node + 8);
        if (item != 0)
        {
            bool match = true;
            // Does it belong to the right owner?
            if (key != -1)
            {
                result = objects::Load32(item + 12);
                match = int32_t(result) == key;
            }
            // And is it of the right kind?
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
