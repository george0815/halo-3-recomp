// Game state heap queries (docs/ROADMAP.md 6.2, cseries memory: heaps and
// pools; queries only, nothing allocates), decompiled as H3_REPLACE_INT
// (replace.h). The game state heaps are described by a table at
// 0x8294A504 (lis -32107 - 23292), 3208 bytes per heap; a thread that
// has a heap mapped holds its base in TLS 48 + 4 * heap (821D6CE0 sets
// it after taking the heap's lock through 82142210, 821D6D48 clears it).
// A heap descriptor has a ring of 16-byte entries from +20 (+76 current
// position, +108 count); an entry's +20 points at a lock record (+0 bit
// 0 held, +20 the owning thread's index, TLS 116). Names are guesses
// ("name unconfirmed").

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

    // lis -32107 = 0x82950000, - 23292: the heap descriptors.
    constexpr uint32_t kHeapDescriptors = 0x8294A504;
    constexpr uint32_t kHeapDescriptorBytes = 3208;
    constexpr uint32_t kRingPosition = 76;   // s32
    constexpr uint32_t kRingCount = 108;     // s32
    constexpr uint32_t kRingEntries = 20;    // 16 bytes each; +0 of an entry here: the lock record pointer
    constexpr uint32_t kLockOwner = 20;      // s32 thread index

    // heap_current_lock_owned_by_thread (sub_8209CDC8): whether the lock
    // record of the heap's current ring entry is held (+0 bit 0) by the
    // calling thread (TLS 116); false for an empty ring.
    bool CurrentLockOwnedByThread(const PPCContext& ctx, uint32_t heap)
    {
        int32_t count = int32_t(Load32(heap + kRingCount));
        if (count <= 0)
            return false;
        int32_t position = int32_t(Load32(heap + kRingPosition)) % count;  // divw / mullw / subf
        uint32_t lock = Load32(heap + uint32_t(position) * 16 + kRingEntries);
        if ((Load32(lock) & 1) == 0)
            return false;
        return Load32(lock + kLockOwner) == objects::TlsSlot(ctx, tls::kThreadIndex);
    }

    // game_state_heap_mapped_unlocked (sub_8209CD60): whether this thread
    // has heap mapped (TLS 48 + 4 * heap) and doesn't hold its current lock.
    bool HeapMappedUnlocked(const PPCContext& ctx, uint32_t heap)
    {
        if (objects::TlsSlot(ctx, tls::kHeapBases + heap * 4) == 0)
            return false;
        return !CurrentLockOwnedByThread(ctx, kHeapDescriptors + heap * kHeapDescriptorBytes);
    }
}

// heap_current_lock_owned_by_thread(r3 heap descriptor) -> whether the
// lock record of its current ring entry is held by the calling thread
// (name unconfirmed).
H3_REPLACE_INT(8209CDC8, heap_current_lock_owned_by_thread, {
    return CurrentLockOwnedByThread(ctx, ctx.r3.u32) ? 1u : 0u;
})

// game_state_heap_mapped_unlocked(r3 heap) -> whether the calling thread
// has the game state heap mapped and doesn't hold its current lock (name
// unconfirmed).
H3_REPLACE_INT(8209CD60, game_state_heap_mapped_unlocked, {
    return HeapMappedUnlocked(ctx, ctx.r3.u32) ? 1u : 0u;
})

// main_thread_heap3_mapped_unlocked() -> whether the calling thread is
// the main thread (TLS 116 = 1) and game_state_heap_mapped_unlocked(3)
// (name unconfirmed).
H3_REPLACE_INT(82320948, main_thread_heap3_mapped_unlocked, {
    if (objects::TlsSlot(ctx, tls::kThreadIndex) != 1)
        return 0;
    return HeapMappedUnlocked(ctx, 3) ? 1u : 0u;
})
