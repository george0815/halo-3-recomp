// Pointers of the physics engine's list of who could touch whom.
//
// That list (the "broadphase") sorts all objects by place, so that only those near each other have to be compared. It lies
// in one block of memory that is saved and loaded as a whole. The block can be at another address then, so all addresses
// in it have to be put right.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;

    // Where things are in the block. It holds tables, and addresses of those tables
    constexpr uint32_t kConnected = 0x321CC;  // a byte; 0: nothing has to be put right
    constexpr uint32_t kBlockCount = 160;        // how many entries the block table has
    constexpr uint32_t kBlockTable = 168;        // the address of the block table (16 bytes per entry)
    constexpr uint32_t kBlockTableAt = 0x220B4;
    constexpr uint32_t kBlocksAt = 0x221B4;      // the blocks, 4096 bytes each; every entry's +4 points at its own
    constexpr uint32_t kCellTable = 112;         // the address of the cells (16 bytes each, +12 is an address to put right)
    constexpr uint32_t kCellCount = 116;         // how many cells
    constexpr uint32_t kPointer124 = 124;        // the address of what is at block + 0x80B0
    constexpr uint32_t kPointer136 = 136;        // the address of what is at block + 0xC0B0
    constexpr uint32_t kPointer148 = 148;        // the address of what is at block + 0x100B0
    constexpr uint32_t kNodeBase = 0x220B0;  // where the nodes (28 bytes each) began the last time
    constexpr uint32_t kNodesAt = 0x140B0;       // where the nodes begin now
    constexpr uint32_t kNodeBytes = 28;
    constexpr uint32_t kNodeFirst = 2932;

    constexpr uint32_t kBroadphaseSlot = 192;  // TLS 192: the block

    // Largest counts followed; past them the original runs.
    constexpr int32_t kMaxCount = 0x10000;
}

namespace
{
    // Puts all addresses in the block right. False: let the original function handle it
    bool FixupPointers(GuestStores& stores, Run run, StoreOverlay& memory, uint32_t block)
    {
        // Nothing in it yet
        if (memory.Load8(block + kConnected) == 0)
            return true;
        if (run == Run::Check && block >= 0x10000)
            stores.Watch(block + kCellTable, 40);
        // The tables are always at the same places in the block
        memory.Store32(block + kBlockTable, block + kBlockTableAt);
        for (int32_t i = 0; i < int32_t(memory.Load32(block + kBlockCount)); i++)
        {
            if (i >= kMaxCount)
                return false;
            // Each entry points to its own 4096 bytes
            uint32_t entry = memory.Load32(block + kBlockTable) + uint32_t(i) * 16;
            memory.Store32(entry + 4, block + kBlocksAt + uint32_t(i) * 4096);
        }
        // More tables
        memory.Store32(block + kCellTable, block + 176);
        memory.Store32(block + kPointer124, block + 0x80B0);
        memory.Store32(block + kPointer148, block + 0x100B0);
        memory.Store32(block + kPointer136, block + 0xC0B0);
        // Each cell has an entry of 16 bytes
        for (int32_t i = 0; i < int32_t(memory.Load32(block + kCellCount)); i++)
        {
            if (i >= kMaxCount)
                return false;
            uint32_t cell = memory.Load32(block + kCellTable) + uint32_t(i) * 16;
            if (i == 0)
                continue;
            // Is it an address at all? The lowest bit marks other things
            uint32_t pointer = memory.Load32(cell + 12);
            if (pointer == 0 || (pointer & 1) != 0)
                continue;
            // Which node was it? The old address minus the old beginning, divided by 28 (by a trick with a
            // multiplication); and from that the new address
            uint32_t offset = pointer - memory.Load32(block + kNodeBase);
            uint32_t high = uint32_t((uint64_t(offset) * 0x24924925u) >> 32);
            uint32_t node = ((((offset - high) >> 1) + high) >> 4) + kNodeFirst;
            memory.Store32(cell + 12, node * kNodeBytes + block);
        }
        // Note the new beginning for the next time
        memory.Store32(block + kNodeBase, block + kNodesAt);
        return true;
    }
}

// Puts all addresses in the block right, after it was loaded.
//   In:  r3 block
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82332D90, object_broadphase_fixup_pointers, {
    StoreOverlay memory(stores);
    if (!FixupPointers(stores, run, memory, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// Tells the game where the block is, and puts its addresses right.
//   In:  r3 block, or 0 for none
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82332D70, object_broadphase_set, {
    uint32_t block = ctx.r3.u32;
    StoreOverlay memory(stores);
    // Its address goes into the thread's list of addresses, where the game looks for it
    memory.Store32(memory.Load32(ctx.r13.u32) + kBroadphaseSlot, block);
    if (block == 0)
        return block;
    // The block has addresses of its own parts in it. It may have moved, so work them out again
    if (!FixupPointers(stores, run, memory, block))
        return std::nullopt;
    return block;
})
