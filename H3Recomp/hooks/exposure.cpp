// In short: Like an eye, the picture gets used to light and darkness after a moment. At 60 pictures
// per second that went twice as fast; this brings back the right speed.
//
// Auto exposure adaptation at 60 ticks per second (one of MCC's 60 Hz
// content fixes, hooks::ContentFixes(); hooks/tick_rate.h).
//
// sub_8216B4B8 (MCC FUN_1408bdae0) is the camera's auto exposure update: it
// records the scene's target exposure in a 60-entry history and moves the
// current exposure (state + 12) toward it by a fraction per update, the
// adaptation rate (parameters + 12, r28), capped by the distance left times
// a constant. MCC divides the rate by game ticks per 30 Hz tick
// (FUN_14036f2c0). The update runs once per rendered frame, not per tick
// (H3_LOG_EXPOSURE: ~600 updates per 650 ticks at 60 Hz below 60 fps), so
// here the rate is scaled by the game ticks since the previous update over
// ticks per 30 Hz tick (at most 1): MCC's factor when every frame is one
// tick, the original pace when frames take a 30 Hz tick or longer.
//
// Retail loads the rate right after its call to sub_8216BA68 (exposure
// rising, return address kRisingCall) or sub_8244DAB8 (falling,
// kFallingCall); every path to the blend passes one of them. There the rate
// in memory is divided for the rest of the update and put back when
// sub_8216B4B8 returns.
//
// sub_8216BC40 (MCC FUN_1408bdf00, which MCC also divides) blends five more
// exposure values the same way: (1 - rate) * current + rate * target, the
// rate at +12 of its parameters (r3). Both run from sub_8216AE48, once per
// rendered frame, which computes the scale for both.

#include "hooks/tick_rate.h"
#include "config/env.h"
#include "gpu/command_processor.h"
#include "memory.h"

#include <ppc_recomp_shared.h>

#include <algorithm>
#include <cstdio>

namespace
{
    constexpr uint32_t kRisingCall = 0x8216B674;
    constexpr uint32_t kFallingCall = 0x8216B690;
    constexpr uint32_t kParametersRate = 12;  // float, in the parameters (r28)

    // The rate patched during the current update (0: none).
    uint32_t g_patchedRate = 0;
    float g_originalRate = 0.0f;

    // This update's share of a 30 Hz tick (set by sub_8216B4B8's hook).
    float g_rateScale = 1.0f;

    constexpr uint32_t kTlsGameTime = 188;
    constexpr uint32_t kGameTimeTick = 12;

    // The current game tick (game time globals: TLS slot +188, tick at +12),
    // or 0 before the game time exists.
    uint32_t GameTick(const PPCContext& ctx)
    {
        uint32_t gameTime = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kTlsGameTime);
        return gameTime ? uint32_t(h3::GuestRef<uint32_t>(gameTime + kGameTimeTick)) : 0u;
    }

    // Scales this update's blend rate (the parameters in r28, +12) by
    // g_rateScale before the blend that reads it, and remembers the original
    // so the update restores it after; at most once per update.
    void SlowRate(const PPCContext& ctx)
    {
        if (g_patchedRate || g_rateScale >= 1.0f)
            return;
        g_patchedRate = ctx.r28.u32 + kParametersRate;
        auto& rate = h3::GuestRef<float>(g_patchedRate);
        g_originalRate = rate;
        rate = g_originalRate * g_rateScale;
    }
}

PPC_EXTERN_FUNC(h3_game_sub_8216AE48);  // the native behind this hook
// Runs once per rendered frame, around both exposure updates: works out
// this frame's rate scale (ticks since the last frame over ticks per
// 30 Hz tick, at most 1; 1 without the content fixes).
PPC_FUNC(sub_8216AE48)
{
    // How many ticks have passed since the last picture?
    uint32_t tick = GameTick(ctx);
    g_rateScale = 1.0f;
    if (h3::hooks::ContentFixes())
    {
        static uint32_t lastTick = 0;
        uint32_t ticks = tick > lastTick ? tick - lastTick : 1u;
        lastTick = tick;
        // The console had one picture per tick of 1/30 second. With shorter ticks, only do a part of
        // the step
        int perTick = h3::hooks::TicksPerOriginalTick();
        g_rateScale = float(std::min<uint32_t>(ticks, uint32_t(perTick))) / float(perTick);
    }
    h3_game_sub_8216AE48(ctx, base);
}

