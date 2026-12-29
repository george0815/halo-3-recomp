// In short: The part of the game that draws can ask for effects, and it runs beside the rest. So
// the tick in which such an effect began depended on the PC's speed. In film tests the game waits
// here until the drawing is done, so that it is always the same tick.
//
// Effect requests from the render thread (film determinism).
//
// The render thread's particle code queues effect requests (sub_82149478,
// from sub_822B37B0) on a lock-free list (head 0x82A33F60) while it renders
// a frame; the main thread drains that list once per game tick and creates
// an effect for each (sub_82116310, from sub_82116060), drawing from the
// cosmetic seed. Which tick a request lands on depends on how far the
// render thread has got: two Crow's Nest replays created the same effects
// at ticks 306/308/308 and 306/307/308 and split the seed (2026-12-15,
// [effectpush] / [effectnew] logs, hooks/effect_log.cpp).
//
// Film determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP): before draining, the
// main thread waits (up to 60 s) until the render thread has finished the
// frames handed to it: none waiting in its ring (the slot sub_821A8500
// polls) and none claimed. So each tick drains exactly the requests of the
// frames before it.
//
// A frame counts as claimed from the render loop's sub_821D5A08 call, just
// BEFORE it clears the ring slot (0x821A8684), until after sub_821D5B30 has
// released the slot. Counting only the body (sub_821B4220 ... sub_821B4298)
// left a gap between clearing the slot and starting the body: a drain in it
// ran a frame early (Floodgate 16512, Storm 41063, Halo 2068 / 4051). For
// the same reason the main thread reads the slot first, then the count.
//
// Sounds go the same way: off the main thread sub_820F83A8 queues a sound
// request (list head 0x829E6C40) and the main thread starts them when it
// drains the list (sub_821A83E8), each attempt drawing from the cosmetic
// seed. It drains once per main loop iteration, and once more when the loop
// stops the render thread for some work (sub_82142720). The same wait goes
// before both: Covenant's one extra drain, at tick 2956, found a request or
// didn't, and the replays split there (2026-12-16, [sndstart] logs).
// sub_821A83E8 also drains a list of flag changes from the render thread
// (sub_82080000, bits at TLS 100 + 63904): with the wait they always land a
// frame after they were queued (Oddball's first: level tick 0, not 1).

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
    // The render frame ring (sub_821A8500: base 0x8294A504).
    constexpr uint32_t kRingReadIndex = 0x8294CAE8;  // +9700
    constexpr uint32_t kRingSize = 0x8294CB08;       // +9732
    constexpr uint32_t kRingSlots = 0x8294CAA8;      // +9636, 16 bytes each

    // Where the two frame loops (sub_821A8500, sub_821A9558) claim a frame
    // and where they are done with it (return addresses of those calls).
    constexpr uint32_t kClaimLoop1 = 0x821A866C, kClaimLoop2 = 0x821A95C0;  // sub_821D5A08
    constexpr uint32_t kDoneLoop1 = 0x821A8708;                             // sub_821D6D48
    constexpr uint32_t kDoneLoop2 = 0x821A9648;                             // sub_821D6C70

    std::atomic<int> g_claimedFrames{ 0 };
    std::atomic<int> g_renderBodies{ 0 };  // bodies running (only for the log)
    thread_local bool t_claimed = false;

    // The drawing thread has finished a picture
    void FrameDone()
    {
        if (t_claimed)
        {
            t_claimed = false;
            g_claimedFrames.fetch_sub(1);
        }
    }

    // Is there another picture waiting to be drawn? The ring has 16 bytes for each
    bool FramePending()
    {
        uint32_t size = h3::GuestRef<uint32_t>(kRingSize);
        if (size == 0)
            return false;
        uint32_t index = uint32_t(int32_t(uint32_t(h3::GuestRef<uint32_t>(kRingReadIndex))) % int32_t(size));
        return uint32_t(h3::GuestRef<uint32_t>(kRingSlots + index * 16)) != 0;
    }

    // The slot first, then the count: the loop claims before it clears.
    bool RenderBusy()
    {
        return FramePending() || g_claimedFrames.load() > 0;
    }

    void WaitForRenderFrames()
    {
        // Evidence: the body-only check would have drained here, too early.
        static const bool log = h3::EnvFlag("H3_LOG_EFFECT_STARTS");
        bool bodyCheckLogged = false;
        // A slow frame (loaded machine, new pipelines) can take over 100 ms;
        // giving up on it would bring the race back. The first level after a new
        // build compiles all its shaders at once: that took over 20 s, and with a
        // limit of 10 s the first pictures of a film came out one tick late.
        // Wait until the drawing is done, but not longer than a minute
        auto start = std::chrono::steady_clock::now();
        auto end = start + std::chrono::seconds(60);
        bool done = false;
        // For the log: once per call, note when only "waiting" was over but the drawing wasn't
        while (std::chrono::steady_clock::now() < end)
        {
            bool bodyCheckIdle = log && !bodyCheckLogged && g_renderBodies.load() == 0 && !FramePending();
            if (!RenderBusy())
            {
                done = true;
                break;
            }
            if (bodyCheckIdle)
            {
                bodyCheckLogged = true;
                fprintf(stderr, "[effectgap] tick %u\n", h3::hooks::CurrentGameTick());
            }
            std::this_thread::yield();
        }
        // Say so when it took long
        auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        if (!done || waited >= 100)
        {
            static int warned = 0;
            if (warned++ < 50)
                fprintf(stderr, "[effectreq] render thread %s after %d ms (tick %u, frame waiting %d, claimed %d)\n", done ? "done" : "NOT done",
                        int(waited), h3::hooks::CurrentGameTick(), int(FramePending()), g_claimedFrames.load());
        }
    }
}

