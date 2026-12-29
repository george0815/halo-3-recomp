// In short: When a film is played twice, everything should be the same both times. The wind took
// random numbers depending on how fast the PC was drawing. In film tests this makes it independent
// of that.
//
// Cloth wind (film determinism).
//
// The wind sample sub_82369938 (main thread: the leaf systems' update
// sub_8236B208 and the cloth update via sub_82369CC0, once per game tick
// each; Tsavo has no active cloth, its draws all come from the leaves)
// draws two cosmetic random numbers only when the render frame counter
// (0x8273A188) has moved past the frame it last drew on (0x8319A47C, used by
// sub_82369938 only). That counter is bumped by the render step
// sub_82142558, which the RENDER thread runs (sub_821A8500's frame loop ->
// sub_821A8480) as it consumes the frames the main thread queued. So
// whether a tick's wind draws depends on how far the render thread has got:
// two Tsavo replays had the local seed two draws apart from a tick that
// moved between pairs (14705, 20223, 24906, 25804, 26215, 26959; det7-det9
// whole-level seed traces and [renderstep] logs, 2026-12-14).
//
// Film determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP): the first wind sample
// of each game tick draws (whichever caller), later ones in the same tick
// don't (as with one rendered frame per tick), by setting the last-drawn frame before the call
// so the counter compares above it (or not) whatever the render thread did.
//
// H3_LOG_RENDER_STEP=1 (debugging, determinism): each call of the render
// step's wrapper sub_821A8480 (calls sub_82142558 only when r3 != 0 and the
// word at 0x830E9FD4 equals TLS 116), of the cloth update sub_82126CE0 and
// of the wind sample, with the thread, game tick and frame counter, as
// [renderstep] lines.

#include <ppc_recomp_shared.h>

#include "config/env.h"
#include "hooks/tick_rate.h"
#include "kernel/thread.h"
#include "memory.h"

#include <cstdint>
#include <cstdio>

namespace
{
    constexpr uint32_t kFrameCounter = 0x8273A188;   // bumped by sub_82142558 (render thread)
    constexpr uint32_t kRenderOwner = 0x830E9FD4;    // sub_821A8480 compares it with TLS 116
    constexpr uint32_t kWindLastFrame = 0x8319A47C;  // sub_82369938: frame it last drew on
    constexpr uint32_t kGameTimeSlot = 188;          // TLS: game time globals (+12 = tick)

    bool LogRenderStep()
    {
        static const bool on = h3::EnvFlag("H3_LOG_RENDER_STEP");
        return on;
    }

    uint32_t GameTick(const PPCContext& ctx)
    {
        uint32_t tls = h3::GuestRef<uint32_t>(ctx.r13.u32);
        uint32_t gameTime = h3::GuestRef<uint32_t>(tls + kGameTimeSlot);
        return gameTime ? uint32_t(h3::GuestRef<uint32_t>(gameTime + 12)) : 0u;
    }
}

// Wind sample (sub_82369938): called by the cloth update (sub_82369CC0)
// and the leaf systems' update (sub_8236B208, main thread, from
// sub_82126DB8); in Tsavo only the leaves reach it (no active cloth).
PPC_EXTERN_FUNC(h3_game_sub_82369938);  // the native behind this hook
PPC_FUNC(sub_82369938)
{
    if (h3::hooks::FilmDeterminism())
    {
        static uint32_t lastTick = ~0u;
        const uint32_t tick = GameTick(ctx);
        // The game compares signed: counter > last.
        h3::GuestRef<uint32_t>(kWindLastFrame) = tick != lastTick ? 0x80000000u : 0x7FFFFFFFu;
        lastTick = tick;
    }
    if (LogRenderStep())
        fprintf(stderr, "[renderstep] wind thread %08X tick %u lr %08X frame %u\n", h3::kernel::CurrentThread()->kthread,
                GameTick(ctx), uint32_t(ctx.lr), uint32_t(h3::GuestRef<uint32_t>(kFrameCounter)));
    h3_game_sub_82369938(ctx, base);
}

PPC_EXTERN_FUNC(h3_game_sub_821A8480);  // the native behind this hook
PPC_FUNC(sub_821A8480)
{
    // Only for the log: which thread draws, and what the picture's number is
    if (LogRenderStep())
    {
        uint32_t tls = h3::GuestRef<uint32_t>(ctx.r13.u32);
        fprintf(stderr, "[renderstep] wrap thread %08X tick %u lr %08X r3 %u owner %08X tls116 %08X frame %u\n",
                h3::kernel::CurrentThread()->kthread, h3::hooks::CurrentGameTick(), uint32_t(ctx.lr), ctx.r3.u32 & 0xFF,
                uint32_t(h3::GuestRef<uint32_t>(kRenderOwner)), uint32_t(h3::GuestRef<uint32_t>(tls + 116)),
                uint32_t(h3::GuestRef<uint32_t>(kFrameCounter)));
    }
    h3_game_sub_821A8480(ctx, base);
}

PPC_EXTERN_FUNC(h3_game_sub_82126CE0);  // the native behind this hook
PPC_FUNC(sub_82126CE0)
{
    // The same for cloth
    if (LogRenderStep())
        fprintf(stderr, "[renderstep] cloth thread %08X tick %u lr %08X frame %u windlast %u\n",
                h3::kernel::CurrentThread()->kthread, GameTick(ctx), uint32_t(ctx.lr),
                uint32_t(h3::GuestRef<uint32_t>(kFrameCounter)), uint32_t(h3::GuestRef<uint32_t>(kWindLastFrame)));
    h3_game_sub_82126CE0(ctx, base);
}
