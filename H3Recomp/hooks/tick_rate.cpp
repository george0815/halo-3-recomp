// Frame rate unlock (settings.ini [video] frame_rate = 60, or H3_TICK_RATE):
// runs Halo 3's game simulation at another tick rate.
//
// Halo 3 renders one frame per game tick, and its tick rate isn't baked in:
// game_time_globals (TLS slot 188; layout as ElDorito's GameTimeGlobals)
// holds it, and the engine reads ticks per second (+4, u16) and seconds per
// tick (+8, float) from there in hundreds of places. The rate comes from
// game options (TLS slot 128, +22: the game tick rate, 30), copied in by
//
//   sub_821D6F30  game_time_initialize: clears the globals, sets the rate,
//                 seconds per tick = 1 / rate, speed (+16) = 1
//   sub_821D7098  game time speed change: rate and seconds per tick scaled
//                 by the new speed
//
// Both hooks below substitute the configured rate for the game option while
// the original runs, then put the option back, so nothing else (saved
// films, network options) sees a changed value. Setting the rate mid-run
// showed the menu and gameplay at 60 fps; Halo 3 shipped at 30, so content
// tuned per tick rather than per second may misbehave at 60.

#include <ppc_recomp_shared.h>

#include "hooks/tick_rate.h"
#include "hooks/random_seed.h"
#include "apu/audio_system.h"
#include "config/env.h"
#include "config/settings.h"
#include "memory.h"
#include "gpu/frame_capture.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <ctime>
#include <thread>
#include <vector>

using namespace h3;

namespace
{
    // Game options: the pointer in TLS slot kGameOptionsSlot (a byte offset
    // into the thread's TLS array, which r13 + 0 points to), its game tick
    // rate (s16) at kTickRateOffset.
    constexpr uint32_t kGameOptionsSlot = 128;
    constexpr uint32_t kTickRateOffset = 22;

    // The tick rate to run at: H3_TICK_RATE, else settings.ini; 0 = the
    // game's own (nothing to change).
    int ConfiguredTickRate()
    {
        static const int rate = [] {
            int value = int(EnvNumber("H3_TICK_RATE"));
            if (!value)
                value = config::Active().video.frameRate;
            if (value == config::kOriginalTickRate || value <= 0)
                return 0;
            fprintf(stderr, "[hooks] game tick rate %d\n", value);
            return value;
        }();
        return rate;
    }

    // TLS slot of game_time_globals, and the globals last initialized (for
    // H3_LOG_TICK_RATE).
    constexpr uint32_t kGameTimeSlot = 188;
    uint32_t g_gameTime = 0;
}

namespace h3::debug
{
    void ProvideWatchAddress(uint32_t address);  // debug/write_watch.cpp
}

namespace
{
    // Runs original(ctx, base) with the game options' tick rate replaced by
    // the configured one.
    template <typename F>
    void WithTickRate(PPCContext& ctx, uint8_t* base, F&& original)
    {
        // H3_TICK_RATE_SKIP=<n> (testing): leave the first n calls at the
        // game's rate, e.g. 1 = menus at 30 and levels at the new rate (so
        // frame-timed H3_INPUT_SCRIPT menu navigation still works).
        static const uint32_t skip = EnvNumber("H3_TICK_RATE_SKIP");
        static uint32_t calls = 0;
        int rate = calls++ < skip ? 0 : ConfiguredTickRate();
        uint32_t options = 0;
        if (rate)
        {
            uint32_t tls = GuestRef<uint32_t>(ctx.r13.u32);
            options = GuestRef<uint32_t>(tls + kGameOptionsSlot);
        }
        g_gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
        // H3_WATCH_WRITES with address 0: watch this game time (debugging).
        debug::ProvideWatchAddress(g_gameTime);
        if (!options)
        {
            original(ctx, base);
            return;
        }
        uint32_t field = options + kTickRateOffset;
        int16_t saved = int16_t(GuestRef<int16_t>(field));
        GuestRef<int16_t>(field) = int16_t(rate);
        original(ctx, base);
        GuestRef<int16_t>(field) = saved;
    }
}

