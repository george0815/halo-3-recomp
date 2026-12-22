// The part of the engine that keeps track of resources (textures, sounds, geometry) that are loaded and thrown out again,
// and two small memory allocators.
//
// Memory is divided into pages. A page can be free, loading, loaded, or in use; sets of bits, one bit for each page, allow
// to find all pages in a state quickly.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements

    constexpr uint32_t kHeapVtable = 0x82041698;  // the class of a C++ object: a list of its functions

    // Finds the entry of a resource; the functions below all need it. Gives the entry's address, and in "owner" the
    // cache file that it is in
    uint32_t ResourceEntry(uint32_t resource, uint32_t index, uint32_t& owner)
    {
        // The resource says which of the cache files it is in (8 bytes for each)
        uint32_t table = objects::Load32(objects::Load32(resource + 4) + 12);
        uint32_t slot = (uint32_t(int32_t(objects::LoadS16(resource + 10))) << 3) & 0xFFFFFFF8;
        owner = objects::Load32(slot + table + 4);
        // The entries have 64 bytes each: << 6 multiplies by 64, and the mask keeps the lower 16 bits of the index
        return objects::Load32(owner + 92) + ((index << 6) & 0x003FFFC0);
    }

    // Gives two values of an entry, the second one first, like the original
    std::optional<uint32_t> CopyEntryPair(const PPCContext& ctx, GuestStores& stores, uint32_t first, uint32_t second)
    {
        uint32_t owner;
        uint32_t entry = ResourceEntry(ctx.r4.u32, ctx.r5.u32, owner);
        uint32_t high = objects::Load32(entry + second);
        uint32_t low = objects::Load32(entry + first);
        stores.Store32(ctx.r3.u32 + 4, high);
        stores.Store32(ctx.r3.u32 + 0, low);
        return ctx.r3.u32;
    }

    // Sets (or clears) bit (index & 31) of word (index >> 5, arithmetic) in the bitmap at bits, as the original's
    // srawi / slw / or (andc) do.
    uint32_t BitmapWord(uint32_t bits, uint32_t index) { return bits + ((uint32_t(int32_t(index) >> 5) << 2) & 0xFFFFFFFC); }
    // Whether the word at word overlaps the size bytes at address.
    bool WordCovers(uint32_t word, uint32_t address, uint32_t size)
    {
        return uint64_t(word) < uint64_t(address) + size && uint64_t(address) < uint64_t(word) + 4;
    }
    void BitmapEdit(StoreOverlay& memory, uint32_t bits, uint32_t index, bool set)
    {
        // >> 5 picks the word (32 bits in each), & 31 the bit
        uint32_t word = BitmapWord(bits, index);
        uint32_t bit = 1u << (index & 31);
        uint32_t value = memory.Load32(word);
        memory.Store32(word, set ? (value | bit) : (value & ~bit));
    }
}

// Gives where a resource is: in the file, or in memory.
//   In:  r3 where to put {address or place, size}; r4 resource; r5 which entry; r6 1 for the place in memory
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82086410, resource_entry_get_location, {
    uint32_t out = ctx.r3.u32, resource = ctx.r4.u32, index = ctx.r5.u32 & 0xFFFF;
    StoreOverlay memory(stores);
    uint32_t owner;
    uint32_t entry = ResourceEntry(resource, index, owner);
    // (index * 3) << 3 is index * 24, the size of an item
    if ((ctx.r6.u32 & 0xFF) != 0)
    {
        uint32_t item = ((index * 3) << 3) + memory.Load32(resource + 16) + 8;
        // The item's first two words are the answer
        uint32_t first = memory.Load32(item + 0);
        uint32_t second = memory.Load32(item + 4);
        memory.Store32(out + 0, first);
        memory.Store32(out + 4, second);
        return out;
    }
    // Without that flag: the place in the file
    uint32_t base = memory.Load32(owner + 328);
    uint32_t offset = memory.Load32(entry + 20);
    uint32_t size = memory.Load32(entry + 24);
    // In the file: the start of the block, and how far in it is. The original builds the answer on the stack first
    uint32_t red = ctx.r1.u32 - 16;
    memory.Store32(red + 4, size);
    memory.Store32(red + 0, base + offset);
    uint32_t first = memory.Load32(red + 0);
    uint32_t second = memory.Load32(red + 4);
    memory.Store32(out + 0, first);
    memory.Store32(out + 4, second);
    return out;
})

