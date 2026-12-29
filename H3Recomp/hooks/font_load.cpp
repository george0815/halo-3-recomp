// In short: Letters are loaded from the disk when they are first needed, and a message waits for
// them. In film tests the game waits here for the disk, so that a message always appears in the
// same tick.
//
// Font page loads (film determinism).
//
// The font cache reads the font package's 32 KB pages from disk in the
// background (sub_821F1FA8 finds or starts a page's load, sub_821F2208
// starts / polls it). A multiplayer HUD message (sub_82135258) waits until
// every letter of its text is loaded, then stores the game tick: how long
// the host's disk took got into the game state. One of 12 Oddball runs had
// it a tick late (dump +2FD0A0, 2026-12-16).
//
// Film determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP): each page is waited
// for, with the game's own flag for that (bit 0 of sub_821F1FA8's r4; bit 1
// lets it start a load).
//
// Testing: H3_DELAY_FONT_LOAD_MS=<n> makes each page load take at least n
// ms; H3_NO_FONT_WAIT=1 turns the wait off.

#include <ppc_recomp_shared.h>

#include "config/env.h"
#include "hooks/tick_rate.h"
#include "memory.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <thread>

PPC_EXTERN_FUNC(h3_game_sub_821F1FA8);  // the native behind this hook
PPC_FUNC(sub_821F1FA8)
{
    static const bool wait = h3::hooks::FilmDeterminism() && !h3::EnvFlag("H3_NO_FONT_WAIT");
    if (wait)
        ctx.r4.u32 |= 1;
    h3_game_sub_821F1FA8(ctx, base);
}

// r3 (bool) = wait for the load, r4 = the page slot.
PPC_EXTERN_FUNC(h3_game_sub_821F2208);  // the native behind this hook
PPC_FUNC(sub_821F2208)
{
    static const uint32_t delayMs = h3::EnvNumber("H3_DELAY_FONT_LOAD_MS");
    constexpr uint32_t kRequest = 16;  // the read in progress, -1 for none
    const uint32_t slot = ctx.r4.u32;
    if (!delayMs)
    {
        h3_game_sub_821F2208(ctx, base);
        return;
    }

    using Clock = std::chrono::steady_clock;
    static std::mutex mutex;
    static std::map<uint32_t, Clock::time_point> started;  // by slot
    auto pending = [&] { return uint32_t(h3::GuestRef<uint32_t>(slot + kRequest)) != 0xFFFFFFFF; };
    const bool block = ctx.r3.u8 != 0;
    if (!pending())
    {
        // Starts the load; with r3 set it also finishes it.
        if (block)
            std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
        h3_game_sub_821F2208(ctx, base);
        // Note when it began
        std::lock_guard lock(mutex);
        started[slot] = Clock::now();
        return;
    }
    // For the test: act as if it weren't ready before that time
    Clock::time_point ready;
    {
        std::lock_guard lock(mutex);
        ready = started[slot] + std::chrono::milliseconds(delayMs);
    }
    if (Clock::now() < ready)
    {
        if (!block)
            return;  // not done yet
        std::this_thread::sleep_until(ready);
    }
    h3_game_sub_821F2208(ctx, base);
}