// game_time_initialize (a level or the menu starts).
PPC_FUNC_IMPL(__imp__sub_821D6F30);
namespace
{
    uint32_t g_gameTimeInits = 0;  // game_time_initialize calls (1: menu, 2: first level)
}
// Runs with the configured tick rate in place, and resets the local
// random seed so films replay identically.
PPC_FUNC(sub_821D6F30)
{
    g_gameTimeInits++;
    WithTickRate(ctx, base, __imp__sub_821D6F30);
    hooks::ResetLocalRandomSeed();
}

// Game time speed change (f1 = speed).
PPC_FUNC_IMPL(__imp__sub_821D7098);
PPC_FUNC(sub_821D7098)
{
    WithTickRate(ctx, base, __imp__sub_821D7098);
}

// game_time_update (f1 = real seconds since the last frame; once per main
// loop iteration): adds the time to the leftover at +0x14 and runs as many
// whole ticks as fit, so frames and ticks drift apart with real timing
// (103 ticks in 100 frames at 60/60). Per-frame work (the local random
// seed, HUD histories) then differs between two replays of a film.
// H3_LOCKSTEP=1 (testing) passes exactly one tick's time instead: one tick
// per frame, the game running as fast as frames finish (vsync permitting);
// H3_LOCKSTEP_TICKS=<n> passes n ticks' time (n ticks per frame).
// H3_FRAME_DELAY_MS=<n> (testing) sleeps n ms per main loop iteration: a
// slow machine's frames, several game ticks each.
static std::atomic<uint32_t> g_captureRequestTick{ 0 };
// game time globals of the main thread (for CurrentGameTick).
static std::atomic<uint32_t> g_gameTimeGlobals{ 0 };

uint32_t h3::hooks::CurrentGameTick()
{
    uint32_t gameTime = g_gameTimeGlobals.load(std::memory_order_relaxed);
    return gameTime ? uint32_t(GuestRef<uint32_t>(gameTime + 12)) : 0u;
}

