// Resource-interface and allocator writers (docs/ROADMAP.md 6.2, cseries;
// addresses 82086-82141): six getters reached through a vtable (no static
// callers) that copy one or two words of a resource entry to an out
// pointer, a page's lock with its two state bitmaps, a page state byte
// with its bitmap bit, a varargs header cleared, an aligned bump
// allocation and an aligned heap header's initialization, decompiled as
// H3_REPLACE_STORES (replace.h). No float, no calls; every original is
// frameless. Red-zone and caller parameter-area stores are recorded.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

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

    // lis -32252 (0x82040000) + 5784 = 0x82041698 (a vtable: its first word
    // is 0x822AF740).
    constexpr uint32_t kHeapVtable = 0x82041698;

    // The resource entry the getters below share: r4 +4 -> +12 (8-byte
    // entries, s16 r4 +8 picks one, the entry at its +4) -> +92 + 64 x
    // (r5 & 0xFFFF) (`rlwinm r10,r5,6,10,25` = (r5 << 6) & 0x003FFFC0).
    // Returns the entry's owner (the +4 word) in owner.
    uint32_t ResourceEntry(uint32_t resource, uint32_t index, uint32_t& owner)
    {
        uint32_t table = objects::Load32(objects::Load32(resource + 4) + 12);
        uint32_t slot = (uint32_t(int32_t(objects::LoadS16(resource + 10))) << 3) & 0xFFFFFFF8;
        owner = objects::Load32(slot + table + 4);
        return objects::Load32(owner + 92) + ((index << 6) & 0x003FFFC0);
    }

    // The pair getters: out +4 = entry +second, then out +0 = entry +first
    // (82086740 / 82086B08 store in that order).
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

    // Sets (or clears) bit (index & 31) of word (index >> 5, arithmetic) in
    // the bitmap at bits, as the original's srawi / slw / or (andc) do.
    uint32_t BitmapWord(uint32_t bits, uint32_t index) { return bits + ((uint32_t(int32_t(index) >> 5) << 2) & 0xFFFFFFFC); }
    // Whether the word at word overlaps the size bytes at address.
    bool WordCovers(uint32_t word, uint32_t address, uint32_t size)
    {
        return uint64_t(word) < uint64_t(address) + size && uint64_t(address) < uint64_t(word) + 4;
    }
    void BitmapEdit(StoreOverlay& memory, uint32_t bits, uint32_t index, bool set)
    {
        uint32_t word = BitmapWord(bits, index);
        uint32_t bit = 1u << (index & 31);
        uint32_t value = memory.Load32(word);
        memory.Store32(word, set ? (value | bit) : (value & ~bit));
    }
}

// resource_entry_get_location(r3 out, r4 resource, r5 index, r6 byte
// whole) -> r3 as it came: whole set -> out = the 8 bytes at (r4 +16) +
// 24 x (index & 0xFFFF) + 8; else (the entry, see ResourceEntry) the pair
// (owner +328 + entry +20, entry +24) through the red zone (-16 / -12,
// stored -12 first, recorded) to out +0 / +4 (name unconfirmed).
H3_REPLACE_STORES(82086410, resource_entry_get_location, {
    uint32_t out = ctx.r3.u32, resource = ctx.r4.u32, index = ctx.r5.u32 & 0xFFFF;
    StoreOverlay memory(stores);
    uint32_t owner;
    uint32_t entry = ResourceEntry(resource, index, owner);
    if ((ctx.r6.u32 & 0xFF) != 0)
    {
        uint32_t item = ((index * 3) << 3) + memory.Load32(resource + 16) + 8;
        uint32_t first = memory.Load32(item + 0);
        uint32_t second = memory.Load32(item + 4);
        memory.Store32(out + 0, first);
        memory.Store32(out + 4, second);
        return out;
    }
    uint32_t base = memory.Load32(owner + 328);
    uint32_t offset = memory.Load32(entry + 20);
    uint32_t size = memory.Load32(entry + 24);
    uint32_t red = ctx.r1.u32 - 16;
    memory.Store32(red + 4, size);
    memory.Store32(red + 0, base + offset);
    uint32_t first = memory.Load32(red + 0);
    uint32_t second = memory.Load32(red + 4);
    memory.Store32(out + 0, first);
    memory.Store32(out + 4, second);
    return out;
})