// Gives where a resource is in memory, if it is loaded.
//   In:  r3 where to put {address, size}; r4 resource manager; r5 handle
//   Out: r3 as it came; both are 0 when it isn't loaded
// (name unconfirmed)
H3_REPLACE_STORES(820865A0, resource_handle_get_location, {
    uint32_t out = ctx.r3.u32, resource = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t element = memory.Load32(memory.Load32(resource + 8) + kDataOffset) + ((ctx.r5.u32 << 3) & 0x7FFF8);
    uint32_t red = ctx.r1.u32 - 16;
    // Flag 0x20: it is loaded. (index * 5) << 2 is index * 20
    if ((memory.Load8(element + 2) & 0x20) != 0)
    {
        uint32_t index = memory.Load32(element + 4) & 0xFFFF;
        uint32_t data = memory.Load32(memory.Load32(memory.Load32(memory.Load32(resource + 68) + 0) + 0) + kDataOffset);
        uint32_t item = data + ((index * 5) << 2) + 12;
        uint64_t value = uint64_t(memory.Load32(item)) << 32 | memory.Load32(item + 4);
        // The original builds the answer on the stack first
        stores.Store64(red, value);
        // The overlay doesn't know stores of 64 bits: store two words
        uint32_t first = uint32_t(value >> 32), second = uint32_t(value);
        stores.Store32(out + 0, first);
        stores.Store32(out + 4, second);
        return out;
    }
    memory.Store32(red + 0, 0);
    memory.Store32(red + 4, 0);
    memory.Store32(out + 0, 0);
    memory.Store32(out + 4, 0);
    return out;
})

// Gives two numbers of a resource's entry (+40 and +44): a place and a size.
//   In:  r3 where to put them; r4 resource; r5 which entry
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82086740, resource_entry_get_pair_40, {
    return CopyEntryPair(ctx, stores, 40, 44);
})

// The same for +52 and +56.
//   In:  r3 where to put them; r4 resource; r5 which entry
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82086B08, resource_entry_get_pair_52, {
    return CopyEntryPair(ctx, stores, 52, 56);
})

// Gives one number of a resource's entry (+36).
//   In:  r3 where to put it; r4 resource; r5 which entry
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820879A0, resource_entry_get_word_36, {
    uint32_t owner;
    uint32_t entry = ResourceEntry(ctx.r4.u32, ctx.r5.u32, owner);
    stores.Store32(ctx.r3.u32, objects::Load32(entry + 36));
    return ctx.r3.u32;
})

// Gives the first or the last two numbers of a resource's item (24 bytes).
//   In:  r3 where to put them; r4 resource; r5 which item; r6 1 for the last two
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82086AC8, resource_item_get_pair, {
    // Where the item is: number * 24
    uint32_t item = (((ctx.r5.u32 & 0xFFFF) * 3) << 3) + objects::Load32(ctx.r4.u32 + 16);
    // The last two are 16 bytes further on
    if ((ctx.r6.u32 & 0xFF) != 0)
        item += 16;
    // Read both before storing: the places could be the same
    uint32_t first = objects::Load32(item + 0);
    uint32_t second = objects::Load32(item + 4);
    stores.Store32(ctx.r3.u32 + 0, first);
    stores.Store32(ctx.r3.u32 + 4, second);
    return ctx.r3.u32;
})

// Marks a page as in use, so that it isn't thrown out. A page can be locked by several users.
//   In:  r3 address of the manager; r4 which page (20 bytes each) {+3 state, +4 how many users}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82086370, resource_page_lock, {
    StoreOverlay memory(stores);
    uint32_t manager = memory.Load32(ctx.r3.u32);
    uint32_t index = ctx.r4.u32 & 0xFFFF;
    uint32_t offset = (index * 5) << 2;
    uint32_t page = memory.Load32(memory.Load32(manager) + kDataOffset) + offset;
    // One user more
    memory.Store16(page + 4, uint16_t(memory.Load16(page + 4) + 1));
    page = memory.Load32(memory.Load32(manager) + kDataOffset) + offset;
    // State 4 is "in use"
    int32_t state = memory.Load8(page + 3);
    memory.Store8(page + 3, 4);
    if (state >= 4)
        return ctx.r3.u32;
    uint32_t first = memory.Load32(manager + 36);
    // If the set of bits covers the page itself (which only happens with old data), let the original function handle
    // it
    if (WordCovers(BitmapWord(first, index), page + 3, 3))
        return std::nullopt;  // a null / stale page under the bitmap (GuestStores::Match pairs same-size stores only)
    // Turn on the page's bit in the set of pages in use...
    BitmapEdit(memory, first, index, true);
    if (state >= 3)
        return ctx.r3.u32;
    uint32_t second = memory.Load32(manager + 28);
    if (WordCovers(BitmapWord(second, index), page + 3, 3))
        return std::nullopt;
    // ... and in that of loaded pages, if it wasn't in there
    BitmapEdit(memory, second, index, true);
    return ctx.r3.u32;
})

