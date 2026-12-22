// Finding things by a key: a hash table, short lists, and the properties of physics bodies (docs/ROADMAP.md 6.2).
//
// Everything here only reads. Who uses the hash table and the short lists isn't known yet.
// H3Native/README.md explains how to read these functions; names are guesses.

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
    // +4, +8 of the entry); + 0x20004 + 2 h: s16 count of entries whose home slot is h; + 0x24004 + 2 slot: s16 home
    // slot of the entry in slot.
    constexpr int32_t kTripleKeySlots = 8192;
    constexpr uint32_t kTripleKeyEntries = 8;
    constexpr uint32_t kTripleKeyHomeCounts = 0x20004;  // (h + 0x10002) * 2
    constexpr uint32_t kTripleKeyHomes = 0x24004;       // (slot + 0x12002) * 2

    // Longest per-slot list / property list the replacements walk.
    constexpr int32_t kMaxEntries = 1 << 20;
}

// Finds the place of an entry that is known by three numbers. The three numbers are mixed into one of 8192 "home"
// places. If that place was taken, the entry is in one of the next ones, so the search goes on until it has seen
// every entry with this home.
//   In:  r3 table; r4, r5 and r6 the three numbers
//   Out: r3 = the place, or -1
// (name unconfirmed)
H3_REPLACE_INT(82140AA8, hash_table_find_triple_key, {
    uint32_t table = ctx.r3.u32;
    int32_t a = ctx.r4.s32, b = ctx.r5.s32, c = ctx.r6.s32;
    // Mix the three numbers into one. The multipliers just spread the results out over the table
    int32_t hash = int32_t(uint32_t(a) * 3307u + uint32_t(c) * 337u + uint32_t(b) * 3u);
    // Make it positive without an if: sign is all ones for a negative number, else 0
    uint32_t sign = uint32_t(hash >> 31);
    int32_t magnitude = int32_t((uint32_t(hash) ^ sign) - sign);  // INT_MIN stays INT_MIN
    // The remainder picks one of the 8192 places: where this entry would like to be
    int32_t home = magnitude % kTripleKeySlots;
    // How many entries have this same home. That is how many we need to look at, at most
    int32_t remaining = int16_t(Load16(table + kTripleKeyHomeCounts + uint32_t(home) * 2));
    int32_t found = -1;
    if (remaining <= 0)
        return uint32_t(found);
    // Start at home and walk forward
    int32_t slot = home;
    for (int32_t probes = 0;; probes++)
    {
        // Found it in the last step
        if (found != -1)
            break;
        // Does the entry in this place share our home? If not, it only ended up here: skip it
        if (int16_t(Load16(table + kTripleKeyHomes + uint32_t(slot) * 2)) == home)
        {
            remaining--;
            // Each entry is 16 bytes and starts with its three numbers. All three have to match
            uint32_t entry = table + uint32_t(slot) * 16;
            if (int32_t(Load32(entry + kTripleKeyEntries + 0)) == a && int32_t(Load32(entry + kTripleKeyEntries + 4)) == b &&
                int32_t(Load32(entry + kTripleKeyEntries + 8)) == c)
                found = slot;
        }
        // Next place; after the last one comes the first again
        slot = (slot + 1) % kTripleKeySlots;
        // Been around the whole table: give up
        if (probes > kTripleKeySlots)
            break;
        // Seen every entry with this home: it isn't here
        if (!(remaining > 0))
            break;
    }
    return uint32_t(found);
})

// Finds the newest entry with a certain key in one of several short lists.
//   In:  r3 lists; r4 which list; r5 the key (+64 of an entry)
//   Out: r3 = the entry's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208DBD0, slot_list_find_last, {
    uint32_t lists = ctx.r3.u32, slot = ctx.r4.u32;
    uint32_t key = ctx.r5.u32;
    // How many entries this list has, minus 1 = the place of the newest one
    int32_t i = int32_t(Load32(lists + (slot + 52) * 4)) - 1;
    if (i < 0)
        return 0;
    // A count this big can't be real: let the original function handle it
    if (i >= kMaxEntries)
        return std::nullopt;
    // Every list has room for 10 entries, so list number `slot` starts at 10 * slot
    uint32_t base = slot * 10;
    for (; i >= 0; i--)
    {
        // Walk from the newest entry to the oldest, and stop at the first with the right key
        uint32_t entry = Load32(lists + (base + uint32_t(i) + 2) * 4);
        if (Load32(entry + 64) == key)
            return entry;
    }
    return 0;
})

// Finds which game object record a Havok (physics library) body belongs to.
// Havok lets the game attach numbered properties to a body. Number 0x2001 is the object's physics record.
//   In:  r3 Havok body {+76 its properties, 16 bytes each, +80 how many}
//   Out: r3 = the property's value (its low 32 bits), or NONE when it is missing or 0
// (name unconfirmed)
H3_REPLACE_INT(820FE330, havok_body_get_object, {
    uint32_t owner = ctx.r3.u32;
    // How many properties the body has
    int32_t count = int32_t(Load32(owner + 80));
    if (count >= kMaxEntries)
        return std::nullopt;
    // Look for property 0x2001. Each one is 16 bytes: its number, then at +8 a 64-bit value
    uint32_t list = Load32(owner + 76);
    uint32_t value = 0;
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = list + uint32_t(i) * 16;
        if (Load32(entry) == 0x2001)
        {
            // +12 is the lower half of the 64-bit value
            value = Load32(entry + 12);
            break;
        }
    }
    // A value of 0 means "nothing" as well: answer NONE for both
    return value != 0 ? value : 0xFFFFFFFFu;
})

// Finds which of an object's physics bodies a Havok body is (property 0x2002, see havok_body_get_object).
//   In:  r3 Havok body
//   Out: r3 = the value, all 64 bits, or 0 when it is missing
// (name unconfirmed)
H3_REPLACE_INT64(82104E40, havok_body_get_index, {
    uint32_t owner = ctx.r3.u32;
    // How many properties the body has
    int32_t count = int32_t(Load32(owner + 80));
    if (count >= kMaxEntries)
        return std::nullopt;
    // Look for property 0x2002. Each one is 16 bytes: its number, then at +8 a 64-bit value
    uint32_t list = Load32(owner + 76);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = list + uint32_t(i) * 16;
        if (Load32(entry) == 0x2002)
            // Put the two 32-bit halves together into the 64-bit value
            return uint64_t(Load32(entry + 8)) << 32 | Load32(entry + 12);
    }
    return uint64_t(0);
})
