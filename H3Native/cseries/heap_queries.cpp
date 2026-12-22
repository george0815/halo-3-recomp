// Questions about the game state's memory heaps (docs/ROADMAP.md 6.2).
//
// A heap is a large block of memory that is given out in pieces. Several threads use these, so a thread locks a
// heap before it changes anything. There is one descriptor of 3208 bytes per heap, from 0x8294A504 on, with a
// ring of locks. Each thread also has its own list of the heaps it can see (TLS 48 and up).
// Nothing here changes a heap.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using objects::Load32;

    constexpr uint32_t kHeapDescriptors = 0x8294A504;  // the descriptions of the heaps (pieces of memory to give out), 3208 bytes each
    constexpr uint32_t kHeapDescriptorBytes = 3208;
    constexpr uint32_t kRingPosition = 76;   // s32
    constexpr uint32_t kRingCount = 108;     // s32
    constexpr uint32_t kRingEntries = 20;    // 16 bytes each; +0 of an entry here: the lock record pointer
    constexpr uint32_t kLockOwner = 20;      // s32 thread index

    // Whether this thread has locked the heap (while one thread changes it, the others have to wait). Each thread has
    // a number
    bool CurrentLockOwnedByThread(const PPCContext& ctx, uint32_t heap)
    {
        // The heap has a ring of entries: after the last comes the first again. No entries: nothing is locked
        int32_t count = int32_t(Load32(heap + kRingCount));
        if (count <= 0)
            return false;
        // The position only counts up, so the remainder says which entry it is now
        int32_t position = int32_t(Load32(heap + kRingPosition)) % count;  // divw / mullw / subf
        // Each entry is 16 bytes and starts with the address of its lock
        uint32_t lock = Load32(heap + uint32_t(position) * 16 + kRingEntries);
        // Bit 0 on means somebody has it
        if ((Load32(lock) & 1) == 0)
            return false;
        // Is that somebody us?
        return Load32(lock + kLockOwner) == objects::TlsSlot(ctx, tls::kThreadIndex);
    }

    // Whether this thread can see the heap's memory, and hasn't locked it
    bool HeapMappedUnlocked(const PPCContext& ctx, uint32_t heap)
    {
        // Every thread has its own list of the heaps it can see. 0: not this one
        if (objects::TlsSlot(ctx, tls::kHeapBases + heap * 4) == 0)
            // Each heap's descriptor is 3208 bytes, so this is where number `heap` starts
            return false;
        return !CurrentLockOwnedByThread(ctx, kHeapDescriptors + heap * kHeapDescriptorBytes);
    }
}

// Tells whether this thread is the one that has a memory heap locked now.
//   In:  r3 heap descriptor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209CDC8, heap_current_lock_owned_by_thread, {
    return CurrentLockOwnedByThread(ctx, ctx.r3.u32) ? 1u : 0u;
})

// Tells whether this thread can see one of the game state's heaps, but doesn't have it locked.
//   In:  r3 which heap
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209CD60, game_state_heap_mapped_unlocked, {
    return HeapMappedUnlocked(ctx, ctx.r3.u32) ? 1u : 0u;
})

// Asks game_state_heap_mapped_unlocked about heap 3, but only on the main thread.
//   In:  nothing
//   Out: r3 = 1 or 0; always 0 on other threads
// (name unconfirmed)
H3_REPLACE_INT(82320948, main_thread_heap3_mapped_unlocked, {
    // The main thread is number 1
    if (objects::TlsSlot(ctx, tls::kThreadIndex) != 1)
        return 0;
    return HeapMappedUnlocked(ctx, 3) ? 1u : 0u;
})
