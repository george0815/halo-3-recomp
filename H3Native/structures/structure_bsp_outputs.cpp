// Structure BSP queries that answer through caller-provided outputs (an
// instance's geometry entry, the marked clusters of the loaded BSPs, a
// portal's connected BSP), decompiled as H3_REPLACE_STORES (docs/
// ROADMAP.md 6.3 milestone A; replace.h for the mechanism). The scenario
// and its BSPs are read in guest memory the way the originals read them.
// Names are guesses ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82088C60);  // tag resource lookup (recompiled pure leaf)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;

    // lis -32131 = 0x827D0000 - 248: the global scenario; - 2552 + 68: a
    // per-thread table (256 bytes per TLS 116 index, 12 per bsp).
    constexpr uint32_t kGlobalScenario = 0x827CFF08;
    constexpr uint32_t kBspGeometryTable = 0x827CF64C;
    // lis -32118 = 0x828A0000 + 7884: the loaded bsp mask.
    constexpr uint32_t kLoadedBspMask = 0x828A1ECC;
    // lis -32252 = 0x82040000 - 21816: the default instance (no index).
    constexpr uint32_t kDefaultInstance = 0x8203AAC8;

    // The scenario's +24 bsp block (108 bytes, +12 'sbsp' datum).
    uint32_t BspTag(uint32_t bsp)
    {
        uint32_t scenario = objects::Load32(kGlobalScenario);
        return objects::RawTagAddress(objects::Load32(objects::Load32(scenario + 24) + bsp * 108 + 12));
    }

    // sub_8209E680: a loaded bsp's (0-15) +240 block address when the
    // block isn't empty, else 0.
    uint32_t LoadedBspBlock(uint32_t bsp)
    {
        int32_t index = int16_t(uint16_t(bsp));
        if (uint32_t(index) > 15 || (objects::Load32(kLoadedBspMask) & (1u << index)) == 0)
            return 0;
        uint32_t tag = BspTag(uint32_t(index));
        if (int32_t(objects::Load32(tag + 240)) <= 0)
            return 0;
        return objects::Load32(tag + 244);
    }

    bool Overlap(uint32_t a, uint32_t aBytes, uint32_t b, uint32_t bBytes) { return a < b + bBytes && b < a + aBytes; }
}

