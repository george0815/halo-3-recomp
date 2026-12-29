// In short: The console's Halo 3 works out the world 30 times per second, and draws as many
// pictures. This makes it 60 times. It also has what film tests need to be the same in each run.
//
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
#include "kernel/thread.h"
#include "gpu/frame_capture.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
            // H3_TICK_RATE is stronger than the setting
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
    void OnGameTimeInitialize(uint32_t count);   // debug/write_watch.cpp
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
PPC_EXTERN_FUNC(h3_game_sub_821D6F30);  // the native behind this hook
namespace
{
    uint32_t g_gameTimeInits = 0;  // game_time_initialize calls (1: menu, 2: first level)
}
namespace
{
    // The game state's effect messaging queue (TLS 612): a count, 64 bytes
    // of entry states, then kQueueCapacity messages of kQueueEntryBytes.
    constexpr uint32_t kEffectQueueSlot = 612;
    constexpr uint32_t kQueueEntries = 68, kQueueEntryBytes = 92, kQueueCapacity = 512;

    // Film determinism, at a level's first tick and after a revert: free
    // elements (salt 0) of the cosmetic data arrays and of the lists objects
    // are in are zeroed. They keep
    // what they held when freed, the menu's ones with the menu's timing in
    // it: effect seeds, ages, light radii, how far a device in the menu's
    // scene had got (found by playing films with menus of different
    // length). The level load frees the last of them after
    // game_time_initialize, too late for ClearMenuLeftovers. Nothing reads
    // them again: datum_new (sub_820AAE70) zeroes an element it hands out.
    // H3_KEEP_FREE_ELEMENTS=1 (testing): left alone, for comparing with
    // hashes from before this existed.
    void ClearFreeElements(PPCContext& ctx)
    {
        static const bool keep = EnvFlag("H3_KEEP_FREE_ELEMENTS");
        if (keep)
            return;
        uint32_t tls = GuestRef<uint32_t>(ctx.r13.u32);
        // Data array header: maximum count, element bytes, elements.
        constexpr uint32_t kCosmeticSlots[] = {
            12,   // cluster collideable object reference
            16,   // collideable object cluster reference
            24,   // cluster noncollideable object reference
            28,   // noncollideable object cluster reference
            36,   // cluster light reference
            40,   // light cluster reference
            136,  // effect
            200,  // effect event
            232,  // lights
            236,  // effect location
            296,  // device groups
            440,  // effect geometry sample
            460,  // object list header
            476,  // screen_effect
            620,  // list object reference
            692,  // chud widgets
        };
        constexpr uint32_t kMaximumCount = 32, kElementBytes = 36, kElements = 68;
        // An element is free when its salt (the first two bytes) is 0
        for (uint32_t slot : kCosmeticSlots)
        {
            uint32_t array = GuestRef<uint32_t>(tls + slot);
            if (!array)
                continue;
            uint32_t count = GuestRef<uint32_t>(array + kMaximumCount);
            uint32_t bytes = GuestRef<uint32_t>(array + kElementBytes);
            uint32_t element = GuestRef<uint32_t>(array + kElements);
            for (uint32_t i = 0; element && i < count; i++, element += bytes)
                if (uint16_t(GuestRef<uint16_t>(element)) == 0)
                    std::memset(GuestPtr<uint8_t>(element), 0, bytes);
        }
    }

    // The frame of a level's first tick (or a revert's): set in
    // sub_820983E0, read in sub_8212BCE0, both on the main thread.
    bool g_levelFirstFrame = false;

