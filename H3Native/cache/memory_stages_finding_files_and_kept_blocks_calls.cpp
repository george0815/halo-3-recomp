// Functions for memory and files: taking memory from the console, forgetting a level, finding files in folders, sorting the list of kept
// blocks, packing data, the list of files on their way, games found in the local network, and what happens after a crash.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
PPC_EXTERN_FUNC(sub_82084310);  // tasks_wait_for_all
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82141EA0, crash_write_report);
H3_GAME_FUNCTION(8219A6C0, text_append);
PPC_EXTERN_FUNC(sub_821A19D0);  // kept_memory_clear
H3_GAME_FUNCTION(821ACC40, crash_note_first);
H3_GAME_FUNCTION(821AE838, path_add_part);
H3_GAME_FUNCTION(821AE8C8, path_remove_last_part);
H3_GAME_FUNCTION(821AECC0, file_reference_set_name);
H3_GAME_FUNCTION(821B5750, kept_blocks_order_three_by_place);
H3_GAME_FUNCTION(821B5EF8, kept_blocks_heap_push_up_by_file);
H3_GAME_FUNCTION(821B6060, thread_crashed);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(82589D30, XPhysicalProtect);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258EE38, game_towlower);  // towlower
H3_GAME_FUNCTION(8259EE60, FindFirstFileA);
H3_GAME_FUNCTION(8259EEF0, FindNextFileA);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using h3::native::Choose;

    // Places in the game's memory
    constexpr uint32_t kDriveEnd = 0x82000AE4;  // the text ":\": a path with it has the name of a drive
    constexpr uint32_t kThisFolder = 0x82000AF0;  // the text "."
    constexpr uint32_t kDrive = 0x82021340;  // the text "d:\"
    constexpr uint32_t kFolderAbove = 0x8203BAFC;  // the text ".."
    constexpr uint32_t kCompareTransfers = 0x823BC708;  // the address of the function that compares two entries
    constexpr uint32_t kMemoryUsers = 0x827DAF18;  // who wants to know when the free memory changes, or 0
    constexpr uint32_t kMemoryStageNow = 0x827DAF1C;  // which of the memory stages counts now
    // the stages, 20 bytes each: {+0 where the free memory begins, +4 where it ends, +8 how often nothing was wanted, +12 how many
    // pieces, +16 how many of them from the end}
    constexpr uint32_t kMemoryStages = 0x827DAF2C;
    constexpr uint32_t kIsSearchingHere = 0x8280A39C;  // 1 while this console looks in the local network
    constexpr uint32_t kIsNew = 0x8280A39D;  // 1 when something has changed
    constexpr uint32_t kSearchRoom = 0x8280A3B0;  // how many games fit
    // where they are, 5,120 bytes each: {(byte) 1 if it is used, +4 when it was heard last, +8 (byte) 1 if that time counts, .., +48
    // (byte) 1 if it has changed, .., +56 what is known about the game, 5,064 bytes}
    constexpr uint32_t kSearchGames = 0x8280A3B4;
    constexpr uint32_t kClockIsHeld = 0x828C447C;  // 1 while the clock stands still
    constexpr uint32_t kHeldTime = 0x828C4480;  // the time then

    // An entry of the list of kept blocks has 24 bytes: {the file and which part of it (16 bytes), +16 its place in memory, +20 more}
    constexpr uint32_t kBlock = 24;

    uint32_t PlaceOf(uint32_t block) { return Load32(block + 16); }

    void SwapBlocks(uint32_t one, uint32_t other)
    {
        for (uint32_t word = 0; word < kBlock; word += 4)
        {
            const uint32_t kept = Load32(one + word);
            Store32(one + word, Load32(other + word));
            Store32(other + word, kept);
        }
    }

    // Begins the description of a file with a path; the file's own name is still missing
    void BeginFound(PPCContext& ctx, uint8_t* base, uint32_t search, uint32_t found)
    {
        const uint32_t location = Load16(search + 6);
        Call(ctx, base, memory_fill, found, 0u, 272u);
        Store16(found + 6, location);
        Store32(found + 264, kNone);
        Store32(found, 0x66696C6F);  // the letters "filo", by which the game knows such a description
        Call(ctx, base, path_add_part, found + 8, 0u, search + 8);
    }

    // Whether one value comes before another in the tree of zlib: it occurs less often, or as often and is not above more others
    bool IsRarer(uint32_t tree, uint32_t depths, uint32_t one, uint32_t other)
    {
        const uint32_t often = Load16(tree + one * 4);
        const uint32_t otherOften = Load16(tree + other * 4);
        return often < otherOften || (often == otherOften && Load8(depths + one) <= Load8(depths + other));
    }

    // Whether two texts of 16 letters at most are the same; big and small letters are
    bool AreSameTexts(PPCContext& ctx, uint8_t* base, uint32_t one, uint32_t other)
    {
        for (uint32_t i = 0; i < 16; i++)
        {
            const uint32_t letter = Call(ctx, base, game_towlower, Signed8(Load8(one + i)) & 0xFFFF) & 0xFFFF;
            const uint32_t otherLetter = Call(ctx, base, game_towlower, Signed8(Load8(other + i)) & 0xFFFF) & 0xFFFF;
            if (letter != otherLetter)
                return false;
            if (letter == 0)
                break;
        }
        return true;
    }
}

