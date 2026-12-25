// Three small lookups in tables.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    constexpr uint32_t kIndexTables = 0x8202861C;  // three tables; the numbers in the first are places in the next one
    constexpr uint32_t kIndexedWords = 0x8273E708;  // a table of numbers
}

// Gives how much of something that is being loaded can be read now.
//   In:  r3 owner {+8 and +12 what was loaded so far, +24 slots of 20 bytes: how much was read, +56 what is wanted};
//        r4 slot; r5 where to put how much; r6 where to put 1 there is something
//   Out: r3 = 1, or 0 when nothing is wanted
// (name unconfirmed)
H3_REPLACE_STORES(8221B6F8, slot_get_pending_range, {
    uint32_t owner = ctx.r3.u32, slot = ctx.r4.u32;
    // (16 bytes for each slot)
    uint32_t entry = owner + (slot << 4);
    if (objects::Load32(entry + 56) == 0)
        return 0;
    // Something else is wanted: there is nothing to read here
    if (objects::Load32(entry + 60) != 0)
    {
        stores.Store8(ctx.r6.u32, 0);
        return 1;
    }
    // As much as is wanted, but not more than there is
    uint32_t limit = objects::Load32(owner + ((slot + 4) << 4));
    uint32_t available = objects::Load32(owner + 12) - objects::Load32(owner + slot * 20 + 24) + objects::Load32(owner + 8);
    if (!(limit > available))
        available = limit;
    // Tell how much, and that there is something
    stores.Store32(ctx.r5.u32, available);
    stores.Store8(ctx.r6.u32, 1);
    return 1;
})

// Gives which animations fit when a unit flinches ("ping"), by how hard it was hit.
//   In:  r3 how hard, 0 to 7; r4 where to put the animation for the whole body: "h_ping", "airborne_dead", "landing_dead" or none;
//        r5 where to put
//        how it has to stand for that ("combat"), or none; r6 where to put the one for a part of the body: "s_ping", "h_ping",
//        "s_kill",
//        "h_kill", or none. Each of the three can be 0: not wanted
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82396BB8, ping_get_animation_names, {
    // 4 bytes for each entry. The first two numbers are in tables of their own, 8 entries each
    uint32_t offset = uint32_t(int32_t(int16_t(uint16_t(ctx.r3.u32)))) << 2;
    if (ctx.r4.u32 != 0)
        stores.Store32(ctx.r4.u32, objects::Load32(kIndexTables + 32 + offset));
    if (ctx.r5.u32 != 0)
        stores.Store32(ctx.r5.u32, objects::Load32(kIndexTables + 64 + offset));
    if (ctx.r6.u32 == 0)
        return ctx.r3.u32;
    // The third one goes over another table, or there is none
    int32_t j = int16_t(uint16_t(objects::Load32(kIndexTables + offset)));
    if (j == -1)
    {
        stores.Store32(ctx.r6.u32, objects::kNone);
        return ctx.r3.u32;
    }
    stores.Store32(ctx.r6.u32, objects::Load32(kIndexedWords + (uint32_t(j) << 2)));
    return ctx.r3.u32;
})

// Finds something by two numbers in a hash table: a formula makes a place from the numbers; all with the same place
// form a list.
//   In:  r3 and r4 the two numbers; r5 where to put what was found
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(821571B0, keyed_word_table_find, {
    constexpr uint32_t kTables = 0x82A18D30;  // hash tables, one for each thread
    constexpr uint32_t kTableBytes = 50196;
    constexpr uint32_t kMaxChain = 0x10000;
    h3::native::cseries::StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, ctx.r30.u32);
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, ctx.r31.u32);
    memory.Store32(sp - 112, sp);
    // There is one table for each thread
    uint32_t index = memory.Load32(memory.Load32(ctx.r13.u32) + 116);
    uint32_t table = index * kTableBytes + kTables - 0x10000 + 31740;
    uint32_t key = ((ctx.r3.u32 << 12) | ctx.r4.u32) & 0xFFFF;
    int32_t mask = int16_t(memory.Load16(table + 33794));
    // The formula
    int32_t bucket = int16_t(uint16_t(ctx.r4.u32 * 3307 + ctx.r3.u32 * 3)) & mask;
    int32_t node = int16_t(memory.Load16(table + (uint32_t(bucket) << 1)));
    uint32_t found = 0;
    for (uint32_t steps = 0; node != -1; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t at = (uint32_t(node) << 3) + table;
        // Go along the list until both numbers are right
        if (memory.Load16(at + 1028) == key)
        {
            found = ((uint32_t(node) + 128) << 3) + table;
            break;
        }
        node = int16_t(memory.Load16(at + 1030));
    }
    if (found == 0)
        return 0u;
    memory.Store32(ctx.r5.u32, memory.Load32(found));
    return 1u;
})