    // Film determinism, in the first frame of a level: each observer's
    // offset from its goal (TLS 716, +912, 52 bytes). The observer update
    // (sub_8212BCE0) works it out again every frame before using it; in
    // this frame it's the jump from where the menu's camera was, which may
    // still have been moving (Tsavo, Sierra 117).
    void ClearObserverOffsets(PPCContext& ctx)
    {
        uint32_t tls = GuestRef<uint32_t>(ctx.r13.u32);
        constexpr uint32_t kObserverSlot = 716;
        constexpr uint32_t kObserverFirst = 4, kObserverBytes = 968, kObservers = 4;
        constexpr uint32_t kOffset = 912, kOffsetBytes = 52;
        if (uint32_t observers = GuestRef<uint32_t>(tls + kObserverSlot))
            for (uint32_t i = 0; i < kObservers; i++)
                std::memset(GuestPtr<uint8_t>(observers + kObserverFirst + i * kObserverBytes + kOffset), 0, kOffsetBytes);
    }

    // Film determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP), at a level's
    // game_time_initialize: game state the level load doesn't reset, which
    // still holds what the menu left (how much the menu did there depends
    // on the host's timing). Only read once the level writes it again, but
    // two replays' states differed word for word.
    //  - The effect messaging queue: old messages past the ones sent since
    //    (effect handles with other salts). Cleared when empty.
    //  - Each observer's (camera's) transition coefficients (TLS 716, 968
    //    bytes per observer from +4; the arrays from +600 to +912, read by
    //    sub_82203950 / sub_82203B00 only while a transition runs).
    //  - The scripted camera's scene time (TLS 140, +4, seconds): the
    //    director update (sub_82290F80) adds each tick to it and only a
    //    scene start (sub_82291948) zeroes it, so a level that doesn't open
    //    with a scene goes on from the menu's (Oddball, Storm, Covenant,
    //    Tsavo; a tick apart in two Oddball replays).
    //  - The scripted camera's ticks left (TLS 140, +20): a camera point's
    //    start (sub_822913F8) sets it, sub_82290F80 counts it down to 0.
    //    The main menu's takes ~4300 ticks, so a film started sooner
    //    (Tsavo, Sierra 117) went on counting (a tick apart in two replays).
    //  - The playing sounds array's next salt (*0x827D1F0C, +64; outside
    //    the game state): it goes up with every sound the menu starts, and
    //    objects and first person weapons keep handles with it. Set to
    //    0xF000, past the menu's (from 0xEF75 on), so no old handle fits a
    //    new sound.
    //  - Free elements of the cosmetic data arrays: ClearFreeElements.
    void ClearMenuLeftovers(PPCContext& ctx)
    {
        uint32_t tls = GuestRef<uint32_t>(ctx.r13.u32);
        // The queue of messages about effects: when it is empty, clear the old ones
        if (uint32_t queue = GuestRef<uint32_t>(tls + kEffectQueueSlot);
            queue && uint32_t(GuestRef<uint32_t>(queue)) == 0)
            std::memset(GuestPtr<uint8_t>(queue + kQueueEntries), 0, kQueueEntryBytes * kQueueCapacity);
        // The four cameras: forget the last change from one view to another
        constexpr uint32_t kObserverSlot = 716;
        constexpr uint32_t kObserverFirst = 4, kObserverBytes = 968, kObservers = 4;
        constexpr uint32_t kTransitionStart = 600, kTransitionEnd = 912;
        if (uint32_t observers = GuestRef<uint32_t>(tls + kObserverSlot))
            for (uint32_t i = 0; i < kObservers; i++)
                std::memset(GuestPtr<uint8_t>(observers + kObserverFirst + i * kObserverBytes + kTransitionStart), 0,
                            kTransitionEnd - kTransitionStart);
        // The camera that scripts can use: no scene, no time left
        constexpr uint32_t kScriptedCameraSlot = 140, kSceneSeconds = 4, kTicksLeft = 20;
        if (uint32_t camera = GuestRef<uint32_t>(tls + kScriptedCameraSlot))
        {
            GuestRef<float>(camera + kSceneSeconds) = 0.0f;
            GuestRef<uint32_t>(camera + kTicksLeft) = 0;
        }
        // New sounds should get the same handles in each run, so begin with the same salt
        constexpr uint32_t kPlayingSounds = 0x827D1F0C, kNextSalt = 64;
        constexpr uint16_t kLevelSalt = 0xF000;
        if (uint32_t sounds = GuestRef<uint32_t>(kPlayingSounds))
            GuestRef<uint16_t>(sounds + kNextSalt) = kLevelSalt;
    }
}

