// Small functions of the simulation: memory for the physics library and for objects, a cache, how things move that something
// else moves, and a few that work with lists of numbers.
//
// Two ways to manage memory are found here. The first (pool_...) has blocks of a few fixed sizes: free ones of the same
// size form a list, so that getting one and giving it back is very fast. The second (offset_list_...) has blocks of any
// size, one after the other; they point to each other by their distance from the beginning, not by address.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82260350, hashed_cache_insert);
H3_GAME_FUNCTION(82286040, offset_list_unlink);
H3_GAME_FUNCTION(822DFB90, motion_record_update_flags);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    // The memory of the physics library: blocks of a few fixed sizes. All free ones of one size form a list, their first word is the next one.
    // It has 450 pages of 8 KB: small blocks (512 bytes at most) are cut from pages at its beginning, each large one from a page at its end
    constexpr uint32_t kPageBytes = 8192, kPages = 450, kFirstPage = 3408, kLastPage = 0x384D50, kUsablePageBytes = 8128, kLargestSmall = 512;
    constexpr uint32_t kFirstFree = 2620, kBlockBytes = 2688, kInUse = 3328, kCut = 0x384D88, kFree = 0x384DCC;  // one word for each size
    constexpr uint32_t kSmallSizes = 2756, kLargeSizes = 3272;  // which size to take: a byte for each length, or a word for each KB
    constexpr uint32_t kCutPage = 2608, kCutEnd = 2612, kCutAt = 2616, kPagesTaken = 3304, kSmallPages = 0x384D80, kLargePages = 0x384D84;

    // Where the numbers of the size start that a block of so many bytes gets. 4 bytes for each size
    uint32_t SizeOf(uint32_t pool, uint32_t bytes)
    {
        if (int32_t(bytes) <= int32_t(kLargestSmall))
            return pool + Signed8(Load8(pool + kSmallSizes + bytes)) * 4;
        return pool + Load32(pool + kLargeSizes + uint32_t(int32_t(bytes - 1) >> 10) * 4) * 4;
    }

    // Counts by one more or less
    void Count(uint32_t address, int32_t by)
    {
        Store32(address, Load32(address) + uint32_t(by));
    }

    // Puts a block that was just cut from a page to the front of the list of free ones
    void AddCutBlock(uint32_t size, uint32_t block)
    {
        Count(size + kInUse, -1);
        Count(size + kCut, 1);
        Count(size + kFree, 1);
        Store32(block, Load32(size + kFirstFree));
        Store32(size + kFirstFree, block);
    }

    // A cache of the physics library: 4096 lists (their first entry, 16 bits), 512 entries {+0 key, +4 kind, +6 which list, +8 next, +10 previous},
    // and 176 bytes of data for each entry
    constexpr uint32_t kLists = 4096, kEntries = 512, kEntryBytes = 12, kEntriesAt = 8192, kDataAt = 14336, kDataBytes = 176;
    constexpr uint32_t kEntriesUsed = 0x19800, kNextEntry = 0x19804;

    uint32_t CacheEntry(uint32_t which)
    {
        return kPhysicsBlocks + kEntriesAt + which * kEntryBytes;
    }
    uint32_t CacheData(uint32_t which)
    {
        return kPhysicsBlocks + kDataAt + which * kDataBytes;
    }

    // Which list something is in: the key, turned by three different distances, and mixed so that similar keys land in different ones
    uint32_t CacheList(uint32_t kind, uint32_t key)
    {
        const uint32_t a = ShiftRight(key, kind + 12) | ShiftLeft(key, kind + 20), b = ShiftRight(key, kind + 24) | ShiftLeft(key, kind + 8);
        const uint32_t c = ShiftLeft(key, kind + 36) | ShiftLeft(key, kind - 4);
        return (a + b + c + key) % kLists;
    }
}

// Tells whether the account of a user may use the online service. While the console's own menu is open, the last answer counts.
//   In:  r3 the user's record (2,512 bytes each)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208B050, user_account_can_go_online, {
    const uint32_t user = ctx.r3.u32;
    constexpr uint32_t kLastAnswers = 0x8319AE98, kUserBytes = 2512, kSignedInBytes = 72;
    constexpr int32_t kControllers = 4;
    // Nobody has a controller with another number
    const int32_t controller = int16_t(Load16(user + 2));
    if (controller < 0 || controller >= kControllers)
        return 0;
    // While the console shows a page of its own, the last answer counts
    const uint32_t which = Divide(user - kConsoleUsers, kUserBytes);
    if (Load8(kGuideIsOpen) != 0)
        return Load8(kLastAnswers + which);
    const uint32_t answer = Load8(kSignedInCanGoOnline + which * kSignedInBytes);
    Store8(kLastAnswers + which, answer);
    return answer;
})

