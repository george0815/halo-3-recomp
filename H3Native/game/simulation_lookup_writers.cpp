// Simulation-range lookups that write their results (docs/ROADMAP.md 6.4;
// addresses 8212-8223): a structure's summary (its tag, two resolved
// references and the loaded bsp's pathfinding data) and a flagged chain
// iterator, decompiled as H3_REPLACE_STORES (replace.h). Their pure leaf
// callees are inlined: 82088C60 (a reference resolved through the TLS
// 116 table), 8209E680 (structure_bsp_get_pathfinding_data, an
// H3_REPLACE_INT native) and 8223AEB0 (the chain walk). Frames (LR, r31,
// back chain) are recorded. No float. Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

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

    // lis -32131 (0x827D0000) - 248 = 0x827CFF08 (structure globals: +24
    // 108-byte instances, the tag index at +12), - 244 = 0x827CFF0C (the
    // tag table: 8-byte entries, address at +4). lis -32139 (0x82750000) -
    // 18280 = 0x8274B898 (+8: a base, + 0x2AD00 + 800 its reference
    // table). lis -32118 (0x828A0000) + 7884 = 0x828A1ECC (the loaded bsp
    // mask).
    constexpr uint32_t kStructureGlobals = 0x827CFF08;
    constexpr uint32_t kTagTable = 0x827CFF0C;
    constexpr uint32_t kReferenceGlobals = 0x8274B898;
    constexpr uint32_t kLoadedBsps = 0x828A1ECC;

    // A chain walk longer than this is stale state: declined.
    constexpr uint32_t kMaxChainSteps = 0x10000;

    // A structure instance's tag address (index x 108 into the globals'
    // +24 array, its +12 tag index through the tag table).
    uint32_t StructureTag(const StoreOverlay& memory, uint32_t index)
    {
        uint32_t instance = memory.Load32(memory.Load32(kStructureGlobals) + 24) + index * 108;
        uint32_t tagIndex = memory.Load32(instance + 12);
        return memory.Load32(memory.Load32(kTagTable) + ((tagIndex << 3) & 0x0007FFF8) + 4);
    }

    // 82088C60: the word *reference picks (low 16 bits x 4) in the TLS
    // 116 row of the table at (base + 0x2AD00, + 800 unless that is 0)
    // +84 -> +12.
    uint32_t ResolveReference(const PPCContext& ctx, const StoreOverlay& memory, uint32_t reference)
    {
        uint32_t key = memory.Load32(reference);
        uint32_t base = memory.Load32(kReferenceGlobals + 8) + 0x2AD00;
        if (base != 0)
            base += 800;
        uint32_t rows = memory.Load32(base + 84);
        uint32_t row = memory.Load32(((objects::TlsSlot(ctx, kBspSet) << 2) & 0xFFFFFFFC) + rows);
        return memory.Load32(memory.Load32(row + 12) + ((key << 2) & 0x0003FFFC));
    }

    // A tag block's value: +20 (count) set -> ResolveReference(+12), else
    // the word +4.
    uint32_t BlockValue(const PPCContext& ctx, const StoreOverlay& memory, uint32_t block)
    {
        if (memory.Load32(block + 20) != 0)
            return ResolveReference(ctx, memory, block + 12);
        return memory.Load32(block + 4);
    }
}

// structure_summary_get(r3 index, r4 out) -> the pathfinding data
// (8209E680, inlined: 0 unless the s16 index is at most 15 unsigned, its
// bit is in the loaded mask 0x828A1ECC and the tag's s32 +240 > 0, then
// its +244). out +0 = index, +4 = the structure's tag, +8 = BlockValue
// (tag + 880), +12 = BlockValue(the tag re-read from out +4, + 880)'s +4,
// +16 = the result. LR and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(82122D90, structure_summary_get, {
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    StoreOverlay memory(stores);
    uint32_t instance = memory.Load32(memory.Load32(kStructureGlobals) + 24) + uint32_t(ctx.r3.u64 * 108);
    memory.Store32(out + 0, index);
    uint32_t tagIndex = memory.Load32(instance + 12);
    uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((tagIndex << 3) & 0x0007FFF8) + 4);
    memory.Store32(out + 4, tag);
    uint32_t first = BlockValue(ctx, memory, tag + 880);
    uint32_t again = memory.Load32(out + 4);
    memory.Store32(out + 8, first);
    uint32_t second = BlockValue(ctx, memory, again + 880);
    memory.Store32(out + 12, memory.Load32(second + 4));
    int32_t bsp = int16_t(index);
    uint32_t result = 0;
    if (uint32_t(bsp) <= 15 && ((1u << bsp) & memory.Load32(kLoadedBsps)) != 0)
    {
        uint32_t bspTag = StructureTag(memory, uint32_t(bsp));
        if (int32_t(memory.Load32(bspTag + 240)) > 0)
            result = memory.Load32(bspTag + 244);
    }
    memory.Store32(out + 16, result);
    return result;
})

// chain_cursor_next(r4 cursor, r5 mode) -> the element or 0: from the
// handle *cursor, 8223AEB0 (inlined) walks TLS 236 elements (64 bytes)
// through +8 until NONE or one whose flag (u16 +2 not NONE with bit
// 0x8000) equals the mode's want (s16 mode 1: set, 3: the flag itself,
// else clear). *cursor = that handle; NONE -> 0; else *cursor = its +8,
// r3 = the element. LR, r31 at -16 and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8223AF38, chain_cursor_next, {
    uint32_t cursor = ctx.r4.u32;
    int32_t mode = int16_t(ctx.r5.u32);
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    StoreOverlay memory(stores);
    uint32_t elements = memory.Load32(objects::TlsSlot(ctx, kChain) + kDataOffset);
    auto element = [&](uint32_t handle) { return ((handle << 6) & 0x003FFFC0) + elements; };
    uint32_t handle = memory.Load32(cursor);
    for (uint32_t step = 0;; step++)
    {
        if (handle == 0xFFFFFFFF)
            break;
        if (step >= kMaxChainSteps)
            return std::nullopt;
        uint32_t at = element(handle);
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
    memory.Store32(cursor, memory.Load32(at + 8));
    return at;
})