// Effect message queue reset (r3 = the queue): count and entry states to 0.
// The game state's queue (TLS 612) takes messages from several threads, in
// an order that varies from run to run; its old messages stay behind until
// overwritten. In film determinism mode the used entries are zeroed too:
// nothing reads them after the reset.
PPC_EXTERN_FUNC(h3_game_sub_8223CB20);  // the native behind this hook
PPC_FUNC(sub_8223CB20)
{
    const bool film = hooks::FilmDeterminism();
    if (film)
    {
        uint32_t queue = ctx.r3.u32;
        if (queue == uint32_t(GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kEffectQueueSlot)))
        {
            uint32_t used = std::min<uint32_t>(GuestRef<uint32_t>(queue), kQueueCapacity);
            std::memset(GuestPtr<uint8_t>(queue + kQueueEntries), 0, used * kQueueEntryBytes);
        }
    }
    h3_game_sub_8223CB20(ctx, base);
}

// Runs with the configured tick rate in place, and resets the local
// random seed so films replay identically.
PPC_FUNC(sub_821D6F30)
{
    g_gameTimeInits++;
    debug::OnGameTimeInitialize(g_gameTimeInits);
    const bool film = hooks::FilmDeterminism();
    if (film && g_gameTimeInits >= 2)
        ClearMenuLeftovers(ctx);
    WithTickRate(ctx, base, h3_game_sub_821D6F30);
    hooks::ResetLocalRandomSeed();
}

// Game time speed change (f1 = speed).
PPC_EXTERN_FUNC(h3_game_sub_821D7098);  // the native behind this hook
PPC_FUNC(sub_821D7098)
{
    WithTickRate(ctx, base, h3_game_sub_821D7098);
}

// The main loop's real seconds since the last frame (sub_821A8ED8 takes
// it from here; GetTickCount-based): besides game_time_update it drives
// the observer (camera) update (sub_8212BCE0 -> sub_82204940 writes the
// camera position, which is the sound listener's, TLS 716 + 272). With
// H3_LOCKSTEP and H3_AUDIO_LOCKSTEP (film determinism) it returns one
// tick's seconds instead (1/60 s without game time), like game_time_update
// gets: the camera, and so how loud each sound is and when it is dropped
// (sound slot +20, written by sub_820FD418), then doesn't depend on how
// fast the host ran the frames (covenant: camera 0.01 apart by tick 945).
//
// It also keeps the frame's vblank counts in the game state (main_timing,
// TLS 312: +16 now, +24 at the call, +32 the frame's target), from the
// 60 Hz vblank interrupt's count (0x830EA118): how far that had got at a
// tick depended on how long the menus and the load took (Tsavo: 168
// apart). In film determinism mode they're moved onto a vblank count
// that follows the kernel clock (60 per second of its audio time, which
// restarts at each level start), +24 one behind +16 (no wait). The interrupt
// itself stays on the wall clock: this function waits until its count
// passes +16, so the real counts go back in for the call.
//
// This runs before AdvanceLockstep, which rebases the clock at a level
// start or revert: RestampMainTiming then redoes that iteration's stamps,
// which otherwise still held the menu's and the load's time (the only
// words two replays differed in at level tick 0 and after reverts).
namespace
{
    constexpr uint32_t kMainTimingSlot = 312;
    constexpr uint32_t kMillisecondStamp = 8;  // u64, main_timing
    constexpr uint32_t kCountFields[] = { 16, 24, 32 };
    uint64_t g_vblankShift = 0, g_vblankShifted = 0;  // the last shift, and +16 after it
}