// Gives a block of memory back to the physics library's memory.
//   In:  r3 memory; r4 block; r5 how many bytes it has
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822E0608, pool_free_block_push, {
    const uint32_t pool = ctx.r3.u32, block = ctx.r4.u32, bytes = ctx.r5.u32;
    const uint32_t size = SizeOf(pool, bytes), first = Load32(size + kFirstFree);
    Count(size + kInUse, -1);
    Count(size + kFree, 1);
    // It becomes the first one in the list of free blocks
    Store32(block, first);
    Store32(size + kFirstFree, block);
    return pool;
})

// Takes a block of memory out of the list of those in use: it is free now.
//   In:  r3 memory {+44 how much is free, +52 the last block, +56 the first}; r4 where the block is in it. 16 bytes before the block are about
//          it: {+0 its bytes, +8 the previous one, +12 the next}. All of these are distances from the start of the memory; 0 is none
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82286040, offset_list_unlink, {
    const uint32_t memory = ctx.r3.u32, place = ctx.r4.u32;
    constexpr uint32_t kHeadBytes = 16;
    const uint32_t entry = place == kHeadBytes ? 0 : memory + place - kHeadBytes;
    Store32(memory + 44, Load32(entry) + Load32(memory + 44));
    // The next one gets the previous one as its neighbor; with no next one, the end of the list moves
    const uint32_t next = Load32(entry + 12);
    Store32(next != 0 ? memory + next + 8 : memory + 52, Load32(entry + 8));
    // And the other way round
    const uint32_t previous = Load32(entry + 8), after = Load32(entry + 12);
    Store32(previous != 0 ? memory + previous + 12 : memory + 56, after);
    return memory;
})

// Deletes an object: gives its memory back, then its place in the list.
//   In:  r3 object
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8231CF08, object_delete_with_offset_entry, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if (data != 0)
    {
        const uint32_t pool = TlsSlot(ctx, tls::kObjectPool);
        // The memory of its data, given as the distance from the start of the pool
        Call(ctx, base, offset_list_unlink, pool, data - pool);
        Store32(entry + 12, 0);
    }
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kObjects), object);
})

namespace
{
    // Is it another thing than in the last tick that moves it? {two numbers with 16 bits}
    bool IsNewMover(uint32_t known, uint32_t motion)
    {
        return Load16(motion + 80) != Load16(known + 36) || Load16(motion + 82) != Load16(known + 38);
    }
}

// Notes for the physics whether something that moves a body has jumped, and adds a push that was asked for.
//   In:  r3 what is known from the last tick {+12 the push, +36 and +38 what moves it, +41 whether there is a push}; r4 result {+0 flags, +84
//          whether there is a push, +88 the push}; r5 how it moves now {+44 where it is, +56 where it was, +80 and +82 what moves it, +248 its own
//          push}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822DFB90, motion_record_update_flags, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t known = ctx.r3.u32, result = ctx.r4.u32, motion = ctx.r5.u32;
    constexpr uint32_t kHasJumped = 4, kFarSquared = 0x82058714;  // 0.01: 10 cm, squared
    if (!IsNewMover(known, motion))
    {
        // By Pythagoras, but without the root: has it moved by more than that since the last tick?
        const double x = Single(Real(motion + 44) - Real(motion + 56)), z = Single(Real(motion + 52) - Real(motion + 64)),
                     y = Single(Real(motion + 48) - Real(motion + 60));
        const double squared = Single(y * y + Single(z * z + Single(x * x)));
        if (squared > Real(kFarSquared))
            Store32(result, Load32(result) | kHasJumped);
    }
    if (Load8(known + 41) == 0)
        return known;
    // The push from outside counts once
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(result + 88 + i, Single(Real(motion + 248 + i) + Real(known + 12 + i)));
    Store8(result + 84, 1);
    Store8(known + 41, 0);
    return known;
})