// Parts the list of kept blocks in two: those with a smaller place in memory than a certain one, those with the same place in the
// middle, and those with a larger one. This is a step of sorting (the C++ library's sort).
//   In:  r3 middle: gets the first of the ones in the middle, and the first one behind them
//        r4 first: the first entry
//        r5 end: behind the last one
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(821B48F0, kept_blocks_part_by_place, {
    const uint32_t middle = ctx.r3.u32, first = ctx.r4.u32, end = ctx.r5.u32;
    GuestFrame frame(ctx, base, 304);
    const uint32_t last = end - kBlock;
    const uint32_t half = first + uint32_t(int32_t(end - first) / 24 / 2) * kBlock;
    // Choose the place to compare with: the middle one of three, or in a long list of nine. It is at the half of the list then
    const int32_t steps = int32_t(last - first) / 24;
    if (steps > 40)
    {
        const uint32_t eighth = uint32_t((steps + 1) / 8) * kBlock;
        Call(ctx, base, kept_blocks_order_three_by_place, first, first + eighth, first + eighth * 2);
        Call(ctx, base, kept_blocks_order_three_by_place, half - eighth, half, half + eighth);
        Call(ctx, base, kept_blocks_order_three_by_place, last - eighth * 2, last - eighth, last);
        Call(ctx, base, kept_blocks_order_three_by_place, first + eighth, half, last - eighth);
    }
    else
        Call(ctx, base, kept_blocks_order_three_by_place, first, half, last);
    // Neighbors with the same place belong to the middle from the beginning
    uint32_t same = half;
    uint32_t sameEnd = half + kBlock;
    while (first < same && PlaceOf(same) == PlaceOf(same - kBlock))
        same -= kBlock;
    while (sameEnd < end && PlaceOf(same) == PlaceOf(sameEnd))
        sameEnd += kBlock;
    // Between them and "right", and between "left" and them, all entries are on the correct side already
    uint32_t right = sameEnd;
    uint32_t left = same;
    while (true)
    {
        // Go to the right until one is too small
        for (; right < end && PlaceOf(right) >= PlaceOf(same); right += kBlock)
        {
            if (PlaceOf(right) == PlaceOf(same))
            {
                SwapBlocks(sameEnd, right);
                sameEnd += kBlock;
            }
        }
        // Go to the left until one is too large
        for (; first < left && PlaceOf(left - kBlock) <= PlaceOf(same); left -= kBlock)
        {
            if (PlaceOf(left - kBlock) == PlaceOf(same))
            {
                same -= kBlock;
                SwapBlocks(same, left - kBlock);
            }
        }
        if (left == first && right == end)
            break;
        if (left == first)
        {
            // Only the right side is left over: the whole middle moves on by one to make room on the left
            if (sameEnd != right)
                SwapBlocks(same, sameEnd);
            sameEnd += kBlock;
            SwapBlocks(same, right);
            same += kBlock;
            right += kBlock;
        }
        else if (right == end)
        {
            // The same for the left side
            left -= kBlock;
            same -= kBlock;
            if (left != same)
                SwapBlocks(left, same);
            sameEnd -= kBlock;
            SwapBlocks(same, sameEnd);
        }
        else
        {
            left -= kBlock;
            SwapBlocks(right, left);
            right += kBlock;
        }
    }
    Store32(middle, same);
    Store32(middle + 4, sameEnd);
    return middle;
})