PPC_EXTERN_FUNC(h3_game_sub_82088640);  // the native behind this hook
PPC_FUNC(sub_82088640)
{
    const bool lockstep = hooks::FilmDeterminism();
    uint64_t& shift = g_vblankShift;
    uint64_t& shifted = g_vblankShifted;
    // Take away again what we have added after the last call (see below), unless the game has set new
    // numbers meanwhile
    uint32_t timing = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kMainTimingSlot);
    if (lockstep && timing && shift && uint64_t(GuestRef<uint64_t>(timing + 16)) == shifted)
        for (uint32_t field : kCountFields)
            GuestRef<uint64_t>(timing + field) = uint64_t(GuestRef<uint64_t>(timing + field)) - shift;
    shift = 0;
    h3_game_sub_82088640(ctx, base);
    // In film tests a tick is always equally long, however long it really took
    if (lockstep)
    {
        uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
        ctx.f1.f64 = gameTime ? double(float(GuestRef<float>(gameTime + 8))) : double(float(1.0 / 60.0));
        // And the number of the picture comes from the sound's clock, which depends only on what was
        // played
        uint64_t microseconds;
        if (timing && h3::apu::LockstepClock(microseconds))
        {
            shift = microseconds * 60 / 1'000'000 - uint64_t(GuestRef<uint64_t>(timing + 16));
            for (uint32_t field : kCountFields)
                GuestRef<uint64_t>(timing + field) = uint64_t(GuestRef<uint64_t>(timing + field)) + shift;
            shifted = GuestRef<uint64_t>(timing + 16);
            // +24 (the count when the call started) is one behind unless
            // the call waited, which depends on the host's frame times.
            GuestRef<uint64_t>(timing + 24) = shifted - 1;
        }
    }
}

// Milliseconds since boot (the kernel's tick count).
PPC_FUNC_IMPL(__imp__sub_82080608);
namespace
{
    // main_timing's stamps again, from the clock AdvanceLockstep just
    // rebased (see sub_82088640).
    void RestampMainTiming(PPCContext& ctx, uint8_t* base)
    {
        uint32_t timing = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kMainTimingSlot);
        uint64_t microseconds;
        if (!timing || !h3::apu::LockstepClock(microseconds))
            return;
        PPCContext call = ctx;
        __imp__sub_82080608(call, base);
        GuestRef<uint64_t>(timing + kMillisecondStamp) = uint64_t(call.r3.u32);
        // When the last frame ended (sub_82142500), on the menu's clock
        // until this level's first one does.
        constexpr uint32_t kFrameEndStamp = 56;
        GuestRef<uint64_t>(timing + kFrameEndStamp) = uint64_t(call.r3.u32);
        // The interrupt's count behind +16: before the first shift +16
        // itself, after it what the shift was added to (a revert may have
        // put a saved +16 back since).
        uint64_t count = GuestRef<uint64_t>(timing + 16);
        uint64_t real = g_vblankShift ? g_vblankShifted - g_vblankShift : count;
        uint64_t ahead = uint64_t(GuestRef<uint64_t>(timing + 32)) - count;  // the frame's target
        g_vblankShifted = microseconds * 60 / 1'000'000;
        g_vblankShift = g_vblankShifted - real;
        GuestRef<uint64_t>(timing + 16) = g_vblankShifted;
        GuestRef<uint64_t>(timing + 24) = g_vblankShifted - 1;
        GuestRef<uint64_t>(timing + 32) = g_vblankShifted + ahead;
    }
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

namespace
{
    // The volumes of the 54 sound groups (TLS 552) also fade in with the
    // sound clock's milliseconds. A level load sets them to 0 and starts
    // the fade, and the sound updates that run while it still loads (none,
    // or 130 ms of them) moved it on by a different amount each time: quiet
    // looping sounds then started a few ticks earlier or later (Oddball,
    // level tick 44, 45 or 51), and drew other cosmetic random numbers.
    // So the fades wait from the load until the clock has started over.
    std::atomic<bool> g_groupFadesWait{ false };

