// Game table writers (docs/ROADMAP.md 6.4 simulation): a pending slot's
// readable range and a three-way constant table lookup into caller
// outputs, decompiled as H3_REPLACE_STORES (replace.h). Both are
// frameless, stack-free leaves with no float arithmetic. Names are guesses
// ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    // lis -32253 (0x82030000) - 31204: three word tables of 82396BB8 (+0
    // s16 indexes into the second table, +32, +64 values).
    constexpr uint32_t kIndexTables = 0x8202861C;
    // lis -32140 (0x82740000) - 6392: the words the +0 indexes pick.
    constexpr uint32_t kIndexedWords = 0x8273E708;
}

// slot_get_pending_range(r3 owner, r4 slot, r5 out size, r6 out byte) ->
// r3: the slot's word +56 + 16 x slot (read after an lwsync) is 0 -> 0,
// nothing stored. Its +60 word set -> *r6 = 0, r3 = 1. Else *r5 = the
// unsigned min of word +64 + 16 x slot and +12 - (word +24 + 20 x slot) +
// +8, *r6 = 1, r3 = 1 (name unconfirmed).
H3_REPLACE_STORES(8221B6F8, slot_get_pending_range, {
    uint32_t owner = ctx.r3.u32, slot = ctx.r4.u32;
    uint32_t entry = owner + (slot << 4);
    if (objects::Load32(entry + 56) == 0)
        return 0;
    if (objects::Load32(entry + 60) != 0)
    {
        stores.Store8(ctx.r6.u32, 0);
        return 1;
    }
    uint32_t limit = objects::Load32(owner + ((slot + 4) << 4));
    uint32_t available = objects::Load32(owner + 12) - objects::Load32(owner + slot * 20 + 24) + objects::Load32(owner + 8);
    if (!(limit > available))
        available = limit;
    stores.Store32(ctx.r5.u32, available);
    stores.Store8(ctx.r6.u32, 1);
    return 1;
})

// constant_table_lookup_three(r3 s16 index, r4 / r5 / r6 outputs or 0) ->
// r3 as it came: *r4 = table word +32 + 4i, *r5 = +64 + 4i, *r6 = the
// word 0x8273E708 + 4j for j = the s16 low half of table word +4i, or NONE
// when j is -1 (name unconfirmed).
H3_REPLACE_STORES(82396BB8, constant_table_lookup_three, {
    uint32_t offset = uint32_t(int32_t(int16_t(uint16_t(ctx.r3.u32)))) << 2;
    if (ctx.r4.u32 != 0)
        stores.Store32(ctx.r4.u32, objects::Load32(kIndexTables + 32 + offset));
    if (ctx.r5.u32 != 0)
        stores.Store32(ctx.r5.u32, objects::Load32(kIndexTables + 64 + offset));
    if (ctx.r6.u32 == 0)
        return ctx.r3.u32;
    int32_t j = int16_t(uint16_t(objects::Load32(kIndexTables + offset)));
    if (j == -1)
    {
        stores.Store32(ctx.r6.u32, objects::kNone);
        return ctx.r3.u32;
    }
    stores.Store32(ctx.r6.u32, objects::Load32(kIndexedWords + (uint32_t(j) << 2)));
    return ctx.r3.u32;
})

// keyed_word_table_find(r3 / r4 key halves, r5 out) -> 1 with *r5 = the
// found entry's word, else 0: LR, r30 / r31 and the 112-byte frame
// recorded. The table: TLS 116's word x 50196 + 0x82A18D30 (lis -32094 -
// 29392), - 33796 (addis -1, + 31740). 820B0C08 (frameless, inlined):
// bucket = s16(r4 x 3307 + r3 x 3) & s16 table +33794, head = s16 table
// +2 bucket; chain through 8-byte nodes at +1024 (u16 +4 key, s16 +6
// next) for the key (r3 << 12 | r4) & 0xFFFF; found -> table + (i + 128)
// x 8 (name unconfirmed).
H3_REPLACE_STORES(821571B0, keyed_word_table_find, {
    constexpr uint32_t kTables = 0x82A18D30;
    constexpr uint32_t kTableBytes = 50196;
    constexpr uint32_t kMaxChain = 0x10000;
    h3::native::cseries::StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, ctx.r30.u32);
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, ctx.r31.u32);
    memory.Store32(sp - 112, sp);
    uint32_t index = memory.Load32(memory.Load32(ctx.r13.u32) + 116);
    uint32_t table = index * kTableBytes + kTables - 0x10000 + 31740;
    uint32_t key = ((ctx.r3.u32 << 12) | ctx.r4.u32) & 0xFFFF;
    int32_t mask = int16_t(memory.Load16(table + 33794));
    int32_t bucket = int16_t(uint16_t(ctx.r4.u32 * 3307 + ctx.r3.u32 * 3)) & mask;
    int32_t node = int16_t(memory.Load16(table + (uint32_t(bucket) << 1)));
    uint32_t found = 0;
    for (uint32_t steps = 0; node != -1; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t at = (uint32_t(node) << 3) + table;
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