// Puts an entry into a heap of kept blocks (a list in which each entry stands above two others that lie before it in memory): the free
// place moves down to the end, and then the entry moves up from there to where it belongs.
//   In:  r3 list: the first entry
//        r4 top: the free place
//        r5 count: how many entries
//        r9 compare: (byte) not used; the comparison is built in
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(821B58C8, kept_blocks_heap_put_by_place, {
    const uint32_t list = ctx.r3.u32, top = ctx.r4.u32, count = ctx.r5.u32, compare = ctx.r9.u32;
    // The entry comes in r6 to r8; the original keeps it in the part of the stack that belongs to the caller
    const uint32_t entry = ctx.r1.u32 + 48;
    Store64(entry, ctx.r6.u64);
    Store64(entry + 8, ctx.r7.u64);
    Store64(entry + 16, ctx.r8.u64);
    Store8(entry + 31, compare);
    // Of the two below the free place, the one that lies further back moves up
    uint32_t hole = top;
    uint32_t below = top * 2 + 2;
    while (int32_t(below) < int32_t(count))
    {
        if (PlaceOf(list + below * kBlock) < PlaceOf(list + (below - 1) * kBlock))
            below--;
        Copy(list + hole * kBlock, list + below * kBlock, kBlock);
        hole = below;
        below = below * 2 + 2;
    }
    // At the end there can be only one
    if (below == count)
    {
        Copy(list + hole * kBlock, list + (count - 1) * kBlock, kBlock);
        hole = count - 1;
    }
    // Now the entry moves up
    while (int32_t(top) < int32_t(hole))
    {
        const uint32_t above = uint32_t(int32_t(hole - 1) / 2);
        if (PlaceOf(list + above * kBlock) >= PlaceOf(entry))
            break;
        Copy(list + hole * kBlock, list + above * kBlock, kBlock);
        hole = above;
    }
    Copy(list + hole * kBlock, entry, kBlock);
    return list;
})

// The same as the one by place, but the entries are in the order of their files: the first 16 bytes are compared.
//   In:  r3 list: the first entry
//        r4 top: the free place
//        r5 count: how many entries
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(821B5C60, kept_blocks_heap_put_by_file, {
    const uint32_t list = ctx.r3.u32, top = ctx.r4.u32, count = ctx.r5.u32;
    // The entry itself comes in r6 to r8
    const uint64_t entry1 = ctx.r6.u64;
    const uint64_t entry2 = ctx.r7.u64;
    const uint64_t entry3 = ctx.r8.u64;
    GuestFrame frame(ctx, base, 48);
    uint32_t hole = top;
    uint32_t below = top * 2 + 2;
    // Move the free place down to the end: the larger one of the two below it comes up each time
    while (int32_t(below) < int32_t(count))
    {
        const uint32_t last = list + below * kBlock;
        if (int32_t(CompareBytes(last, last - kBlock, 16)) < 0)
            below--;
        Copy(list + hole * kBlock, list + below * kBlock, kBlock);
        hole = below;
        below = below * 2 + 2;
    }
    // The last place has only one below it. Then put the entry in, from there upward
    if (below == count)
    {
        Copy(list + hole * kBlock, list + (count - 1) * kBlock, kBlock);
        hole = count - 1;
    }
    Call(ctx, base, kept_blocks_heap_push_up_by_file, list, hole, top, h3::native::Whole{ entry1 }, h3::native::Whole{ entry2 },
        h3::native::Whole{ entry3 });
    return list;
})

