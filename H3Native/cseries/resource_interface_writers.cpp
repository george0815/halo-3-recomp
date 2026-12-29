// The part of the engine that keeps track of resources (textures, sounds, geometry) that are loaded and thrown out again,
// and two small memory allocators.
//
// Memory is divided into pages. A page can be free, loading, loaded, or in use; sets of bits, one bit for each page, allow
// to find all pages in a state quickly.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>
#include <initializer_list>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    constexpr uint32_t kHeapVtable = 0x82041698;  // the class of a C++ object: a list of its functions

    constexpr uint32_t kEntryBytes = 64, kItemBytes = 24, kPageBytes = 20;

    // The entry of a resource {+20 place in the file, +24 size, ..} in the cache file to which it belongs. That file's data goes to "file"
    uint32_t ResourceEntry(uint32_t resource, uint32_t index, uint32_t& file)
    {
        // The resource says which of the cache files it is in (+8). A list has 8 bytes for each file, and its address in the second word
        const uint32_t files = Load32(Load32(resource + 4) + 12);
        file = Load32(files + Signed16(Load32(resource + 8)) * 8 + 4);
        return Load32(file + 92) + (index & 0xFFFF) * kEntryBytes;
    }

    // Gives two numbers that lie next to each other. Both are read before one is written, because the places can overlap
    void CopyPair(uint32_t to, uint32_t from)
    {
        const uint32_t first = Load32(from), second = Load32(from + 4);
        Store32(to, first);
        Store32(to + 4, second);
    }

    // Turns on or off one bit in a set of bits: 32 in each word
    void ChangeBit(uint32_t bits, uint32_t which, bool isOn)
    {
        const uint32_t word = bits + which / 32 * 4, bit = 1u << (which % 32);
        Store32(word, isOn ? Load32(word) | bit : Load32(word) & ~bit);
    }
}

// Gives where a resource is: in the file, or in memory.
//   In:  r3 where to put {place or address, size}; r4 resource {+4 the cache files, +8 which one it is in, +16 its items}; r5 which entry; r6
//          1 for the one in memory
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82086410, resource_entry_get_location, {
    const uint32_t out = ctx.r3.u32, resource = ctx.r4.u32, index = ctx.r5.u32, wantsMemory = ctx.r6.u32;
    if (True(wantsMemory))
    {
        CopyPair(out, Load32(resource + 16) + (index & 0xFFFF) * kItemBytes + 8);
        return out;
    }
    // In the file: where its block of resources begins (+328), and how far in it is. The answer goes over the stack
    uint32_t file;
    const uint32_t entry = ResourceEntry(resource, index, file), answer = ctx.r1.u32 - 16;
    Store32(answer + 4, Load32(entry + 24));
    Store32(answer, Load32(file + 328) + Load32(entry + 20));
    CopyPair(out, answer);
    return out;
})

// Gives where a resource is in memory, if it is loaded.
//   In:  r3 where to put {address, size}; r4 resource manager {+8 table of the resources, +68 table of the pages}; r5 handle
//   Out: r3 as it came; both are 0 when it isn't loaded
// (name unconfirmed)
H3_REPLACE_INT(820865A0, resource_handle_get_location, {
    const uint32_t out = ctx.r3.u32, manager = ctx.r4.u32, handle = ctx.r5.u32;
    constexpr uint32_t kResourceBytes = 8, kIsLoaded = 0x20;
    // The answer goes over the stack
    const uint32_t resource = Element(Load32(manager + 8), handle, kResourceBytes), answer = ctx.r1.u32 - 16;
    if ((Load8(resource + 2) & kIsLoaded) != 0)
    {
        // Its page knows both (+12)
        const uint32_t page = Element(Load32(Load32(Load32(manager + 68))), Load32(resource + 4), kPageBytes);
        CopyPair(answer, page + 12);
    }
    else
        FillWords(answer, 0, 2);
    CopyPair(out, answer);
    return out;
})

// Gives two numbers of a resource's entry (+40 and +44): a place and a size.
//   In:  r3 where to put them; r4 resource; r5 which entry
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82086740, resource_entry_get_pair_40, {
    const uint32_t out = ctx.r3.u32, resource = ctx.r4.u32, index = ctx.r5.u32;
    uint32_t file;
    CopyPair(out, ResourceEntry(resource, index, file) + 40);
    return out;
})

// Gives two numbers of a resource's entry (+52 and +56).
//   In:  r3 where to put them; r4 resource; r5 which entry
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82086B08, resource_entry_get_pair_52, {
    const uint32_t out = ctx.r3.u32, resource = ctx.r4.u32, index = ctx.r5.u32;
    uint32_t file;
    CopyPair(out, ResourceEntry(resource, index, file) + 52);
    return out;
})

// Gives one number of a resource's entry (+36).
//   In:  r3 where to put it; r4 resource; r5 which entry
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820879A0, resource_entry_get_word_36, {
    const uint32_t out = ctx.r3.u32, resource = ctx.r4.u32, index = ctx.r5.u32;
    uint32_t file;
    Store32(out, Load32(ResourceEntry(resource, index, file) + 36));
    return out;
})