// Works out how fast something moves that others stand on (a lift), so that they move with it without lagging behind.
//   In:  r3 what is known from the last tick {+24 speed, +36 what moves it}; r4 result {+12 speed}; r5 how it moves now {+44 where it is, +56
//          where it was, +68 speed, +80 what moves it}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822DF9E0, motion_record_extrapolate, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t known = ctx.r3.u32, result = ctx.r4.u32, motion = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, motion_record_update_flags, known, result, motion);
    const uint32_t clock = TlsSlot(ctx, tls::kGameTimeGlobals);
    const double secondsPerTick = Real(clock + 8), ticksPerSecond = Single(double(int16_t(Load16(clock + 4))));
    // By its speed it would be a bit further now than where it was. How far is that from where it is, for each second? And how much does this differ
    // from its speed?
    double wanted[3], difference[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        const double speed = Real(motion + 68 + i * 4), expected = Single(speed * secondsPerTick + Real(motion + 56 + i * 4));
        wanted[i] = Single(Single(expected - Real(motion + 44 + i * 4)) * ticksPerSecond);
        difference[i] = Single(wanted[i] - speed);
    }
    for (uint32_t i = 0; i < 3; i++)
        StoreFloat(frame.Address(0) + i * 4, wanted[i]);
    // Compare the squares: that saves a square root
    const double most = Single(secondsPerTick * Real(kHalf));
    const double squared = Single(difference[0] * difference[0] + Single(difference[2] * difference[2] + Single(difference[1] * difference[1])));
    if (squared < Single(most * most) || IsNewMover(known, motion))
        // Only a little, or something new moves it: take it as it is
        Copy(result + 12, frame.Address(0), 12);
    else
    {
        // Too much: go only a part of the way, so that the speed changes by no more than is allowed in a tick
        const double part = Single(most / Single(Single(std::sqrt(squared)) * secondsPerTick));
        for (uint32_t i = 0; i < 3; i++)
            StoreFloat(result + 12 + i * 4, Single(Real(motion + 68 + i * 4) + Single(difference[i] * part)));
    }
    // Remember it for the next tick
    Copy(known + 24, motion + 68, 12);
    Store16(known + 36, Load16(motion + 80));
    Store16(known + 38, Load16(motion + 82));
    return known;
})

// Gives how far a number is between two others, 0 to 1, on something that repeats like a clock ("from 11 to 2").
//   In:  f1 number; f2 from; f3 to; f4 after how much it repeats; r7 where to put it
//   Out: r3 = 1, or 0 when it isn't between them. (Then what was at r7 is still brought between 0 and 1)
// (name unconfirmed)
H3_REPLACE_INT(8228FA80, range_fraction_wrapped, {
    ppc::FlushModeOff flushModeOff(ctx);
    const double number = ctx.f1.f64, from = ctx.f2.f64, to = ctx.f3.f64, period = ctx.f4.f64;
    const uint32_t out = ctx.r7.u32;
    uint32_t isBetween = 0;
    if (from > to)
    {
        // Over the end and on from the beginning: as long as both parts together. In which of them is the number?
        const double toEnd = Single(period - from), length = Single(toEnd + to);
        if (!(number < from))
        {
            StoreFloat(out, Single(Single(number - from) / length));
            isBetween = 1;
        }
        else if (!(number > to))
        {
            StoreFloat(out, Single(Single(toEnd + number) / length));
            isBetween = 1;
        }
    }
    else if (!(number < from) && !(number > to))
    {
        // When both ends are the same, it is at the end
        const double length = Single(to - from);
        StoreFloat(out, length > Real(kZero) ? Single(Single(number - from) / length) : Real(kOne));
        isBetween = 1;
    }
    StoreFloat(out, ClampToUnit(Real(out)));
    return isBetween;
})

// Multiplies certain numbers of a list, for the physics.
//   In:  r3 numbers; r4 which ones: how many in its upper half, and in its lower half the address of their places; f1 by what
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82289B90, reals_scale_indexed, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t numbers = ctx.r3.u32;
    const double factor = ctx.f1.f64;
    // Both halves go over the stack
    const uint32_t which = ctx.r1.u32 + 24;
    Store64(which, ctx.r4.u64);
    const int32_t count = int32_t(Load32(which));
    const uint32_t places = Load32(which + 4);
    for (int32_t i = 0; i < count; i++)
    {
        const uint32_t number = numbers + Load32(places + uint32_t(i) * 4) * 4;
        StoreFloat(number, Single(Real(number) * factor));
    }
    return numbers;
})