// Takes a piece of the memory that the console has given to the game. Such a piece stays until the present stage ends (for example until
// the level is left), so nothing has to be kept about it.
//   In:  r5 size: how many bytes; a piece always has whole pages of 65,536 bytes
//        r6 flags: bit 2: take it from the end of the free memory instead of the beginning
//   Out: r3 = its address, or 0 if there isn't enough
// (name unconfirmed)
H3_REPLACE_INT(821AC948, physical_memory_take_piece, {
    const uint32_t size = ctx.r5.u32, flags = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t stage = kMemoryStages + Load32(kMemoryStageNow) * 20;
    const uint32_t wholeSize = (size + 0xFFFF) & 0xFFFF0000;
    const bool isFromEnd = (flags & 4) != 0;
    uint32_t memory = 0;
    if (wholeSize == 0)
    {
        // Nothing is wanted. The answer is only a number that nobody has got before
        memory = Load32(stage + 8);
        Store32(stage + 8, memory + 1);
        if (memory == 0)
            return 0;
    }
    else
    {
        const uint32_t begin = Load32(stage);
        const uint32_t end = Load32(stage + 4);
        if (isFromEnd)
        {
            memory = end - wholeSize;
            if (memory < begin)
                return 0;
            Store32(stage + 4, memory);
        }
        else
        {
            memory = begin;
            if (begin + wholeSize > end)
                return 0;
            Store32(stage, begin + wholeSize);
        }
        if (memory == 0)
            return 0;
        // The game uses this memory through the addresses from 0xA0000000 on
        memory |= 0xA0000000;
        // In the stages 3 to 5, somebody wants to know how much is free: {where, how much} before and now
        const uint32_t user = Load32(kMemoryUsers);
        if (Load32(kMemoryStageNow) - 3 <= 2 && user != 0)
        {
            const uint32_t oldBegin = begin | 0xA0000000;
            const uint32_t newBegin = Load32(stage) | 0xA0000000;
            const uint64_t before = uint64_t(oldBegin) << 32 | ((end | 0xA0000000) - oldBegin);
            const uint64_t now = uint64_t(newBegin) << 32 | ((Load32(stage + 4) | 0xA0000000) - newBegin);
            CallMethod(ctx, base, user, 4, h3::native::Whole{ before }, h3::native::Whole{ now });
        }
        // It can be read and written
        Call(ctx, base, XPhysicalProtect, memory, wholeSize, 4u);
    }
    Store32(stage + 12, Load32(stage + 12) + 1);
    if (isFromEnd)
        Store32(stage + 16, Load32(stage + 16) + 1);
    return memory;
})

// Finds the next file of a search. The search can go into the folders that it finds, and into those inside of them.
//   In:  r3 search: the search {bits: 1 go into folders, 2 find folders, 4 find files as well; +4 (2 bytes) how deep it is; +6 (2 bytes)
//          the location; +8 the path; +264 what the names must look like; .., +520 the console's search for each depth; +584 what was
//          found last: {bits of the file, .., +20 when it was written, .., +44 its name}}
//        r4 found: gets the description of the file
//        r5 writtenAt: gets when it was written (8 bytes), if this isn't 0
//   Out: r3 = 1 if something was found
// (name unconfirmed)
H3_REPLACE_INT(821AE500, file_search_next, {
    const uint32_t search = ctx.r3.u32, found = ctx.r4.u32, writtenAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 384);
    const uint32_t path = search + 8;
    const uint32_t facts = search + 584;
    const uint32_t name = search + 628;
    uint32_t depth = Load16(search + 4);
    Store8(frame.Address(0), 0);
    Call(ctx, base, memory_fill, frame.Address(1), 0u, 255u);
    while (int16_t(depth) >= 0)
    {
        const uint32_t consoleSearchAt = search + 520 + Signed16(depth) * 4;
        const uint32_t consoleSearch = Load32(consoleSearchAt);
        bool isFound = false;
        if (consoleSearch != 0 && consoleSearch != kNone)
        {
            // This folder has been begun already: go on
            isFound = Call(ctx, base, FindNextFileA, consoleSearch, facts) != 0;
            if (!isFound)
            {
                Call(ctx, base, CloseHandle);
                Store32(consoleSearchAt, kNone);
            }
        }
        else
        {
            // Begin with this folder: {drive, path, what to look for}
            Store8(frame.Address(0), 0);
            if (Call(ctx, base, csstrstr, path, kDriveEnd) <= path)
            {
                Call(ctx, base, csstrncpy, frame.Address(0), kDrive, 256u);
                Store8(frame.Address(255), 0);
            }
            Call(ctx, base, text_append, frame.Address(0), path, 256u);
            Call(ctx, base, path_add_part, frame.Address(0), 0u, search + 264);
            const uint32_t newSearch = Call(ctx, base, FindFirstFileA, frame.Address(0), facts);
            Store32(consoleSearchAt, newSearch);
            isFound = newSearch != 0 && newSearch != kNone;
        }
        // Nothing more in here: back to the folder above
        if (!isFound)
        {
            Call(ctx, base, path_remove_last_part, path);
            depth = Signed16(depth - 1);
            continue;
        }
        // What was found? The search says whether it wants files, folders or both
        const uint32_t wanted = Load32(search);
        if ((Load32(facts) & 0x10) == 0)
        {
            // A file
            if ((wanted & 4) == 0 && (wanted & 2) != 0)
                continue;
            BeginFound(ctx, base, search, found);
            Call(ctx, base, file_reference_set_name, found, name);
        }
        else
        {
            // A folder, but not the two that every folder has: itself and the one above
            if (CompareTexts(name, kThisFolder) == 0 || CompareTexts(name, kFolderAbove) == 0)
                continue;
            const bool goesIn = (wanted & 1) != 0;
            if (goesIn)
            {
                Call(ctx, base, path_add_part, path, 0u, name);
                depth = Signed16(depth + 1);
            }
            if ((Load32(search) & 6) == 0)
                continue;
            BeginFound(ctx, base, search, found);
            if (!goesIn)
                Call(ctx, base, path_add_part, found + 8, 0u, name);
        }
        if (writtenAt != 0)
            Copy(writtenAt, facts + 20, 8);
        Store16(search + 4, depth);
        return 1;
    }
    Store16(search + 4, depth);
    return 0;
})