// Changes the state of a page, and its bit in the set of pages in use (state 4).
//   In:  r3 reference {+0 page number, +12 owner, +16 the page}; r4 new state
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82087B90, resource_page_set_state, {
    uint32_t reference = ctx.r3.u32;
    int32_t state = int32_t(ctx.r4.u32);
    StoreOverlay memory(stores);
    uint32_t page = memory.Load32(reference + 16);
    int32_t old = memory.Load8(page + 3);
    memory.Store8(page + 3, uint8_t(state));
    uint32_t owner = memory.Load32(memory.Load32(reference + 12));
    uint32_t index = memory.Load32(reference + 0) & 0xFFFF;
    // Has it come to state 4, or left it?
    bool set = state > old && state == 4, clear = state < old && old == 4;
    if (set || clear)
    {
        uint32_t bitmap = memory.Load32(owner + 20);
        if (WordCovers(BitmapWord(bitmap, index), page + 3, 1))
            return std::nullopt;  // a null / stale page under the bitmap (GuestStores::Match pairs same-size stores only)
        BitmapEdit(memory, bitmap, index, set);
    }
    return reference;
})

// Clears a record of 24 bytes.
//   In:  r3 record; the others aren't used
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82086CA0, header_24_clear_varargs, {
    // A C function with "..." puts all its arguments on the stack first; so do we
    const uint64_t saved[7] = {ctx.r4.u64, ctx.r5.u64, ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
    for (uint32_t i = 0; i < 7; i++)
        stores.Store64(ctx.r1.u32 + 24 + 8 * i, saved[i]);
    for (uint32_t i = 0; i < 6; i++)
        stores.Store32(ctx.r3.u32 + 4 * i, 0);
    return ctx.r3.u32;
})

// Takes the next piece of a block of memory. Such pieces aren't given back one by one: the whole block is dropped
// at once.
//   In:  r3 allocator {+4 start, +12 how much is used}; r4 size; r5 what the address has to be a multiple of (as a
//        power of 2)
//   Out: r3 = the piece's address
// (name unconfirmed)
H3_REPLACE_STORES(82086CE8, linear_allocator_allocate, {
    uint32_t allocator = ctx.r3.u32;
    uint64_t used = objects::Load32(allocator + 12);
    uint64_t base = objects::Load32(allocator + 4);
    // For 4 (which is 16) the mask is 15: four bits that have to be 0
    uint64_t mask = uint64_t(objects::ShiftBit(ctx.r5.u32)) - 1;  // 64-bit: 0 - 1 is all ones
    uint64_t top = base + used;
    // Round up to the next multiple
    uint64_t aligned = ((mask + top) & ~mask) - top;
    uint64_t offset = aligned + used;
    stores.Store32(allocator + 12, uint32_t(offset + ctx.r4.u64));
    return uint32_t(base + offset);
})

// Sets up an empty heap (memory that is given out in pieces) inside a buffer.
//   In:  r4 buffer
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82141CE8, heap_header_initialize, {
    uint32_t buffer = ctx.r4.u32;
    // Round up to a multiple of 8
    uint32_t header = (buffer + 7) & 0xFFFFFFF8;
    if (header == 0)
    {
        stores.Store32(buffer + 38992, 0);
        return ctx.r3.u32;
    }
    // A C++ object begins with the address of its table of functions
    stores.Store32(header + 0, kHeapVtable);
    for (uint32_t offset : {4u, 8u, 12u, 16u, 6192u, 6196u, 6200u, 6204u, 38984u})
        stores.Store32(header + offset, 0);
    stores.Store32(buffer + 38992, header);
    return ctx.r3.u32;
})