// Puts the six numbers of a symmetric matrix into a larger list, each a certain distance after the other, and multiplies them.
//   In:  r3 six numbers; r4 where to; r5 the first place; r6 distance; f1 for the 2nd, 3rd and 6th; f2 for the others
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82289C58, reals_scatter_scaled, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t numbers = ctx.r3.u32, out = ctx.r4.u32, first = ctx.r5.u32, distance = ctx.r6.u32;
    const double factor = ctx.f1.f64, factorOfOthers = ctx.f2.f64;
    const auto Place = [&](uint32_t which) { return out + (first + which * distance) * 4; };
    for (uint32_t i = 0; i < 6; i++)
        StoreFloat(Place(i), Real(numbers + i * 4));
    // All six are copied before the first one is multiplied: with a distance of 0 they all go to the same place
    for (uint32_t i : {1u, 5u, 2u})
        StoreFloat(Place(i), Single(Real(Place(i)) * factor));
    for (uint32_t i : {0u, 4u, 3u})
        StoreFloat(Place(i), Single(Real(Place(i)) * factorOfOthers));
    return numbers;
})

// Gets a block of memory from the physics library's memory.
//   In:  r3 memory; r4 how many bytes, 8192 at most
//   Out: r3 = block, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82103AE8, pool_block_allocate, {
    const uint32_t pool = ctx.r3.u32, bytes = ctx.r4.u32;
    constexpr uint32_t kCutAtOnce = 512;
    if (int32_t(bytes) > int32_t(kPageBytes))
        return 0;
    const uint32_t size = SizeOf(pool, bytes), free = Load32(size + kFirstFree);
    Count(size + kInUse, 1);
    // Is there a free one of this size? Take the first
    if (free != 0)
    {
        Store32(size + kFirstFree, Load32(free));
        Count(size + kFree, -1);
        return free;
    }
    // All pages are taken: there is no memory left. (Small blocks ask this only when their present page is full)
    const uint32_t blockBytes = Load32(size + kBlockBytes);
    const bool isSmall = int32_t(bytes) <= int32_t(kLargestSmall),
               needsPage = !isSmall || Load32(pool + kCutAt) + blockBytes > Load32(pool + kCutEnd);
    if (needsPage && int32_t(Load32(pool + kSmallPages) + Load32(pool + kLargePages)) >= int32_t(kPages))
        return 0;
    uint32_t block, inUse;
    if (isSmall)
    {
        if (needsPage)
        {
            // Begin a new page. Its last 64 bytes aren't used
            const uint32_t page = pool + kFirstPage + Load32(pool + kSmallPages) * kPageBytes;
            Count(pool + kSmallPages, 1);
            Count(pool + kPagesTaken, 1);
            Store32(pool + kCutPage, page);
            Store32(pool + kCutAt, page);
            Store32(pool + kCutEnd, page + kUsablePageBytes);
        }
        // Cut the block from the page: the next one begins right after it
        block = Load32(pool + kCutAt);
        Store32(pool + kCutAt, block + blockBytes);
        inUse = Load32(size + kInUse);
        // Cut a few more at once for the list of free ones: until it is 512 bytes or more and a multiple of 256, or until the page is full
        for (uint32_t cut = blockBytes; int32_t(cut) < int32_t(kCutAtOnce) || cut % 256 != 0; cut += blockBytes)
        {
            const uint32_t next = Load32(pool + kCutAt);
            if (next + blockBytes >= Load32(pool + kCutEnd))
                break;
            AddCutBlock(size, next);
            Store32(pool + kCutAt, Load32(pool + kCutAt) + blockBytes);
        }
    }
    else
    {
        // A page of its own from the other end. What the block doesn't need of it goes to the list of free ones, too
        Count(pool + kLargePages, 1);
        Count(pool + kPagesTaken, 1);
        inUse = Load32(size + kInUse);
        block = pool + kLastPage - Load32(pool + kLargePages) * kPageBytes;
        for (uint32_t cut = blockBytes; int32_t(cut) < int32_t(kPageBytes); cut += blockBytes)
            AddCutBlock(size, block + cut);
    }
    // Only the block that the caller gets is in use
    Store32(size + kInUse, inUse);
    Count(size + kCut, 1);
    return block;
})