// Gives the first or the last two numbers of a resource's item.
//   In:  r3 where to put them; r4 resource {+16 its items, 24 bytes each}; r5 which item; r6 1 for the last two
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82086AC8, resource_item_get_pair, {
    const uint32_t out = ctx.r3.u32, resource = ctx.r4.u32, index = ctx.r5.u32, wantsLast = ctx.r6.u32;
    // The last two are 16 bytes further on
    const uint32_t item = Load32(resource + 16) + (index & 0xFFFF) * kItemBytes;
    CopyPair(out, True(wantsLast) ? item + 16 : item);
    return out;
})

// Marks a page as in use, so that it isn't thrown out. A page can be locked by several users.
//   In:  r3 address of the manager {+0 table of the pages, +28 the loaded ones, +36 those in use, one bit each}; r4 which page {+3 state, +4
//          how many users}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82086370, resource_page_lock, {
    const uint32_t managerAt = ctx.r3.u32, which = ctx.r4.u32;
    constexpr uint32_t kIsLoaded = 3, kIsInUse = 4;
    const uint32_t manager = Load32(managerAt), index = which & 0xFFFF;
    const uint32_t users = Element(Load32(manager), index, kPageBytes) + 4;
    // One user more
    Store16(users, Load16(users) + 1);
    const uint32_t state = Element(Load32(manager), index, kPageBytes) + 3, before = Load8(state);
    Store8(state, kIsInUse);
    // It has to be in both sets of bits: those of the pages in use, and of the loaded ones
    if (before < kIsInUse)
        ChangeBit(Load32(manager + 36), index, true);
    if (before < kIsLoaded)
        ChangeBit(Load32(manager + 28), index, true);
    return managerAt;
})

// Changes the state of a page, and its bit in the set of pages in use.
//   In:  r3 reference {+0 page number, +12 its owner {+20 the pages in use, one bit each}, +16 the page {+3 state}}; r4 new state (4 is in
//          use)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82087B90, resource_page_set_state, {
    const uint32_t reference = ctx.r3.u32;
    constexpr int32_t kIsInUse = 4;
    const uint32_t page = Load32(reference + 16);
    const int32_t state = ctx.r4.s32, before = Load8(page + 3);
    Store8(page + 3, uint32_t(state));
    // The manager to which the page belongs
    const uint32_t owner = Load32(Load32(reference + 12)), index = Load32(reference) & 0xFFFF;
    // Has it come to that state from a lower one, or left it for a lower one?
    if (state > before && state == kIsInUse)
        ChangeBit(Load32(owner + 20), index, true);
    else if (state < before && before == kIsInUse)
        ChangeBit(Load32(owner + 20), index, false);
    return reference;
})

// Clears a record of 24 bytes.
//   In:  r3 record; the others aren't used
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82086CA0, header_24_clear_varargs, {
    const uint32_t record = ctx.r3.u32;
    // A C function with "..." puts all its other arguments (r4 to r10) on its caller's stack first; so do we
    const uint64_t others[] = {ctx.r4.u64, ctx.r5.u64, ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
    for (uint32_t i = 0; i < 7; i++)
        Store64(ctx.r1.u32 + 24 + i * 8, others[i]);
    FillWords(record, 0, 6);
    return record;
})

// Takes the next piece of a block of memory. Such pieces aren't given back one by one: the whole block is dropped at once.
//   In:  r3 allocator {+4 start, +12 how much is used}; r4 how many bytes; r5 what the address has to be a multiple of (as a power of 2)
//   Out: r3 = address
// (name unconfirmed)
H3_REPLACE_INT(82086CE8, linear_allocator_allocate, {
    const uint32_t allocator = ctx.r3.u32, bytes = ctx.r4.u32, alignment = ctx.r5.u32;
    // Skip some bytes so that the address can be divided by the alignment. For 4 (which means 16) the mask is 15: four bits that have to be 0
    const uint32_t start = Load32(allocator + 4), used = Load32(allocator + 12), mask = ShiftBit(alignment) - 1;
    const uint32_t address = (start + used + mask) & ~mask;
    Store32(allocator + 12, address - start + bytes);
    return address;
})

// Sets up an empty heap (memory that is given out in pieces) inside a buffer.
//   In:  r4 buffer {+38992 where to put the address of the heap}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82141CE8, inflate_unpacker_construct, {
    const uint32_t owner = ctx.r3.u32, buffer = ctx.r4.u32;
    constexpr uint32_t kHeapAt = 38992;
    // The next address that can be divided by 8. (0 only comes out for a buffer at 0)
    const uint32_t heap = (buffer + 7) & ~7u;
    if (heap != 0)
    {
        // A C++ object begins with the address of the list of its functions
        Store32(heap, kHeapVtable);
        for (uint32_t offset : {4u, 8u, 12u, 16u, 6192u, 6196u, 6200u, 6204u, 38984u})
            Store32(heap + offset, 0);
    }
    Store32(buffer + kHeapAt, heap);
    return owner;
})