PPC_EXTERN_FUNC(h3_game_sub_8216B718);  // the native behind this hook
// Finds the brightness the graphics card measured (a texture of one pixel,
// r3 = 42 + which of eight; *r5 = where its number is). In film tests, first
// waits for the frames that measured it: otherwise the game sometimes read an
// older number in a level's first ticks, and the pictures were a tiny bit
// brighter or darker for the next minute.
// H3_LOG_EXPOSURE: writes the number down as the game sees it now, and looks
// once more at the one from the last call. If that has changed since, the
// game had read it before the graphics card was finished.
PPC_FUNC(sub_8216B718)
{
    static const bool log = h3::EnvFlag("H3_LOG_EXPOSURE");
    const uint32_t which = ctx.r3.u32, result = ctx.r5.u32;
    if (h3::hooks::FilmDeterminism())
        h3::gpu::WaitForFramesHandedOver();
    h3_game_sub_8216B718(ctx, base);
    if (!log)
        return;
    static uint32_t lastPlace = 0;
    static uint16_t lastValue = 0;
    if (lastPlace && uint16_t(h3::GuestRef<uint16_t>(lastPlace)) != lastValue)
        fprintf(stderr, "[exposure] tick %u: the last value was read too early: %04X, now %04X\n", GameTick(ctx), lastValue,
                uint16_t(h3::GuestRef<uint16_t>(lastPlace)));
    lastPlace = h3::GuestRef<uint32_t>(result);
    lastValue = lastPlace ? uint16_t(h3::GuestRef<uint16_t>(lastPlace)) : uint16_t(0);
    fprintf(stderr, "[exposure] tick %u: texture %u at %08X measured %04X\n", GameTick(ctx), which, lastPlace, lastValue);
}

PPC_EXTERN_FUNC(h3_game_sub_8216B4B8);  // the native behind this hook
// The auto exposure update (see the top of the file): puts the patched
// rate back when it returns.
PPC_FUNC(sub_8216B4B8)
{
    // Film tests: the first update of a level would use a brightness that was measured before it, in the
    // menu. The state (r4) says at +4 which measurement to use; -1 is none.
    if (h3::hooks::FilmDeterminism())
    {
        constexpr uint32_t kStateMeasurement = 4;
        static uint32_t levels = 0;
        if (const uint32_t loads = h3::hooks::LevelLoads(); loads != levels)
        {
            levels = loads;
            h3::GuestRef<uint32_t>(ctx.r4.u32 + kStateMeasurement) = 0xFFFFFFFF;
        }
    }
    // H3_LOG_EXPOSURE=1 (testing): updates per game tick.
    static const bool log = h3::EnvFlag("H3_LOG_EXPOSURE");
    if (log)
    {
        // Count the calls, and write a line for every 600
        uint32_t tick = GameTick(ctx);
        static uint32_t calls = 0, firstTick = 0;
        if (calls++ == 0 || tick < firstTick)
            firstTick = tick, calls = 1;
        if (calls % 600 == 0)
            fprintf(stderr, "[exposure] %u updates over %u ticks\n", calls, tick - firstTick);
    }
    h3_game_sub_8216B4B8(ctx, base);
    // Put the setting back that we have changed for this call
    if (g_patchedRate)
    {
        h3::GuestRef<float>(g_patchedRate) = g_originalRate;
        g_patchedRate = 0;
    }
}

PPC_EXTERN_FUNC(h3_game_sub_8216BC40);  // the native behind this hook
// The second exposure blend (five more values, rate at r3 + 12): scaled
// for its duration the same way.
PPC_FUNC(sub_8216BC40)
{
    if (g_rateScale >= 1.0f)
    {
        h3_game_sub_8216BC40(ctx, base);
        return;
    }
    auto& rate = h3::GuestRef<float>(ctx.r3.u32 + kParametersRate);
    float original = rate;
    rate = original * g_rateScale;
    h3_game_sub_8216BC40(ctx, base);
    rate = original;
}

PPC_EXTERN_FUNC(h3_game_sub_8216BA68);  // the native behind this hook
// Exposure rising: the rate is loaded right after this call returns to
// kRisingCall, so scale it here.
PPC_FUNC(sub_8216BA68)
{
    if (uint32_t(ctx.lr) == kRisingCall)
        SlowRate(ctx);
    h3_game_sub_8216BA68(ctx, base);
}

PPC_EXTERN_FUNC(h3_game_sub_8244DAB8);  // the native behind this hook
// Exposure falling: the same at kFallingCall.
PPC_FUNC(sub_8244DAB8)
{
    if (uint32_t(ctx.lr) == kFallingCall)
        SlowRate(ctx);
    h3_game_sub_8244DAB8(ctx, base);
}