// Makes a place in a cache for something that was worked out, so that it needn't be done again.
//   In:  r3 kind and r4 key: what it is about
//   Out: r3 = the place (176 bytes)
// (name unconfirmed)
H3_REPLACE_INT(82260350, hashed_cache_insert, {
    const uint32_t kind = ctx.r3.u32, key = ctx.r4.u32;
    const uint32_t which = Load32(kPhysicsBlocks + kNextEntry), entry = CacheEntry(which), list = CacheList(kind, key);
    if (Load32(kPhysicsBlocks + kEntriesUsed) == kEntries)
    {
        // All places are taken: the oldest has to go. The one before it in its list, or the list itself, now goes on with the one after it
        const uint32_t previous = SignedShort(entry + 10);
        Store16(previous != kNone ? CacheEntry(previous) + 8 : kPhysicsBlocks + SignedShort(entry + 6) * 2, Load16(entry + 8));
        const uint32_t next = SignedShort(entry + 8);
        if (next != kNone)
            Store16(CacheEntry(next) + 10, Load16(entry + 10));
        for (uint32_t i = 0; i < kEntryBytes; i += 4)
            Store32(entry + i, kNone);
    }
    else
        Store32(kPhysicsBlocks + kEntriesUsed, Load32(kPhysicsBlocks + kEntriesUsed) + 1);
    // The new one becomes the first in its list
    const uint32_t listAt = kPhysicsBlocks + list * 2, first = SignedShort(listAt);
    Store32(entry, key);
    Store16(entry + 4, kind);
    Store16(entry + 6, list);
    Store16(entry + 10, 0xFFFF);
    Store16(entry + 8, first);
    Store16(listAt, which);
    if (first != kNone)
        Store16(CacheEntry(first) + 10, which);
    // Next time it is the next place; after the last one comes the first
    Store32(kPhysicsBlocks + kNextEntry, Remainder(Load32(kPhysicsBlocks + kNextEntry) + 1, kEntries));
    return CacheData(which);
})

// Looks for something in a cache, and makes a place for it when it isn't there.
//   In:  r3 kind and r4 key: what it is about; r5 where to put the address of its place
//   Out: r3 = 1 when it was there, 0 when the place is new
// (name unconfirmed)
H3_REPLACE_INT(821042E0, hashed_cache_find_or_insert, {
    const uint32_t kind = ctx.r3.u32, key = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Go through its list
    for (uint32_t which = SignedShort(kPhysicsBlocks + CacheList(kind, key) * 2); which != kNone; which = SignedShort(CacheEntry(which) + 8))
        if (Load32(CacheEntry(which)) == key && SignedShort(CacheEntry(which) + 4) == kind)
        {
            Store32(out, CacheData(which));
            return 1;
        }
    Store32(out, Call(ctx, base, hashed_cache_insert, kind, key));
    return 0;
})

// Puts a block of memory into the list of those in use, between two others.
//   In:  r3 memory {+52 the last block, +56 the first, +63 whether there are notes for finding mistakes}; r4 block; r5 its bytes; r8 the one
//          before it, or 0; r9 the one after it, or 0
//   Out: r3 = the 16 bytes about it (see offset_list_unlink)
// (name unconfirmed)
H3_REPLACE_INT(822861E8, offset_list_insert, {
    const uint32_t memory = ctx.r3.u32, block = ctx.r4.u32, bytes = ctx.r5.u32, previous = ctx.r8.u32, next = ctx.r9.u32;
    constexpr uint32_t kHead = 0x68656164, kNoteBytes = 16;  // the letters "head"
    GuestFrame frame(ctx, base, 64);
    const bool hasNote = Load8(memory + 63) != 0;
    const uint32_t entry = hasNote ? block + kNoteBytes : block;
    if (hasNote && block != 0)
    {
        // For finding mistakes: "head" and the time before it
        Store32(block + 4, 0);
        Store32(block + 8, 0);
        Store32(block, kHead);
        Store32(block + 12, Call(ctx, base, system_milliseconds));
    }
    // Its size, and its neighbors as distances from the start of the memory
    Store32(entry, bytes);
    Store32(entry + 8, previous != 0 ? previous - memory : 0);
    Store32(entry + 12, next != 0 ? next - memory : 0);
    // The neighbors point to it. Without one, it is the last or the first
    Store32(next != 0 ? next + 8 : memory + 52, entry - memory);
    Store32(previous != 0 ? previous + 12 : memory + 56, entry - memory);
    return entry;
})