    // The sound system's clock (its globals, *0x827D1F10, outside the game
    // state) after AdvanceLockstep moved the kernel clock. Its update
    // (sub_821A39E8) adds the milliseconds since the last one (+164) to its
    // running time (+168), and steps the fade-in a level starts with (+616,
    // volume 0 to 1 in a second) by them. A level load starts both over,
    // before or after the clock moves depending on how long the load's
    // reads took: before, the move (minutes) ended the fade at once, so
    // quiet looping sounds started right away, not up to 50 ticks later,
    // with other cosmetic draws each tick (Oddball, level tick 1; seen with
    // H3_NO_FONT_WAIT=1 every time, without it about one run in eight).
    // Now the move never counts as time, and at a level start (not a
    // revert) the running time and the fade always start from 0.
    void RestartSoundClock(PPCContext& ctx, uint8_t* base)
    {
        g_groupFadesWait = false;
        constexpr uint32_t kSoundGlobals = 0x827D1F10;
        constexpr uint32_t kLastUpdate = 164, kRunningTime = 168, kStepSeconds = 608, kStartFade = 616;
        uint32_t sound = GuestRef<uint32_t>(kSoundGlobals);
        if (!sound)
            return;
        uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
        // A level begins in tick 0. In any other tick, the player has gone back to a checkpoint
        bool levelStart = gameTime && uint32_t(GuestRef<uint32_t>(gameTime + 12)) == 0;
        // Ask for the time (sub_82080608), with a copy of the registers
        PPCContext call = ctx;
        __imp__sub_82080608(call, base);
        fprintf(stderr, "[tickrate] sound clock at the level start (%s): last update %u, now %u, running time %u, fade %g\n",
                levelStart ? "start" : "revert", uint32_t(GuestRef<uint32_t>(sound + kLastUpdate)), call.r3.u32,
                uint32_t(GuestRef<uint32_t>(sound + kRunningTime)), double(float(GuestRef<float>(sound + kStartFade))));
        // The last update was just now
        GuestRef<uint32_t>(sound + kLastUpdate) = call.r3.u32;
        if (levelStart)
        {
            GuestRef<uint32_t>(sound + kRunningTime) = 0;
            GuestRef<float>(sound + kStartFade) = 0.0f;
            // The length of the last step, too: the first update may use it
            // again before it has measured a new one, and that would be the
            // menu's (when no update ran during the load)
            GuestRef<float>(sound + kStepSeconds) = 0.0f;
        }
    }
}

bool h3::hooks::FilmDeterminism()
{
    static const bool on = EnvFlag("H3_LOCKSTEP") && EnvFlag("H3_AUDIO_LOCKSTEP");
    return on;
}

// A level load sets the volumes of the sound groups to 0 (54 records of 68
// bytes): from here on their fades wait (g_groupFadesWait).
PPC_EXTERN_FUNC(h3_game_sub_821FAFE8);  // the native behind this hook
PPC_FUNC(sub_821FAFE8)
{
    h3_game_sub_821FAFE8(ctx, base);
    if (h3::hooks::FilmDeterminism())
        g_groupFadesWait = true;
}

// The sound update (sub_82137470) comes through here (by sub_8208E208, "is the
// storage idle?") just before it reads how many seconds to move the group fades on
// by (sound globals +608). With 0 seconds they stay as they are. The wait ends
// in RestartSoundClock, which every level start reaches.
PPC_EXTERN_FUNC(h3_game_sub_8208E2A8);  // the native behind this hook
PPC_FUNC(sub_8208E2A8)
{
    h3_game_sub_8208E2A8(ctx, base);
    uint32_t sound = GuestRef<uint32_t>(0x827D1F10u);
    if (g_groupFadesWait && sound)
        GuestRef<float>(sound + 608) = 0.0f;
}

