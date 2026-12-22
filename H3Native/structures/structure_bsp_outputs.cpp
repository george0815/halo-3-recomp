// Questions about the parts of a level (BSPs): where the shape of something is, which rooms are marked, and where one gets
// from one part to another.
//
// These versions keep what they want to change in "stores", and it is written at the end. "stores.Watch" is for the check
// against the original function: it compares these bytes as well.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82088C60);  // tag_resource_data_get: tag resource lookup

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;

    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kBspGeometryTable = 0x827CF64C;  // where the descriptions of the level's pieces are, 12 bytes for each part (256 for each thread)
    constexpr uint32_t kLoadedBspMask = 0x828A1ECC;  // which parts of the level are loaded: a bit for each
    constexpr uint32_t kDefaultInstance = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved

    // The definition of a part of the level. The level's file has a list of them, 108 bytes each
    uint32_t BspTag(uint32_t bsp)
    {
        uint32_t scenario = objects::Load32(kGlobalScenario);
        return objects::RawTagAddress(objects::Load32(objects::Load32(scenario + 24) + bsp * 108 + 12));
    }

    // sub_8209E680: a loaded bsp's (0-15) +240 block address when the block isn't empty, else 0.
    uint32_t LoadedBspBlock(uint32_t bsp)
    {
        // Is this part of the level loaded?
        int32_t index = int16_t(uint16_t(bsp));
        if (uint32_t(index) > 15 || (objects::Load32(kLoadedBspMask) & (1u << index)) == 0)
            return 0;
        uint32_t tag = BspTag(uint32_t(index));
        // Does it have a map of ways?
        if (int32_t(objects::Load32(tag + 240)) <= 0)
            return 0;
        return objects::Load32(tag + 244);
    }

    bool Overlap(uint32_t a, uint32_t aBytes, uint32_t b, uint32_t bBytes) { return a < b + bBytes && b < a + aBytes; }
}

// Gives the shape for bumping into: of a part of the level, or of something that stands in it (an instance).
//   In:  r3 part of the level; r4 instance, or NONE; r5 where to put its place and turn, or 0
//   Out: r3 = address of the shape
// (name unconfirmed)
H3_REPLACE_STORES(8222CC80, structure_bsp_get_instance_geometry, {
    uint32_t bsp = ctx.r3.u32, instance = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t tag = BspTag(bsp);
    if (out != 0 && run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    // The part of the level itself: not moved, not turned
    if (instance == objects::kNone)
    {
        if (out != 0)
            stores.Store32(out, kDefaultInstance);
        if (objects::Load32(tag + 900) != 0)
            return objects::Load32(h3::native::Call(ctx, base, sub_82088C60, tag + 892) + 4);
        return objects::Load32(objects::Load32(tag + 884) + 4);
    }
    // The instance: the level's file says where it is and which kind; the shape of each kind is in a table, one for
    // each thread
    uint32_t element = objects::Load32(tag + 436) + instance * 120;
    uint32_t thread = objects::Load32(objects::Load32(ctx.r13.u32) + 116);
    uint32_t row = objects::Load32((thread << 8) + bsp * 12 + kBspGeometryTable);
    uint32_t entry = row + uint32_t(int32_t(objects::LoadS16(element + 52)) * 184);
    if (out != 0)
        stores.Store32(out, element);
    return entry + 20;
})

// Makes a list of all rooms that are marked with a bit.
//   In:  r3 bits (8 words for each part of the level); r5 where to put them (two bytes each: part, room; 256 at
//        most); r6 where to put how many there are
//   Out: r3 = how many are in the list
// (name unconfirmed)
H3_REPLACE_STORES(822299D0, structure_bsps_collect_marked_clusters, {
    uint32_t rows = ctx.r3.u32, pairs = ctx.r5.u32, countOut = ctx.r6.u32;
    // If they lie on each other, the order matters: let the original function handle it
    if (Overlap(pairs, 512, rows, 1024) || Overlap(countOut, 4, rows, 1024) || Overlap(countOut, 4, pairs, 512))
        return std::nullopt;
    // Only for the tests: say which memory may change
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
    // Go over the 32 parts a level can have, but only the loaded ones
    for (uint32_t bsp = 0; bsp < 32; bsp++)
    {
        if (((mask >> bsp) & 1) == 0)
            continue;
        int32_t clusters = int32_t(objects::Load32(BspTag(bsp) + 180));
        for (int32_t c = 0; c < clusters; c++)
        {
            // ">> 5" picks the word (32 bits in each), & 31 the bit
            uint32_t word = objects::Load32(rows + (uint32_t(c >> 5) + bsp * 8) * 4);
            if ((word & (1u << (c & 31))) == 0)
                continue;
            // The list may be full, but count on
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

// Finds where a way goes on that leads from one part of the level to another. Both parts have a note with the same
// numbers.
//   In:  r3 part of the level; r4 note (hint); r5, r6 and r7 where to put the other part, its area, and a number of
//        the note there
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(82528858, structure_bsp_find_connected_portal, {
    uint32_t outBsp = ctx.r5.u32, outWord = ctx.r6.u32, outDatum = ctx.r7.u32;
    int32_t self = int16_t(uint16_t(ctx.r3.u32));
    // Notes for finding ways are 20 bytes each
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
    // Unless one is found
    stores.Store16(outBsp, 0xFFFF);
    stores.Store32(outWord, objects::kNone);
    stores.Store32(outDatum, objects::kNone);
    uint32_t mask = uint32_t(int32_t(int16_t(uint16_t(objects::Load32(kLoadedBspMask)))));
    // 9: it leads to another part
    if (objects::Load16(entry) != 9)
        return 0u;
    int32_t count = int32_t(objects::Load32(objects::Load32(kGlobalScenario) + 20));
    if (count > 32767)
        return std::nullopt;  // the original's s16 counter would wrap
    for (int32_t i = 0; i < count; i++)
    {
        // Look through all other parts that are loaded
        if (i == self || (objects::ShiftBit(uint32_t(i)) & mask) == 0)
            continue;
        uint32_t block = LoadedBspBlock(uint32_t(i));
        if (block == 0)
            continue;
        // Does this one know the same numbers?
        int32_t list = int32_t(objects::Load32(entry + 4));
        if (list < 0 || list >= int32_t(objects::Load32(block + 124)))
            continue;
        uint32_t row = objects::Load32(block + 128) + uint32_t(list) * 12;
        // Is the number in this row, and is there something in its place?
        int32_t index = int32_t(objects::Load32(entry + 8));
        if (index < 0 || index >= int32_t(objects::Load32(row)))
            continue;
        uint32_t word = objects::Load32(objects::Load32(row + 4) + uint32_t(index) * 4);
        if (word == objects::kNone || word == 0xFFFF)
            continue;
        // Yes: give out which part of the level, and what is there
        stores.Store16(outBsp, uint16_t(i));
        stores.Store32(outWord, word);
        // Does the area there have a note as well, that leads back?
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
