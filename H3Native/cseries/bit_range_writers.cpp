// Marking what is needed in lists of bits, and finding where something is in a file that is stored in pieces.
//
// A "bit vector" is a long row of bits, one for each thing: 1 means yes. ">> 5" picks the word (32 bits in each), & 31 the
// bit in it.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82140D00, bit_vector_mark_entry_indices);
H3_GAME_FUNCTION(8221BC58, range_list_map_offset);
H3_GAME_FUNCTION(8221DEB0, bit_vectors_mark_entry_closure);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;

    // Sets one bit in a long row of bits. ">> 5" picks the word (32 bits in each), & 31 the bit in it
    void SetBit(uint32_t bits, uint32_t number)
    {
        const uint32_t word = bits + (number >> 5) * 4;
        Store32(word, Load32(word) | 1u << (number & 31));
    }

    bool IsBitSet(uint32_t bits, uint32_t number)
    {
        return (Load32(bits + (number >> 5) * 4) >> (number & 31) & 1) != 0;
    }
}

// Marks everything that an entry needs: its own things and those of its groups.
//   In:  r3 table {+4 numbers of things, +12 groups, +20 numbers of groups, +24 how many entries, +28 entries}; r4 entry; r5 the bits for the
//          groups that are done; r6 the bits for the things that are needed (in both registers the upper half says where the bits are, the lower half
//          how many)
//   Out: r3 = 1, or 0 when there is no such entry
// (name unconfirmed)
H3_REPLACE_INT(8221DEB0, bit_vectors_mark_entry_closure, {
    const uint32_t table = ctx.r3.u32, number = ctx.r4.u32;
    const uint64_t groupsDone = ctx.r5.u64, things = ctx.r6.u64;
    const uint32_t caller = ctx.r1.u32;
    GuestFrame frame(ctx, base, 64);
    // The original keeps both in its caller's part of the stack; so do we
    Store64(caller + 32, groupsDone);
    Store64(caller + 40, things);
    if (number >= Load32(table + 24))
        return 0u;
    // An entry {+0 how many groups, +2 the first of them, or -1 for an empty entry, +4 how many things of its own, +6 the first of them}
    const uint32_t entry = Load32(table + 28) + number * 8, firstGroup = SignedShort(entry + 2);
    if (firstGroup == kNone)
        return 0u;
    const uint32_t done = uint32_t(groupsDone >> 32), needed = uint32_t(things >> 32);
    const uint32_t groups = Load16(entry);
    for (uint32_t i = 0; i < groups; i++)
    {
        // Its lower half is the number. A group that is done already isn't done once more
        const uint32_t group = Load32(Load32(table + 20) + (firstGroup + i) * 4);
        if (IsBitSet(done, group & 0xFFFF))
            continue;
        ctx.r5.u64 = things;
        Call(ctx, base, bit_vector_mark_entry_indices, table, group);
        SetBit(done, group & 0xFFFF);
    }
    // Then the entry's own things
    const uint32_t own = Load16(entry + 4), firstOwn = SignedShort(entry + 6);
    for (uint32_t i = 0; i < own; i++)
        SetBit(needed, Load32(Load32(table + 4) + (firstOwn + i) * 4) & 0xFFFF);
    return 1u;
})

// Finds where a place in some data really is. The data is in two parts, each made of pieces: one that is always there, and one that is
// loaded when it is needed.
//   In:  r3 owner {+4 lists of pieces, +20 records}; r4 which record; r5 place; r6 is only passed on; r7 where to put which part (0 or 1); r8
//          where to put the place in it
//   Out: r3 = 1, or 0 when it is in neither
// (name unconfirmed)
H3_REPLACE_INT(8221BB78, range_pair_map_offset, {
    const uint32_t owner = ctx.r3.u32, number = ctx.r4.u32, place = ctx.r5.u32, partOut = ctx.r7.u32, placeOut = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    // A record has 16 bytes {+4 and +8 where the two parts begin, +12 and +14 which list says what pieces each has, or -1}
    const uint32_t record = Load32(owner + 20) + number * 16, firstList = SignedShort(record + 12), secondList = SignedShort(record + 14);
    // It isn't in pieces: the place stays as it is
    if (firstList == kNone)
    {
        Store8(partOut, 0);
        Store32(placeOut, place);
        return 1u;
    }
    // Try the part that is loaded when it is needed, then the other one
    if (secondList != kNone && True(Call(ctx, base, range_list_map_offset, owner, secondList, place, 0u, placeOut)))
    {
        Store8(partOut, 1);
        Store32(placeOut, Load32(record + 8) + Load32(placeOut));
        return 1u;
    }
    if (!True(Call(ctx, base, range_list_map_offset, owner, firstList, place, 0u, placeOut)))
        return 0u;
    Store8(partOut, 0);
    Store32(placeOut, Load32(record + 4) + Load32(placeOut));
    return 1u;
})

// Marks everything that an entry needs, unless that was done before.
//   In:  r3 owner {+4 table, +16 the bits for groups, +8208 those for things, +16400 those for entries that are done}; r4 entry
//   Out: r3 = 1, or 0 when there is no such entry
// (name unconfirmed)
H3_REPLACE_INT(82140C38, bit_vector_mark_entry_once, {
    const uint32_t owner = ctx.r3.u32, entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t entriesDone = owner + 16400, number = entry & 0xFFFF;
    if (IsBitSet(entriesDone, number))
        return 1u;
    // Two rows of bits, each as {where it is, how many bits it has}: both go into one register
    Store32(frame.Address(0), owner + 16);
    Store32(frame.Address(4), 0xFFFF);
    Store32(frame.Address(8), owner + 8208);
    Store32(frame.Address(12), 0xFFFF);
    if (entry == kNone)
        return 0u;
    constexpr uint32_t kEntryTable = 0x28004;  // where in the large table the one with the entries is
    ctx.r5.u64 = Load64(frame.Address(8));
    ctx.r6.u64 = Load64(frame.Address(0));
    const uint32_t isThere = Call(ctx, base, bit_vectors_mark_entry_closure, Load32(Load32(owner + 4)) + kEntryTable, entry);
    if (True(isThere))
        SetBit(entriesDone, number);
    return isThere;
})
