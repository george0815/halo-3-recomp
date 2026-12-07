// Hash table and list lookups (docs/ROADMAP.md 6.2, data structures: hash
// tables, linked lists), decompiled as H3_REPLACE_INT (replace.h): an
// open-addressed table keyed by three integers, per-slot lists searched
// from the back, and a keyed property list. All read guest memory only.
// What owns these tables isn't known yet: names are guesses ("name
// unconfirmed").

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using objects::Load16;
    using objects::Load32;

    // The triple-key table: 8192 slots. +8 + 16 slot: the slot's keys (+0,
    // +4, +8 of the entry); + 0x20004 + 2 h: s16 count of entries whose home
    // slot is h; + 0x24004 + 2 slot: s16 home slot of the entry in slot.
    constexpr int32_t kTripleKeySlots = 8192;
    constexpr uint32_t kTripleKeyEntries = 8;
    constexpr uint32_t kTripleKeyHomeCounts = 0x20004;  // (h + 0x10002) * 2
    constexpr uint32_t kTripleKeyHomes = 0x24004;       // (slot + 0x12002) * 2

    // Longest per-slot list / property list the replacements walk.
    constexpr int32_t kMaxEntries = 1 << 20;
}

// hash_table_find_triple_key(r3 table, r4 a, r5 b, r6 c) -> the slot whose
// keys are (a, b, c), or -1: home slot |a 3307 + c 337 + b 3| mod 8192,
// then linear probing over the slots whose home it is, as many as the
// home's count (at most 8193 probes) (name unconfirmed).
H3_REPLACE_INT(82140AA8, hash_table_find_triple_key, {
    uint32_t table = ctx.r3.u32;
    int32_t a = ctx.r4.s32, b = ctx.r5.s32, c = ctx.r6.s32;
    int32_t hash = int32_t(uint32_t(a) * 3307u + uint32_t(c) * 337u + uint32_t(b) * 3u);
    uint32_t sign = uint32_t(hash >> 31);
    int32_t magnitude = int32_t((uint32_t(hash) ^ sign) - sign);  // INT_MIN stays INT_MIN
    int32_t home = magnitude % kTripleKeySlots;
    int32_t remaining = int16_t(Load16(table + kTripleKeyHomeCounts + uint32_t(home) * 2));
    int32_t found = -1;
    if (remaining <= 0)
        return uint32_t(found);
    int32_t slot = home;
    for (int32_t probes = 0;; probes++)
    {
        if (found != -1)
            break;
        if (int16_t(Load16(table + kTripleKeyHomes + uint32_t(slot) * 2)) == home)
        {
            remaining--;
            uint32_t entry = table + uint32_t(slot) * 16;
            if (int32_t(Load32(entry + kTripleKeyEntries + 0)) == a && int32_t(Load32(entry + kTripleKeyEntries + 4)) == b &&
                int32_t(Load32(entry + kTripleKeyEntries + 8)) == c)
                found = slot;
        }
        slot = (slot + 1) % kTripleKeySlots;
        if (probes > kTripleKeySlots)
            break;
        if (!(remaining > 0))
            break;
    }
    return uint32_t(found);
})

// slot_list_find_last(r3 lists, r4 slot, r5 key) -> the last entry of the
// slot's list whose +64 word is the key, or 0: the list's count is the
// word at lists + (slot + 52) 4 (read after a lwsync), its entries the
// words at lists + (slot 10 + i + 2) 4, searched from the back (name
// unconfirmed).
H3_REPLACE_INT(8208DBD0, slot_list_find_last, {
    uint32_t lists = ctx.r3.u32, slot = ctx.r4.u32;
    uint32_t key = ctx.r5.u32;
    int32_t i = int32_t(Load32(lists + (slot + 52) * 4)) - 1;
    if (i < 0)
        return 0;
    if (i >= kMaxEntries)
        return std::nullopt;
    uint32_t base = slot * 10;
    for (; i >= 0; i--)
    {
        uint32_t entry = Load32(lists + (base + uint32_t(i) + 2) * 4);
        if (Load32(entry + 64) == key)
            return entry;
    }
    return 0;
})

// property_list_find_2001(r3 owner) -> the low word of the 64-bit value of
// the owner's first property keyed 0x2001 (list at +76, count at +80, 16
// bytes each: +0 key, +8 value), or -1 when there's none or it is 0 (name
// unconfirmed).
H3_REPLACE_INT(820FE330, property_list_find_2001, {
    uint32_t owner = ctx.r3.u32;
    int32_t count = int32_t(Load32(owner + 80));
    if (count >= kMaxEntries)
        return std::nullopt;
    uint32_t list = Load32(owner + 76);
    uint32_t value = 0;
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = list + uint32_t(i) * 16;
        if (Load32(entry) == 0x2001)
        {
            value = Load32(entry + 12);
            break;
        }
    }
    return value != 0 ? value : 0xFFFFFFFFu;
})

// property_list_find_2002(r3 owner) -> r3: the full 64-bit value (+8) of
// the owner's first property keyed 0x2002 (property_list_find_2001's
// sibling: same list at +76, count at +80), or 0 when there's none; no -1
// substitute, and callers use all 64 bits (H3_REPLACE_INT64) (name
// unconfirmed).
H3_REPLACE_INT64(82104E40, property_list_find_2002, {
    uint32_t owner = ctx.r3.u32;
    int32_t count = int32_t(Load32(owner + 80));
    if (count >= kMaxEntries)
        return std::nullopt;
    uint32_t list = Load32(owner + 76);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = list + uint32_t(i) * 16;
        if (Load32(entry) == 0x2002)
            return uint64_t(Load32(entry + 8)) << 32 | Load32(entry + 12);
    }
    return uint64_t(0);
})