uint32_t h3::hooks::CurrentGameTick()
{
    uint32_t gameTime = g_gameTimeGlobals.load(std::memory_order_relaxed);
    return gameTime ? uint32_t(GuestRef<uint32_t>(gameTime + 12)) : 0u;
}

// Observer update (f1 = seconds), once per frame: see ClearObserverOffsets.
PPC_EXTERN_FUNC(h3_game_sub_8212BCE0);  // the native behind this hook
PPC_FUNC(sub_8212BCE0)
{
    h3_game_sub_8212BCE0(ctx, base);
    if (g_levelFirstFrame)
        ClearObserverOffsets(ctx);
}

PPC_EXTERN_FUNC(h3_game_sub_820983E0);  // the native behind this hook
// game_time_update (see above).
PPC_FUNC(sub_820983E0)
{
    // Film determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP): the main thread's
    // unused stack (below the stack pointer) is zeroed once per main loop
    // iteration. The game reads stack it never wrote: each effect message
    // (sub_8223CB78) is copied whole, 92 bytes, from a buffer its caller
    // fills only partly, and the rest was whatever earlier calls left
    // there, which varies with the host's timing (waits, real-time
    // branches). Zeroed here, that rest comes only from this iteration's
    // calls (Tsavo: the effect messaging queue, TLS 612).
    {
        const bool scrub = hooks::FilmDeterminism();
        if (scrub)
        {
            // The stack goes down to this address; everything below r1 isn't in use
            uint32_t limit = kernel::CurrentThread()->stackLimit;
            if (limit && limit < ctx.r1.u32)
                std::memset(base + limit, 0, ctx.r1.u32 - limit);
        }
    }
    hooks::WaitForLeafUpdate();
    // For tests: make each picture take longer
    static const uint32_t delayMs = EnvNumber("H3_FRAME_DELAY_MS");
    g_gameTimeGlobals.store(GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot), std::memory_order_relaxed);
    if (delayMs)
        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    // In film tests exactly so many ticks for each picture, instead of as many as time has passed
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
            bool rebased = h3::apu::AdvanceLockstep((lockstep || lockstepTicks) && !gameTime ? 1.0 / 60.0 : ctx.f1.f64, gameTime != 0,
                                                    gameTime ? uint32_t(GuestRef<uint32_t>(gameTime + 12)) : 0u);
            g_levelFirstFrame = rebased && hooks::FilmDeterminism();
            if (g_levelFirstFrame)
            {
                RestampMainTiming(ctx, base);
                RestartSoundClock(ctx, base);
                ClearFreeElements(ctx);
            }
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
    // H3_LOG_LOCAL_SEED=1 (debugging, determinism): the cosmetic ("local")
    // random seed (0x827E3648, hooks/random_seed.cpp) before each frame's
    // ticks, with the game tick, as [localseed] lines.
    static const bool logLocalSeed = EnvFlag("H3_LOG_LOCAL_SEED");
    if (logLocalSeed)
    {
        uint32_t gameTime = GuestRef<uint32_t>(uint32_t(GuestRef<uint32_t>(ctx.r13.u32)) + kGameTimeSlot);
        fprintf(stderr, "[localseed] tick %u seed %08X\n", gameTime ? uint32_t(GuestRef<uint32_t>(gameTime + 12)) : 0u,
                uint32_t(GuestRef<uint32_t>(0x827E3648u)));
    }
    h3_game_sub_820983E0(ctx, base);

    // H3_CAPTURE_LEVEL_TICK=<n>[,<n>...] (testing): an F9 capture (F10
    // with H3_CAPTURE_DEEP) once the first level's game time reaches each
    // tick n (ascending). Frame numbers drift by hundreds between live runs
    // (menu and load timing); this counts from the level's own start.
    // For tests: the ticks in which to save a picture (numbers with commas between them)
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