// (zlib: pqdownheap) Puts a value in its place in a heap, a list in which each value stands above two others that occur at least as
// often: it moves down as long as one below it occurs less often.
//   In:  r3 state: the state of packing {.., +2900 the heap, .., +5192 how many values it has, .., +5200 how many levels are below each}
//        r4 tree: for each value: how often it occurs (2 bytes), and 2 more bytes
//        r5 place: its place, counted from 1
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(82399868, deflate_heap_move_down, {
    const uint32_t state = ctx.r3.u32, tree = ctx.r4.u32, place = ctx.r5.u32;
    const uint32_t heap = state + 2900;
    const uint32_t depths = state + 5200;
    const uint32_t moving = Load32(heap + place * 4);
    uint32_t hole = place;
    // The two below a place have twice its number, and one more
    for (uint32_t below = place << 1; int32_t(below) <= int32_t(Load32(state + 5192)); below = hole << 1)
    {
        // Of the two below, take the one that occurs less often
        if (int32_t(below) < int32_t(Load32(state + 5192))
            && IsRarer(tree, depths, Load32(heap + below * 4 + 4), Load32(heap + below * 4)))
            below++;
        const uint32_t value = Load32(heap + below * 4);
        if (IsRarer(tree, depths, moving, value))
            break;
        Store32(heap + hole * 4, value);
        hole = below;
    }
    Store32(heap + hole * 4, moving);
    return state;
})

// Takes a new list of files that are on their way to or from the internet. For those that were in the old list already, it is kept how
// far they are.
//   In:  r3 transfers: the old list, 16 entries of 320 bytes: {the file's name (16 letters), .., +300 a state, .., +316 how far it is},
//          .., +5120 how many
//        r4 the new entries
//        r5 newCount: how many
//        r6 hasChanged: gets (byte) 1 if other files are in it now, if this isn't 0
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823BB3A0, file_transfers_take_new_list, {
    const uint32_t transfers = ctx.r3.u32, newEntries = ctx.r4.u32, newCount = ctx.r5.u32, hasChanged = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5232);
    // Keep a copy of the old list, and take the new one
    const uint32_t oldCount = Load32(transfers + 5120);
    const uint32_t oldEntries = frame.Address(0);
    Call(ctx, base, memory_copy, oldEntries, transfers, oldCount * 320);
    Call(ctx, base, memory_copy, transfers, newEntries, newCount * 320);
    Store32(transfers + 5120, newCount);
    // Look for each one in the old list
    uint32_t known = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(transfers + 5120)); i++)
    {
        const uint32_t entry = transfers + i * 320;
        for (uint32_t k = 0; int32_t(k) < int32_t(oldCount); k++)
        {
            const uint32_t oldEntry = oldEntries + k * 320;
            if (!AreSameTexts(ctx, base, entry, oldEntry))
                continue;
            const uint32_t state = Load32(oldEntry + 300);
            StoreFloat(entry + 316, Real(oldEntry + 316));
            Store32(entry + 300, state);
            known++;
            break;
        }
    }
    // Different if one is new, or if an old one is missing
    if (hasChanged != 0)
        Store8(hasChanged, known != newCount || known != oldCount ? 1 : 0);
    return Call(ctx, base, crt_sort, transfers, Load32(transfers + 5120), 320u, kCompareTransfers);
})

