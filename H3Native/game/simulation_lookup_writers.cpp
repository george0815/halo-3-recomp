// All about one part of the level at once, and going through the places where an effect plays.
//
// These versions keep what they want to change in "stores", and it is written at the end. The original functions call
// others that are ported already; here their code is written out.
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
    constexpr uint32_t kBspSet = 116;     // TLS 116: a table index
    constexpr uint32_t kChain = 236;      // TLS 236: 64-byte elements (u16 +2 flags, +8 next)

    constexpr uint32_t kStructureGlobals = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kReferenceGlobals = 0x8274B898;  // +8 leads to what is known about the loaded file
    constexpr uint32_t kLoadedBsps = 0x828A1ECC;  // which parts of the level are loaded: a bit for each

    // A longer list can't be right: then the original function handles it
    constexpr uint32_t kMaxChainSteps = 0x10000;

    // A structure instance's tag address (index x 108 into the globals'
    // +24 array, its +12 tag index through the tag table).
    uint32_t StructureTag(const StoreOverlay& memory, uint32_t index)
    {
        // The level's file has the list of its parts (108 bytes each)
        uint32_t instance = memory.Load32(memory.Load32(kStructureGlobals) + 24) + index * 108;
        uint32_t tagIndex = memory.Load32(instance + 12);
        return memory.Load32(memory.Load32(kTagTable) + ((tagIndex << 3) & 0x0007FFF8) + 4);
    }

    // Some data is loaded only when it is needed. A table says where it is now; there is one for each thread
    uint32_t ResolveReference(const PPCContext& ctx, const StoreOverlay& memory, uint32_t reference)
    {
        // Some data is loaded only when it is needed. A table says where it is now; there is one for each thread
        uint32_t key = memory.Load32(reference);
        uint32_t base = memory.Load32(kReferenceGlobals + 8) + 0x2AD00;
        if (base != 0)
            base += 800;
        uint32_t rows = memory.Load32(base + 84);
        uint32_t row = memory.Load32(((objects::TlsSlot(ctx, kBspSet) << 2) & 0xFFFFFFFC) + rows);
        return memory.Load32(memory.Load32(row + 12) + ((key << 2) & 0x0003FFFC));
    }

    // A tag block's value: +20 (count) set -> ResolveReference(+12), else the word +4.
    uint32_t BlockValue(const PPCContext& ctx, const StoreOverlay& memory, uint32_t block)
    {
        // Either loaded when needed, or always there
        if (memory.Load32(block + 20) != 0)
            return ResolveReference(ctx, memory, block + 12);
        return memory.Load32(block + 4);
    }
}

// Gives all about one part of the level (BSP): its definition, its shape for bumping into, and its map of ways.
//   In:  r3 part of the level; r4 where to put it {+0 number, +4 definition, +8 and +12 shape, +16 map of ways}
//   Out: r3 = address of the map of ways, or 0
// (name unconfirmed)
H3_REPLACE_STORES(82122D90, structure_summary_get, {
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32;
    // What the original function leaves on the stack
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    StoreOverlay memory(stores);
    // The part of the level (108 bytes each) names the definition that has everything about it
    uint32_t instance = memory.Load32(memory.Load32(kStructureGlobals) + 24) + uint32_t(ctx.r3.u64 * 108);
    memory.Store32(out + 0, index);
    uint32_t tagIndex = memory.Load32(instance + 12);
    uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((tagIndex << 3) & 0x0007FFF8) + 4);
    memory.Store32(out + 4, tag);
    // From the definition's first list, take the first element, and from there the second number
    uint32_t first = BlockValue(ctx, memory, tag + 880);
    uint32_t again = memory.Load32(out + 4);
    memory.Store32(out + 8, first);
    uint32_t second = BlockValue(ctx, memory, again + 880);
    memory.Store32(out + 12, memory.Load32(second + 4));
    int32_t bsp = int16_t(index);
    uint32_t result = 0;
    // Is this part loaded, and does it have a map of ways?
    if (uint32_t(bsp) <= 15 && ((1u << bsp) & memory.Load32(kLoadedBsps)) != 0)
    {
        uint32_t bspTag = StructureTag(memory, uint32_t(bsp));
        if (int32_t(memory.Load32(bspTag + 240)) > 0)
            result = memory.Load32(bspTag + 244);
    }
    memory.Store32(out + 16, result);
    return result;
})

// Goes on to the next place where an effect plays. For what a player holds there are two sets: one as they see it
// themselves, and one as the others see it.
//   In:  r4 where the handle of the next one is; r5 1 only the player's own view, 3 all, else only the others'
//   Out: r3 = address (64 bytes), or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(8223AF38, chain_cursor_next, {
    uint32_t cursor = ctx.r4.u32;
    int32_t mode = int16_t(ctx.r5.u32);
    // What the original function leaves on the stack
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    StoreOverlay memory(stores);
    uint32_t elements = memory.Load32(objects::TlsSlot(ctx, kChain) + kDataOffset);
    // The elements have 64 bytes each
    auto element = [&](uint32_t handle) { return ((handle << 6) & 0x003FFFC0) + elements; };
    uint32_t handle = memory.Load32(cursor);
    // Go along the chain, until there is nothing left
    for (uint32_t step = 0;; step++)
    {
        if (handle == 0xFFFFFFFF)
            break;
        if (step >= kMaxChainSteps)
            return std::nullopt;
        uint32_t at = element(handle);
        // 0x8000: for the player's own view. Is it one of those wanted?
        uint16_t flags = memory.Load16(at + 2);
        bool flag = flags != 0xFFFF && (flags & 0x8000) != 0;
        bool want = mode == 1 ? true : mode == 3 ? flag : false;
        if (flag == want)
            break;
        handle = memory.Load32(at + 8);
    }
    memory.Store32(cursor, handle);
    if (handle == 0xFFFFFFFF)
        return 0;
    uint32_t at = element(handle);
    // Note the one after it
    memory.Store32(cursor, memory.Load32(at + 8));
    return at;
})
