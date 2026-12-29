// Addresses in the physics engine's list of who could touch whom.
//
// That list (the "broadphase") sorts all objects by place, so that only those near each other have to be compared. It lies
// in one block of memory that is saved and loaded as a whole. The block can be at another address then, so all addresses
// in it have to be put right.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82332D90, object_broadphase_fixup_pointers);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Load8;

    // Where things are in the block. It holds tables, and addresses of those tables
    constexpr uint32_t kConnected = 0x321CC;  // a byte; 0: nothing has to be put right
    constexpr uint32_t kPageCount = 160;         // how many pages
    constexpr uint32_t kPageTable = 168;         // the address of the table of pages (16 bytes each, +4 is the address of the page)
    constexpr uint32_t kPageTableAt = 0x220B4;
    constexpr uint32_t kPagesAt = 0x221B4;       // the pages
    constexpr uint32_t kPageBytes = 4096;
    constexpr uint32_t kCellTable = 112;         // the address of the cells (16 bytes each, +12 is an address to put right)
    constexpr uint32_t kCellsAt = 176;
    constexpr uint32_t kCellCount = 116;         // how many cells
    constexpr uint32_t kNodesBegan = 0x220B0;  // where the nodes (28 bytes each) began the last time
    constexpr uint32_t kNodesAt = 0x140B0;       // where the nodes begin now
    constexpr uint32_t kNodeBytes = 28;

    constexpr uint32_t kBroadphaseSlot = 192;  // TLS 192: the block
}

// Puts all addresses in the block right, after it was loaded.
//   In:  r3 block
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82332D90, object_broadphase_fixup_pointers, {
    const uint32_t block = ctx.r3.u32;
    // Nothing in it yet
    if (Load8(block + kConnected) == 0)
        return block;
    // Each page of the first table lies behind the one before
    Store32(block + kPageTable, block + kPageTableAt);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(block + kPageCount)); i++)
        Store32(Load32(block + kPageTable) + i * 16 + 4, block + kPagesAt + i * kPageBytes);
    // The other tables are always at the same places in the block, too
    Store32(block + kCellTable, block + kCellsAt);
    Store32(block + 124, block + 0x80B0);
    Store32(block + 148, block + 0x100B0);
    Store32(block + 136, block + 0xC0B0);
    // Each cell but the first can point to a node. (When the lowest bit is set, it is something else.) Which node was it? Its old address says it,
    // less where the nodes began the last time
    for (uint32_t i = 1; int32_t(i) < int32_t(Load32(block + kCellCount)); i++)
    {
        const uint32_t node = Load32(block + kCellTable) + i * 16 + 12, old = Load32(node);
        if (old != 0 && (old & 1) == 0)
            Store32(node, block + kNodesAt + (old - Load32(block + kNodesBegan)) / kNodeBytes * kNodeBytes);
    }
    Store32(block + kNodesBegan, block + kNodesAt);
    return block;
})

// Tells the game where the block is, and puts its addresses right.
//   In:  r3 block, or 0 for none
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82332D70, object_broadphase_set, {
    const uint32_t block = ctx.r3.u32;
    // Its address goes into the thread's list of addresses, where the game looks for it
    Store32(Load32(ctx.r13.u32) + kBroadphaseSlot, block);
    return block != 0 ? Call(ctx, base, object_broadphase_fixup_pointers, block) : 0u;
})
