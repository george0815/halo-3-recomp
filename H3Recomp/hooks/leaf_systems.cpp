// In short: Falling leaves take random numbers while the picture is drawn. This makes them
// independent of the PC's speed, so that a film is the same each time.
//
// The leaf systems (TLS 380, "leaf system": falling leaves) live in the
// game state but are updated on the render side: a callback table at
// 0x8273E3D4 has the render thread's frame callbacks (from sub_8246969C)
// call sub_82175230, which runs sub_8236A5D8 on each leaf system twice a
// frame (message 5). They draw from that thread's own cosmetic seed
// (sub_8236BB88 -> sub_82149720; hooks/random_seed.cpp).

#include <ppc_recomp_shared.h>

#include "config/env.h"
#include "hooks/tick_rate.h"
#include "kernel/thread.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

namespace
{
    std::atomic<uint64_t> g_leafFrames{ 0 };  // leaf updates finished
    std::atomic<int64_t> g_leafLastMs{ 0 };   // when the last one finished (steady clock)
    int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
}

// Film determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP): the main loop calls
// this before each frame's game time. It waits (up to 100 ms) until the
// render side has finished one more leaf update since the last call, so
// each tick's state copy sees the same number of them (two full Tsavo
// replays: leaves apart by tick 10000 without it, the same with it).
// Only while leaves are updating (one finished in the last second):
// levels without them don't wait.
void h3::hooks::WaitForLeafUpdate()
{
    const bool film = h3::hooks::FilmDeterminism();
    static uint64_t seen = 0;
    if (!film)
        return;
    // No leaves for a second: this level has none, so don't wait
    if (NowMs() - g_leafLastMs.load() > 1000)
    {
        seen = g_leafFrames.load();
        return;
    }
    // Wait until the leaves have moved once more, but not longer than 0.1 seconds
    auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
    while (g_leafFrames.load() <= seen && std::chrono::steady_clock::now() < end)
        std::this_thread::yield();
    seen = g_leafFrames.load();
}

// The leaf systems' callback (r3 = message). H3_LOG_LEAVES=1 (debugging):
// logs each call: thread, game tick, caller, message, r4 and f1/f2.
PPC_EXTERN_FUNC(h3_game_sub_82175230);  // the native behind this hook
PPC_FUNC(sub_82175230)
{
    static const bool log = h3::EnvFlag("H3_LOG_LEAVES");
    if (log)
    {
        uint32_t tick = h3::hooks::CurrentGameTick();
        fprintf(stderr, "[leaves] tick %u thread %08X lr %08X r3 %u r4 %08X f1 %.9g f2 %.9g\n", tick,
                h3::kernel::CurrentThread()->kthread, uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32, ctx.f1.f64, ctx.f2.f64);
    }
    // Message 5 (update) runs twice a frame; the second (r4 = 0) ends it.
    bool frameEnd = ctx.r3.u32 == 5 && ctx.r4.u32 == 0;
    h3_game_sub_82175230(ctx, base);
    if (frameEnd)
    {
        g_leafFrames++;
        g_leafLastMs.store(NowMs());
    }
}