PPC_FUNC_IMPL(__imp__sub_820983E0);
// game_time_update (see above).
PPC_FUNC(sub_820983E0)
{
    static const uint32_t delayMs = EnvNumber("H3_FRAME_DELAY_MS");
    g_gameTimeGlobals.store(GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot), std::memory_order_relaxed);
    if (delayMs)
        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    static const bool lockstep = EnvFlag("H3_LOCKSTEP");
    static const uint32_t lockstepTicks = EnvNumber("H3_LOCKSTEP_TICKS");
    if (lockstep || lockstepTicks)
    {
        uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
        if (gameTime)
            ctx.f1.f64 = float(GuestRef<float>(gameTime + 8)) * float(lockstepTicks ? lockstepTicks : 1);  // seconds per tick
    }
    // H3_AUDIO_LOCKSTEP=1 (testing, with H3_LOCKSTEP): audio advances by
    // this frame's game time before its ticks run (apu/audio_system.cpp);
    // 1/60 s for a frame without game time (menus) when locked.
    {
        static const bool audioLockstep = EnvFlag("H3_AUDIO_LOCKSTEP");
        if (audioLockstep)
        {
            uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
            h3::apu::AdvanceLockstep((lockstep || lockstepTicks) && !gameTime ? 1.0 / 60.0 : ctx.f1.f64);
        }
    }
    // H3_CAPTURE_HOLD_TICKS=1 (testing, with H3_CAPTURE_LEVEL_TICK): after
    // a capture request the game gets one more tick (the frame needs it),
    // then waits here until that frame is captured: a capture stalls the
    // renderer for seconds while this thread would run on, so a list of
    // consecutive ticks would otherwise all land on one frame. Gives up
    // after 60 s.
    static const bool holdTicks = EnvFlag("H3_CAPTURE_HOLD_TICKS");
    if (holdTicks && h3::gpu::capture::Busy())
    {
        uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
        uint32_t tick = gameTime ? uint32_t(GuestRef<uint32_t>(gameTime + 12)) : 0u;
        for (int waited = 0; tick > g_captureRequestTick && h3::gpu::capture::Busy() && waited < 60000; waited++)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    __imp__sub_820983E0(ctx, base);

    // H3_CAPTURE_LEVEL_TICK=<n>[,<n>...] (testing): an F9 capture (F10
    // with H3_CAPTURE_DEEP) once the first level's game time reaches each
    // tick n (ascending). Frame numbers drift by hundreds between live runs
    // (menu and load timing); this counts from the level's own start.
    static const std::vector<uint32_t> captureTicks = [] {
        std::vector<uint32_t> ticks;
        if (const char* text = EnvString("H3_CAPTURE_LEVEL_TICK"))
            for (const char* p = text; *p;)
            {
                char* end;
                uint32_t value = uint32_t(strtoul(p, &end, 10));
                if (end == p)
                    break;
                if (value)
                    ticks.push_back(value);
                p = *end == ',' ? end + 1 : end;
            }
        return ticks;
    }();
    // H3_LOG_TICKS=1 (testing): the game tick and wall-clock time at each
    // call, to map snapshot files (by modification time) to ticks.
    static const bool logTicks = EnvFlag("H3_LOG_TICKS");
    if (logTicks)
    {
        uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
        double now = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        fprintf(stderr, "[tick] %u wall %.4f\n", gameTime ? uint32_t(GuestRef<uint32_t>(gameTime + 12)) : 0u, now);
    }
    static size_t nextCapture = 0;
    static bool armed = false;
    if (nextCapture < captureTicks.size() && g_gameTimeInits >= 2)
    {
        uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
        uint32_t tick = gameTime ? uint32_t(GuestRef<uint32_t>(gameTime + 12)) : 0u;
        // Armed by a tick below the first target first: right after
        // initialization the field isn't a tick count yet.
        if (gameTime && tick < captureTicks[0])
            armed = true;
        if (gameTime && armed && tick >= captureTicks[nextCapture])
        {
            while (nextCapture < captureTicks.size() && tick >= captureTicks[nextCapture])
                nextCapture++;
            fprintf(stderr, "[hooks] capture at level tick %u\n", tick);
            h3::gpu::capture::RequestCapture(EnvFlag("H3_CAPTURE_DEEP"));
            g_captureRequestTick = tick;
        }
    }
}

// D3D's swap interrupt (the GPU reached a Swap): r3 = the swap's flags,
// bits 8-11 the present interval in vblanks. The swap is released (the
// front buffer flipped, the ring let past its wait) once the vblank count
// reaches the last swap's plus the interval; Halo 3 asks for 1, so a frame
// that misses one vblank waits for the next and 17-33 ms frames all become
// 33 ms ones. With the tick rate raised, the interval goes to 0: the swap
// is released at once, and frames present as fast as they finish (the
// window's own vsync still paces what is shown). Halo 3 runs as many ticks
// per frame as real time demands, so the game's speed doesn't change.
// H3_PRESENT_INTERVAL=<n> sets the interval explicitly (to compare).
PPC_FUNC_IMPL(__imp__sub_825A95B8);
PPC_FUNC(sub_825A95B8)
{
    constexpr uint32_t kIntervalShift = 8;
    constexpr uint32_t kIntervalMask = 0xFu << kIntervalShift;
    static const int interval = [] {
        const char* value = EnvString("H3_PRESENT_INTERVAL");
        if (value)
            return int(strtol(value, nullptr, 0)) & 0xF;
        return ConfiguredTickRate() ? 0 : -1;  // -1: the game's own
    }();
    if (interval >= 0)
        ctx.r3.u64 = (ctx.r3.u32 & ~kIntervalMask) | (uint32_t(interval) << kIntervalShift);
    __imp__sub_825A95B8(ctx, base);
}