// structure_bsp_get_instance_geometry(r3 bsp, r4 instance or NONE, r5 out
// or null) -> for NONE the bsp's loaded resources (+0x374 / resource
// +0x37C, as structure_bsp_get_resources) with out = 0x8203AAC8; else out
// = the bsp's +436 instance (120 bytes) and the result its s16 +52
// definition's entry (184 bytes) + 20 in the per-thread table (name
// unconfirmed).
H3_REPLACE_STORES(8222CC80, structure_bsp_get_instance_geometry, {
    uint32_t bsp = ctx.r3.u32, instance = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t tag = BspTag(bsp);
    if (out != 0 && run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    if (instance == objects::kNone)
    {
        if (out != 0)
            stores.Store32(out, kDefaultInstance);
        if (objects::Load32(tag + 900) != 0)
            return objects::Load32(h3::native::Call(ctx, base, sub_82088C60, tag + 892) + 4);
        return objects::Load32(objects::Load32(tag + 884) + 4);
    }
    uint32_t element = objects::Load32(tag + 436) + instance * 120;
    uint32_t thread = objects::Load32(objects::Load32(ctx.r13.u32) + 116);
    uint32_t row = objects::Load32((thread << 8) + bsp * 12 + kBspGeometryTable);
    uint32_t entry = row + uint32_t(int32_t(objects::LoadS16(element + 52)) * 184);
    if (out != 0)
        stores.Store32(out, element);
    return entry + 20;
})

// structure_bsps_collect_marked_clusters(r3 bit rows (8 words per bsp),
// r5 out byte pairs (256 at most), r6 out count) -> the pairs stored: for
// each loaded bsp and each of its clusters (sbsp +180) whose bit is set,
// (bsp, cluster) while there is room; out count = every set bit (name
// unconfirmed).
H3_REPLACE_STORES(822299D0, structure_bsps_collect_marked_clusters, {
    uint32_t rows = ctx.r3.u32, pairs = ctx.r5.u32, countOut = ctx.r6.u32;
    if (Overlap(pairs, 512, rows, 1024) || Overlap(countOut, 4, rows, 1024) || Overlap(countOut, 4, pairs, 512))
        return std::nullopt;
    if (run == Run::Check)
    {
        if (countOut >= 0x10000)
            stores.Watch(countOut, 4);
        if (pairs >= 0x10000)
            stores.Watch(pairs, 512);
    }
    stores.Store32(countOut, 0);
    uint32_t mask = objects::Load32(kLoadedBspMask);
    uint32_t stored = 0, total = 0;
    for (uint32_t bsp = 0; bsp < 32; bsp++)
    {
        if (((mask >> bsp) & 1) == 0)
            continue;
        int32_t clusters = int32_t(objects::Load32(BspTag(bsp) + 180));
        for (int32_t c = 0; c < clusters; c++)
        {
            uint32_t word = objects::Load32(rows + (uint32_t(c >> 5) + bsp * 8) * 4);
            if ((word & (1u << (c & 31))) == 0)
                continue;
            if (stored < 256)
            {
                stores.Store8(pairs + stored * 2, uint8_t(bsp));
                stores.Store8(pairs + stored * 2 + 1, uint8_t(c));
                stored++;
            }
            total++;
        }
    }
    if (total != 0)
        stores.Store32(countOut, total);
    return stored;
})

// structure_bsp_find_connected_portal(r3 s16 bsp, r4 index, r5 out u16
// bsp, r6 out word, r7 out datum) -> 1 when entry r4 (20 bytes) of the
// bsp's +240 block's +76 list is of type 9 and another loaded bsp (scenario
// +20 count) has its +124 block [entry +4] (12 bytes: count, +4 words)
// [entry +8] set (not NONE or 0xFFFF): r5 = that bsp, r6 = the word, r7 =
// the +12 of its +16 element's (16 bytes) s16 +6 entry in its +76 list
// when that is of type 9; else 0 with NONE outputs (name unconfirmed).
H3_REPLACE_STORES(82528858, structure_bsp_find_connected_portal, {
    uint32_t outBsp = ctx.r5.u32, outWord = ctx.r6.u32, outDatum = ctx.r7.u32;
    int32_t self = int16_t(uint16_t(ctx.r3.u32));
    uint32_t entry = objects::Load32(LoadedBspBlock(ctx.r3.u32) + 76) + ctx.r4.u32 * 20;
    if (run == Run::Check)
    {
        if (outBsp >= 0x10000)
            stores.Watch(outBsp, 2);
        if (outWord >= 0x10000)
            stores.Watch(outWord, 4);
        if (outDatum >= 0x10000)
            stores.Watch(outDatum, 4);
    }
    stores.Store16(outBsp, 0xFFFF);
    stores.Store32(outWord, objects::kNone);
    stores.Store32(outDatum, objects::kNone);
    uint32_t mask = uint32_t(int32_t(int16_t(uint16_t(objects::Load32(kLoadedBspMask)))));
    if (objects::Load16(entry) != 9)
        return 0u;
    int32_t count = int32_t(objects::Load32(objects::Load32(kGlobalScenario) + 20));
    if (count > 32767)
        return std::nullopt;  // the original's s16 counter would wrap
    for (int32_t i = 0; i < count; i++)
    {
        if (i == self || (objects::ShiftBit(uint32_t(i)) & mask) == 0)
            continue;
        uint32_t block = LoadedBspBlock(uint32_t(i));
        if (block == 0)
            continue;
        int32_t list = int32_t(objects::Load32(entry + 4));
        if (list < 0 || list >= int32_t(objects::Load32(block + 124)))
            continue;
        uint32_t row = objects::Load32(block + 128) + uint32_t(list) * 12;
        int32_t index = int32_t(objects::Load32(entry + 8));
        if (index < 0 || index >= int32_t(objects::Load32(row)))
            continue;
        uint32_t word = objects::Load32(objects::Load32(row + 4) + uint32_t(index) * 4);
        if (word == objects::kNone || word == 0xFFFF)
            continue;
        stores.Store16(outBsp, uint16_t(i));
        stores.Store32(outWord, word);
        int32_t link = objects::LoadS16(objects::Load32(block + 16) + word * 16 + 6);
        if (link != -1)
        {
            uint32_t other = objects::Load32(block + 76) + uint32_t(link) * 20;
            if (objects::Load16(other) == 9)
                stores.Store32(outDatum, objects::Load32(other + 12));
        }
        return 1u;
    }
    return 0u;
})

#endif