// resource_handle_get_location(r3 out, r4 resource, r5 handle) -> r3 as
// it came: element = (r4 +8) data (+68) + ((r5 << 3) & 0x7FFF8); byte +2
// bit 0x20 -> the 8 bytes at +12 of the 20-byte element (low half of +4)
// in (r4 +68 -> +0 -> +0) data; else 0, 0; either way through the red
// zone -16 (std / two stw, recorded) to out +0 / +4 (name unconfirmed).
H3_REPLACE_STORES(820865A0, resource_handle_get_location, {
    uint32_t out = ctx.r3.u32, resource = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t element = memory.Load32(memory.Load32(resource + 8) + kDataOffset) + ((ctx.r5.u32 << 3) & 0x7FFF8);
    uint32_t red = ctx.r1.u32 - 16;
    if ((memory.Load8(element + 2) & 0x20) != 0)
    {
        uint32_t index = memory.Load32(element + 4) & 0xFFFF;
        uint32_t data = memory.Load32(memory.Load32(memory.Load32(memory.Load32(resource + 68) + 0) + 0) + kDataOffset);
        uint32_t item = data + ((index * 5) << 2) + 12;
        uint64_t value = uint64_t(memory.Load32(item)) << 32 | memory.Load32(item + 4);
        stores.Store64(red, value);
        // The overlay doesn't see a Store64: record the pair it reads back.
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

// resource_entry_get_pair_40(r3 out, r4 resource, r5 index) -> r3 as it
// came: out +4 = entry +44, out +0 = entry +40 (name unconfirmed).
H3_REPLACE_STORES(82086740, resource_entry_get_pair_40, {
    return CopyEntryPair(ctx, stores, 40, 44);
})

// resource_entry_get_pair_52(r3 out, r4 resource, r5 index) -> r3 as it
// came: out +4 = entry +56, out +0 = entry +52 (name unconfirmed).
H3_REPLACE_STORES(82086B08, resource_entry_get_pair_52, {
    return CopyEntryPair(ctx, stores, 52, 56);
})

// resource_entry_get_word_36(r3 out, r4 resource, r5 index) -> r3 as it
// came: out +0 = entry +36 (name unconfirmed).
H3_REPLACE_STORES(820879A0, resource_entry_get_word_36, {
    uint32_t owner;
    uint32_t entry = ResourceEntry(ctx.r4.u32, ctx.r5.u32, owner);
    stores.Store32(ctx.r3.u32, objects::Load32(entry + 36));
    return ctx.r3.u32;
})

// resource_item_get_pair(r3 out, r4 resource, r5 index, r6 byte second)
// -> r3 as it came: item = (r4 +16) + 24 x (index & 0xFFFF), + 16 when
// second is set; out +0 / +4 = its two words (name unconfirmed).
H3_REPLACE_STORES(82086AC8, resource_item_get_pair, {
    uint32_t item = (((ctx.r5.u32 & 0xFFFF) * 3) << 3) + objects::Load32(ctx.r4.u32 + 16);
    if ((ctx.r6.u32 & 0xFF) != 0)
        item += 16;
    uint32_t first = objects::Load32(item + 0);
    uint32_t second = objects::Load32(item + 4);
    stores.Store32(ctx.r3.u32 + 0, first);
    stores.Store32(ctx.r3.u32 + 4, second);
    return ctx.r3.u32;
})

// resource_page_lock(r3 manager, r4 index) -> r3 as it came: page =
// ((*manager) +0) data (+68) + 20 x (index & 0xFFFF): u16 +4 + 1, byte +3
// = 4 (old state read first; data pointer reread after the u16 store).
// Old state < 4 (signed) -> bit index in the bitmap at (*manager) +36;
// < 3 -> also in the one at +28. A bitmap word covering the page's
// stored bytes declines (name unconfirmed).
H3_REPLACE_STORES(82086370, resource_page_lock, {
    StoreOverlay memory(stores);
    uint32_t manager = memory.Load32(ctx.r3.u32);
    uint32_t index = ctx.r4.u32 & 0xFFFF;
    uint32_t offset = (index * 5) << 2;
    uint32_t page = memory.Load32(memory.Load32(manager) + kDataOffset) + offset;
    memory.Store16(page + 4, uint16_t(memory.Load16(page + 4) + 1));
    page = memory.Load32(memory.Load32(manager) + kDataOffset) + offset;
    int32_t state = memory.Load8(page + 3);
    memory.Store8(page + 3, 4);
    if (state >= 4)
        return ctx.r3.u32;
    uint32_t first = memory.Load32(manager + 36);
    if (WordCovers(BitmapWord(first, index), page + 3, 3))
        return std::nullopt;  // a null / stale page under the bitmap (GuestStores::Match pairs same-size stores only)
    BitmapEdit(memory, first, index, true);
    if (state >= 3)
        return ctx.r3.u32;
    uint32_t second = memory.Load32(manager + 28);
    if (WordCovers(BitmapWord(second, index), page + 3, 3))
        return std::nullopt;
    BitmapEdit(memory, second, index, true);
    return ctx.r3.u32;
})

// resource_page_set_state(r3 page reference, r4 state) -> r3 as it came:
// byte (+16) +3 = state (old value read first). state > old (signed
// compare of the whole word) and state == 4 -> bit (+0 & 0xFFFF) set in
// the bitmap at ((+12) +0) +20; state < old and old == 4 -> that bit
// cleared; else nothing more. A bitmap word covering the page's byte (a
// null page) declines (name unconfirmed).
H3_REPLACE_STORES(82087B90, resource_page_set_state, {
    uint32_t reference = ctx.r3.u32;
    int32_t state = int32_t(ctx.r4.u32);
    StoreOverlay memory(stores);
    uint32_t page = memory.Load32(reference + 16);
    int32_t old = memory.Load8(page + 3);
    memory.Store8(page + 3, uint8_t(state));
    uint32_t owner = memory.Load32(memory.Load32(reference + 12));
    uint32_t index = memory.Load32(reference + 0) & 0xFFFF;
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

// header_24_clear_varargs(r3 header, ...) -> r3 as it came: std r4..r10
// to the caller's parameter area +24..+72 (recorded), then six zero
// words at +0..+20 (name unconfirmed).
H3_REPLACE_STORES(82086CA0, header_24_clear_varargs, {
    const uint64_t saved[7] = {ctx.r4.u64, ctx.r5.u64, ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
    for (uint32_t i = 0; i < 7; i++)
        stores.Store64(ctx.r1.u32 + 24 + 8 * i, saved[i]);
    for (uint32_t i = 0; i < 6; i++)
        stores.Store32(ctx.r3.u32 + 4 * i, 0);
    return ctx.r3.u32;
})

// linear_allocator_allocate(r3 allocator, r4 size, r5 alignment shift)
// -> the aligned address: mask = slw(1, r5) - 1 (shift bit 0x20 -> 0, so
// mask = all ones and the result is 0, as the 64-bit original computes);
// at = (+4 + +12 + mask) & ~mask; +12 = at - +4 + size (name
// unconfirmed).
H3_REPLACE_STORES(82086CE8, linear_allocator_allocate, {
    uint32_t allocator = ctx.r3.u32;
    uint64_t used = objects::Load32(allocator + 12);
    uint64_t base = objects::Load32(allocator + 4);
    uint64_t mask = uint64_t(objects::ShiftBit(ctx.r5.u32)) - 1;  // 64-bit: 0 - 1 is all ones
    uint64_t top = base + used;
    uint64_t aligned = ((mask + top) & ~mask) - top;
    uint64_t offset = aligned + used;
    stores.Store32(allocator + 12, uint32_t(offset + ctx.r4.u64));
    return uint32_t(base + offset);
})

// heap_header_initialize(r3, r4 buffer) -> r3 as it came: header =
// (buffer + 7) & ~7; 0 -> buffer +38992 = 0. Else header +0 = 0x82041698
// (vtable), +4..+16 = 0, +6192..+6204 = 0, +38984 = 0, buffer +38992 =
// header (name unconfirmed).
H3_REPLACE_STORES(82141CE8, heap_header_initialize, {
    uint32_t buffer = ctx.r4.u32;
    uint32_t header = (buffer + 7) & 0xFFFFFFF8;
    if (header == 0)
    {
        stores.Store32(buffer + 38992, 0);
        return ctx.r3.u32;
    }
    stores.Store32(header + 0, kHeapVtable);
    for (uint32_t offset : {4u, 8u, 12u, 16u, 6192u, 6196u, 6200u, 6204u, 38984u})
        stores.Store32(header + offset, 0);
    stores.Store32(buffer + 38992, header);
    return ctx.r3.u32;
})