namespace h3::hooks
{
    // The configured tick rate, or 30.
    int GameTickRate()
    {
        int rate = ConfiguredTickRate();
        return rate ? rate : config::kOriginalTickRate;
    }

    // 2 at 60 Hz: how many ticks one original tick spans.
    int TicksPerOriginalTick()
    {
        return std::max(1, GameTickRate() / config::kOriginalTickRate);
    }

    // Decided once: on at 60 Hz unless H3_NO_60HZ_FIXES is set.
    bool ContentFixes()
    {
        static const bool enabled = [] {
            bool on = ConfiguredTickRate() != 0 && !EnvFlag("H3_NO_60HZ_FIXES");
            if (ConfiguredTickRate())
                fprintf(stderr, "[hooks] 60 Hz content fixes %s\n", on ? "on" : "off (H3_NO_60HZ_FIXES)");
            return on;
        }();
        return enabled;
    }

    // H3_LOG_TICK_RATE=1: log game_time_globals every few seconds (called
    // once per presented frame).
    void LogTickRate()
    {
        static const bool enabled = EnvFlag("H3_LOG_TICK_RATE");
        static uint32_t frames = 0;
        constexpr uint32_t kInterval = 300;
        if (!enabled || !g_gameTime || ++frames % kInterval != 0)
            return;
        float secondsPerTick = GuestRef<float>(g_gameTime + 8);
        fprintf(stderr, "[hooks] game time %08X: %u ticks/s, %g s/tick, tick %u, speed %g\n", g_gameTime,
            uint32_t(GuestRef<uint16_t>(g_gameTime + 4)), secondsPerTick, uint32_t(GuestRef<uint32_t>(g_gameTime + 12)),
            float(GuestRef<float>(g_gameTime + 16)));
    }
}


// HaloScript game_reverted (sub_822D7BB0; r4 = the script thread): true
// while the game time tick equals the tick the last game state load
// restored (kRevertTickAddress). Cinematic skips depend on it: the
// level script saves the game when a cutscene starts, and the end (or a
// skip) reverts to that save; the script, back where it saved, asks
// game_reverted and moves past the cutscene. Its check polls once per
// script period, which seems to scale with the tick rate: at 60 ticks it
// first ran a tick after the revert tick, got false and replayed the
// cutscene forever (The Ark's intro). So the revert counts for the ticks
// one original 30 Hz tick spans: exactly the original at 30.
namespace
{
    constexpr uint32_t kRevertTickAddress = 0x828C4A50 + 0x1F35C;  // main game globals + 0x1F35C
    // HaloScript returns a boolean as the high byte of the value word.
    constexpr uint32_t kScriptTrue = 0x01000000;
}
PPC_FUNC_IMPL(__imp__sub_820AB8A0);  // script function return (r3 thread, r4 value)
PPC_FUNC_IMPL(__imp__sub_822D7BB0);
// game_reverted (see above): true for the whole original tick after a
// revert, not just its first 60 Hz tick.
PPC_FUNC(sub_822D7BB0)
{
    uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
    uint32_t tick = GuestRef<uint32_t>(gameTime + 12);
    uint32_t revertTick = GuestRef<uint32_t>(kRevertTickAddress);
    uint32_t window = uint32_t(h3::hooks::TicksPerOriginalTick());
    bool reverted = tick - revertTick < window;  // unsigned: ticks before the revert don't count
    static const bool log = EnvFlag("H3_LOG_TICK_RATE");
    if (log)
        fprintf(stderr, "[hooks] game_reverted: tick %u, revert tick %u -> %d\n", tick, revertTick, reverted);
    ctx.r3.u64 = ctx.r4.u64;
    ctx.r4.u64 = reverted ? kScriptTrue : 0;
    sub_820AB8A0(ctx, base);
}