// The render loops claim a frame (before they clear its ring slot).
PPC_EXTERN_FUNC(h3_game_sub_821D5A08);  // the native behind this hook
PPC_FUNC(sub_821D5A08)
{
    uint32_t lr = uint32_t(ctx.lr);
    if ((lr == kClaimLoop1 || lr == kClaimLoop2) && !t_claimed)
    {
        t_claimed = true;
        g_claimedFrames.fetch_add(1);
    }
    h3_game_sub_821D5A08(ctx, base);
}

// ... and are done with it (both loops always get here after a claim).
PPC_EXTERN_FUNC(h3_game_sub_821D6D48);  // the native behind this hook
PPC_FUNC(sub_821D6D48)
{
    if (uint32_t(ctx.lr) == kDoneLoop1)
        FrameDone();
    h3_game_sub_821D6D48(ctx, base);
}

PPC_EXTERN_FUNC(h3_game_sub_821D6C70);  // the native behind this hook
PPC_FUNC(sub_821D6C70)
{
    if (uint32_t(ctx.lr) == kDoneLoop2)
        FrameDone();
    h3_game_sub_821D6C70(ctx, base);
}

// Start of a render frame's body.
PPC_EXTERN_FUNC(h3_game_sub_821B4220);  // the native behind this hook
PPC_FUNC(sub_821B4220)
{
    g_renderBodies.fetch_add(1);
    h3_game_sub_821B4220(ctx, base);
}

// Its end (only the two frame loops call it).
PPC_EXTERN_FUNC(h3_game_sub_821B4298);  // the native behind this hook
PPC_FUNC(sub_821B4298)
{
    h3_game_sub_821B4298(ctx, base);
    if (g_renderBodies.load() > 0)
        g_renderBodies.fetch_sub(1);
}

// The main thread's per-tick drain of the effect requests.
PPC_EXTERN_FUNC(h3_game_sub_82116310);  // the native behind this hook
PPC_FUNC(sub_82116310)
{
    if (h3::hooks::FilmDeterminism())
        WaitForRenderFrames();
    h3_game_sub_82116310(ctx, base);
}

// The main thread's drain of the queued sound requests.
// H3_NO_SOUND_DRAIN_WAIT=1 (testing): without the wait, to show the race.
PPC_EXTERN_FUNC(h3_game_sub_821A83E8);  // the native behind this hook
PPC_FUNC(sub_821A83E8)
{
    static const bool wait = h3::hooks::FilmDeterminism() && !h3::EnvFlag("H3_NO_SOUND_DRAIN_WAIT");
    if (wait)
        WaitForRenderFrames();
    h3_game_sub_821A83E8(ctx, base);
}

// Queues a sound request (off the main thread; on it, starts the sound).
// H3_DELAY_SOUND_PUSH_MS=<n> (testing): every third request is queued n ms
// late, a slow render thread, to provoke the race with the drain.
// H3_LOG_SOUND_STARTS=1: the queued ones, as [sndpush] lines.
PPC_EXTERN_FUNC(h3_game_sub_820F83A8);  // the native behind this hook
PPC_FUNC(sub_820F83A8)
{
    static const uint32_t delayMs = h3::EnvNumber("H3_DELAY_SOUND_PUSH_MS");
    static const bool log = h3::EnvFlag("H3_LOG_SOUND_STARTS");
    constexpr uint32_t kCanStartSlot = 52;  // TLS: set on the main thread
    if ((delayMs || log) && uint32_t(h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kCanStartSlot)) == 0)
    {
        static std::atomic<uint32_t> pushes{ 0 };
        uint32_t push = pushes.fetch_add(1);
        if (log)
            fprintf(stderr, "[sndpush] tick %u sound %08X thread %08X lr %08X claimed %d\n", h3::hooks::CurrentGameTick(), ctx.r3.u32,
                    ctx.r13.u32, uint32_t(ctx.lr), g_claimedFrames.load());
        if (delayMs && push % 3 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    }
    h3_game_sub_820F83A8(ctx, base);
}
