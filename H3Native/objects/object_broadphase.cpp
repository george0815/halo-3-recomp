// Object broadphase pointer fixups (docs/ROADMAP.md 6.4 simulation,
// objects): the object_broadphase game state block (TLS 192, set by
// sub_82332D70 / sub_82333248 before they call this) holds pointers into
// itself, rebuilt whenever the block is mapped in; 82332D70 sets the slot
// and tail-calls the fixup (FixupPointers, inlined). Decompiled as
// H3_REPLACE_STORES (replace.h): every store is recorded, through an
// overlay since the original reads back what it stored. Names are
// guesses ("name unconfirmed").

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

    // Offsets in the block (lis / addis + addi as the listing builds them).
    constexpr uint32_t kConnected = 0x321CC;     // byte: lis 3 | 8652; 0 = nothing to fix
    constexpr uint32_t kBlockCount = 160;        // s32
    constexpr uint32_t kBlockTable = 168;        // = block + 0x220B4 (addis 2 + 8372), 16-byte entries
    constexpr uint32_t kBlockTableAt = 0x220B4;
    constexpr uint32_t kBlocksAt = 0x221B4;      // addis 2 + 8628: 4096-byte blocks, entry +4 points at each
    constexpr uint32_t kCellTable = 112;         // = block + 176, 16-byte cells, +12 a pointer to fix
    constexpr uint32_t kCellCount = 116;         // s32
    constexpr uint32_t kPointer124 = 124;        // = block + 0x80B0 (addis 1 - 32592)
    constexpr uint32_t kPointer136 = 136;        // = block + 0xC0B0 (addis 1 - 16208)
    constexpr uint32_t kPointer148 = 148;        // = block + 0x100B0 (addis 1 + 176)
    constexpr uint32_t kNodeBase = 0x220B0;      // lis 2 | 8368: the 28-byte nodes' old base, = block + 0x140B0 after
    constexpr uint32_t kNodesAt = 0x140B0;       // addis 1 + 16560 = 2932 * 28
    constexpr uint32_t kNodeBytes = 28;
    constexpr uint32_t kNodeFirst = 2932;

    constexpr uint32_t kBroadphaseSlot = 192;  // TLS 192: the block

    // Largest counts followed; past them the original runs.
    constexpr int32_t kMaxCount = 0x10000;
}

namespace
{
    // 82332D90 object_broadphase_fixup_pointers(block) through memory:
    // false (decline) for a count past kMaxCount. Frameless; r3 kept.
    bool FixupPointers(GuestStores& stores, Run run, StoreOverlay& memory, uint32_t block)
    {
        if (memory.Load8(block + kConnected) == 0)
            return true;
        if (run == Run::Check && block >= 0x10000)
            stores.Watch(block + kCellTable, 40);
        memory.Store32(block + kBlockTable, block + kBlockTableAt);
        for (int32_t i = 0; i < int32_t(memory.Load32(block + kBlockCount)); i++)
        {
            if (i >= kMaxCount)
                return false;
            uint32_t entry = memory.Load32(block + kBlockTable) + uint32_t(i) * 16;
            memory.Store32(entry + 4, block + kBlocksAt + uint32_t(i) * 4096);
        }
        memory.Store32(block + kCellTable, block + 176);
        memory.Store32(block + kPointer124, block + 0x80B0);
        memory.Store32(block + kPointer148, block + 0x100B0);
        memory.Store32(block + kPointer136, block + 0xC0B0);
        for (int32_t i = 0; i < int32_t(memory.Load32(block + kCellCount)); i++)
        {
            if (i >= kMaxCount)
                return false;
            uint32_t cell = memory.Load32(block + kCellTable) + uint32_t(i) * 16;
            if (i == 0)
                continue;
            uint32_t pointer = memory.Load32(cell + 12);
            if (pointer == 0 || (pointer & 1) != 0)
                continue;
            uint32_t offset = pointer - memory.Load32(block + kNodeBase);
            uint32_t high = uint32_t((uint64_t(offset) * 0x24924925u) >> 32);
            uint32_t node = ((((offset - high) >> 1) + high) >> 4) + kNodeFirst;
            memory.Store32(cell + 12, node * kNodeBytes + block);
        }
        memory.Store32(block + kNodeBase, block + kNodesAt);
        return true;
    }
}

// object_broadphase_fixup_pointers(r3 block): when byte +0x321CC is set,
// +168 = block + 0x220B4 and each of the +160 count table entries' +4 =
// block + 0x221B4 + 4096 * i; +112 / +124 / +136 / +148 = block + 176 /
// 0x80B0 / 0xC0B0 / 0x100B0; every cell (+116 count, 16 bytes at +112)
// but the first whose +12 is nonzero and even is rebased from the old
// node base (+0x220B0) to block + 28 * (2932 + (old - base) / 28) (the
// divide by 7 via mulhwu 0x24924925, then >> 2 more); then +0x220B0 =
// block + 0x140B0. Counts are re-read each step, as the original does. r3
// as it came (name unconfirmed).
H3_REPLACE_STORES(82332D90, object_broadphase_fixup_pointers, {
    StoreOverlay memory(stores);
    if (!FixupPointers(stores, run, memory, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// object_broadphase_set(r3 block) -> r3: TLS 192 = r3; a block -> 82332D90
// on it (a tail call) (name unconfirmed).
H3_REPLACE_STORES(82332D70, object_broadphase_set, {
    uint32_t block = ctx.r3.u32;
    StoreOverlay memory(stores);
    memory.Store32(memory.Load32(ctx.r13.u32) + kBroadphaseSlot, block);
    if (block == 0)
        return block;
    if (!FixupPointers(stores, run, memory, block))
        return std::nullopt;
    return block;
})