// Keeps what another console in the local network has said about its game. If the list is full, a game that is further away has to go.
//   In:  r3 handler: not used
//        r4 the message: {.., +16 what it says about the game, .., +48 a number, .., +116 (2 bytes) how far away it is, ..,
//          +126 the address of the console}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82402988, local_games_note, {
    const uint32_t handler = ctx.r3.u32, message = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // Nobody wants to know it
    if (Load8(kIsSearchingHere) == 0 || int32_t(Load32(kSearchRoom)) <= 0)
        return handler;
    // Is this console in the list? If not, find a free place and a game that could go
    uint32_t known = kNone;
    uint32_t lessUseful = kNone;
    uint32_t unused = kNone;
    uint32_t answer = handler;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kSearchRoom)); i++)
    {
        const uint32_t game = Load32(kSearchGames) + i * 5120;
        if (Load8(game) == 0)
        {
            if (unused == kNone)
                unused = i;
            continue;
        }
        answer = Call(ctx, base, network_addresses_are_same_console, game + 166, message + 126);
        if (True(answer))
        {
            known = i;
            break;
        }
        const uint32_t distance = SignedShort(message + 116);
        if (distance != 0 && Load32(message + 48) == 0 && int32_t(distance) < Short(game + 156))
            lessUseful = i;
    }
    const uint32_t place = known != kNone ? known : unused != kNone ? unused : lessUseful;
    if (place == kNone)
        return answer;
    const uint32_t game = Load32(kSearchGames) + place * 5120;
    if (known == kNone)
        Call(ctx, base, memory_fill, game, 0u, 5120u);
    // Does it say anything new?
    if (CompareBytes(game + 56, message + 16, 5064) != 0)
    {
        Call(ctx, base, memory_copy, game + 56, message + 16, 5064u);
        Store8(game + 48, 1);
        Store8(kIsNew, 1);
    }
    Store8(game, 1);
    // Heard now
    const uint32_t now = Load8(kClockIsHeld) == 0 ? Call(ctx, base, system_milliseconds) : Load32(kHeldTime);
    Store32(game + 4, now);
    Store8(game + 8, 1);
    return now;
})

// What the system calls when the first thread of the game has crashed (the condition of the "except" in program_main): it keeps why, and
// writes a report.
//   In:  r3 error: what the system says about the crash {what happened, ..}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82198490, program_main_crashed, {
    const uint32_t error = ctx.r3.u32;
    // Such a piece of a function gets the end of the function's part of the stack in r12
    const uint32_t mainFrame = ctx.r12.u32 - 112;
    GuestFrame frame(ctx, base, 16);
    Store32(mainFrame + 80, error);
    Store32(mainFrame + 84, Load32(Load32(error)));
    Call(ctx, base, crash_note_first, error);
    return Call(ctx, base, crash_write_report);
})

// What the system calls when one of the game's other threads has crashed (the condition of the "except" in thread_run).
//   In:  r3 error: what the system says about the crash
//   Out: r3 = doesn't come back
// (name unconfirmed)
H3_REPLACE_INT(821B6234, thread_run_crashed, {
    const uint32_t error = ctx.r3.u32;
    // Such a piece of a function gets the end of the function's part of the stack in r12. The number of the thread is there
    const uint32_t runFrame = ctx.r12.u32 - 112;
    GuestFrame frame(ctx, base, 16);
    return Call(ctx, base, thread_crashed, error, Load32(runFrame + 132));
})

// The end of crash_file_write_parts, which also runs when something goes wrong in there (its "finally"): it gives back what knows about
// the system.
//   Out: r3 = what that function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A74AC, crash_file_release_system, {
    // Such a piece of a function shares the registers with it: r29 is what writes the file
    const uint32_t writer = ctx.r29.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t system = Load32(writer + 12);
    return CallMethod(ctx, base, system, 12);
})
