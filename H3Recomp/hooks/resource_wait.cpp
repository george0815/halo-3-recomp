// In short: Sounds and other large data are loaded while the game runs, and begin when they are
// there. For film tests the game can wait for the disk here, so that they always begin in the same
// tick.
//
// Streamed tag resource loads (film determinism, testing).
//
// A tag resource (a sound's samples, for one) is read from disk in the
// background. sub_820FAA18(r3 tag, r4 request {+0 tag, +8 resource
// slot}, r5 flags: bit 0 start the load, bit 1 count a use) starts the
// load if asked and tells its state from the slot's status (+28 of its
// 40-byte entry in *0x827E3634 +68):
//   status 2 = still loading  -> bit 0
//   status 1 = loaded         -> bit 1
//   status 0 = failed         -> bit 3 (also when the read couldn't start)
// (bit 2: a use was counted). sub_82084DD0 writes 1 or 0 when a read
// finishes; the game's own "wait for every load" loop (sub_821F6118) waits
// while it is 2.
//
// A sound starts only once its samples are loaded (sub_821A2FE0 asks
// through cached_tag_resource_request, sub_820FA928), so which tick a
// sound first plays, and every cosmetic random draw after it, depends on
// the host's disk and speed. Oddball with the native replacements on
// first played one at level tick 42, with the originals at 49
// (2026-12-18 write watch on the local random seed).
//
// H3_RESOURCE_WAIT=1 (with film determinism): a load still in flight
// when asked is waited for (at most 2 s), then the state is asked for
// again, so a sound plays at the first tick it is asked for, whatever
// the host. Off by default until films show it makes runs agree. Like every
// H3_* flag it counts as on once it is set, even to 0: leave it unset for off.
//
// Only sleeping here isn't enough: the main thread itself collects the
// finished reads, once a frame, in sub_82084D28 (r3 = the pointer at
// 0x8274B8A0). The game's own loop calls it on each round, and so does this.
// [reswait] lines report waits that ran out.
//
// (Until 2026-12-22 this had 1 and 0 the wrong way round, and waited 2 s for
// each load that was already done: 5 ticks in 50 s.)
#include <ppc_recomp_shared.h>

#include "config/env.h"
#include "hooks/tick_rate.h"
#include "memory.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <thread>

namespace
{
    constexpr uint32_t kResources = 0x827E3634;  // lis -32130 + 13876
    constexpr uint32_t kDiskUpdate = 0x8274B8A0;  // what sub_82084D28 works on (lis -32139 - 18280, +8)
    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kLoading = 2;  // a slot's status while its data is on the way

    bool Wait()
    {
        static const bool on = h3::hooks::FilmDeterminism() && h3::EnvFlag("H3_RESOURCE_WAIT");
        return on;
    }

    uint32_t Status(uint32_t slot)
    {
        uint32_t entries = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(kResources)) + 68);
        uint32_t status = h3::GuestRef<uint32_t>(entries + (slot & 0xFFFF) * 40 + 28);
        std::atomic_thread_fence(std::memory_order_acquire);  // the original's lwsync
        return status;
    }
}

PPC_EXTERN_FUNC(sub_82084D28);
PPC_FUNC_IMPL(__imp__sub_820FAA18);
PPC_FUNC(sub_820FAA18)
{
    if (!Wait())
    {
        __imp__sub_820FAA18(ctx, base);
        return;
    }
    // Keep the registers: we may have to ask again with the same ones
    const PPCContext entry = ctx;
    const uint32_t request = ctx.r4.u32;
    __imp__sub_820FAA18(ctx, base);
    uint32_t first = ctx.r3.u32, slot = h3::GuestRef<uint32_t>(request + 8);
    if (slot == kNone || Status(slot) != kLoading)
        return;  // nothing to load, or it has ended already (well or not)
    // The disk update can end up here again: then only the first one waits
    static thread_local bool waiting = false;
    if (waiting)
        return;
    waiting = true;
    using Clock = std::chrono::steady_clock;
    const auto give_up = Clock::now() + std::chrono::seconds(2);
    while (Status(slot) == kLoading)
    {
        // Let the game hand out its reads and collect the finished ones. It gets its own registers, so that ours
        // stay; only the floating point mode is kept, because that one belongs to the whole thread
        PPCContext update = ctx;
        update.r3.u64 = h3::GuestRef<uint32_t>(kDiskUpdate);
        sub_82084D28(update, base);
        ctx.fpscr = update.fpscr;
        if (Status(slot) != kLoading)
            break;
        if (Clock::now() >= give_up)
        {
            fprintf(stderr, "[reswait] slot %08X still loading after 2 s (tick %u)\n", slot, h3::hooks::CurrentGameTick());
            waiting = false;
            return;
        }
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    waiting = false;
    // Asked again: what the first call would have said with the load done
    // (the start, if it made one, doesn't repeat: the slot is set now).
    PPCContext again = entry;
    again.r1 = ctx.r1;
    again.fpscr = ctx.fpscr;
    again.r5.u64 = entry.r5.u32 & ~2u;  // without counting the use a second time
    __imp__sub_820FAA18(again, base);
    ctx = again;
    ctx.r3.u64 = again.r3.u32 | (first & 12);
}
