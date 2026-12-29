// In short: For finding faults: writes down whenever an effect (an explosion, sparks, smoke)
// begins.
//
// H3_LOG_EFFECT_STARTS=1 (debugging, determinism): each call of
// sub_82234688 (an effect's (re)start: draws its random +0x84 from the
// cosmetic seed, then starts its events) with the thread, game tick, the
// effect index (r3), the caller and the effect's definition word (+8), as
// [effect] lines. Crow's Nest: effects started a tick apart between two
// replays split the cosmetic seed (2026-12-15).

#include <ppc_recomp_shared.h>

#include "config/env.h"
#include "hooks/tick_rate.h"
#include "kernel/thread.h"
#include "memory.h"

#include <cstdint>
#include <cstdio>

namespace
{
    constexpr uint32_t kEffectSlot = 136;  // TLS: "effect" data array
    constexpr uint32_t kEffectBytes = 156;
}

PPC_EXTERN_FUNC(h3_game_sub_82234688);  // the native behind this hook
PPC_FUNC(sub_82234688)
{
    static const bool log = h3::EnvFlag("H3_LOG_EFFECT_STARTS");
    if (log)
    {
        // Where the effect's data is: 156 bytes for each, in the array that the thread's list names
        uint32_t tls = h3::GuestRef<uint32_t>(ctx.r13.u32);
        uint32_t array = h3::GuestRef<uint32_t>(tls + kEffectSlot);
        uint32_t index = ctx.r3.u32 & 0xFFFF;
        uint32_t effect = array ? uint32_t(h3::GuestRef<uint32_t>(array + 68)) + index * kEffectBytes : 0;
        fprintf(stderr, "[effect] thread %08X tick %u effect %08X lr %08X def %08X\n", h3::kernel::CurrentThread()->kthread,
                h3::hooks::CurrentGameTick(), ctx.r3.u32, uint32_t(ctx.lr),
                effect ? uint32_t(h3::GuestRef<uint32_t>(effect + 8)) : 0u);
    }
    h3_game_sub_82234688(ctx, base);
}

// The effect creation function that starts them (sub_820F6DD8; lr
// 820F7568 in the [effect] lines): its caller and first arguments, as
// [effectnew] lines (same switch).
PPC_EXTERN_FUNC(h3_game_sub_820F6DD8);  // the native behind this hook
PPC_FUNC(sub_820F6DD8)
{
    static const bool log = h3::EnvFlag("H3_LOG_EFFECT_STARTS");
    if (log)
        fprintf(stderr, "[effectnew] thread %08X tick %u lr %08X r3 %08X r4 %08X r5 %08X r6 %08X\n",
                h3::kernel::CurrentThread()->kthread, h3::hooks::CurrentGameTick(), uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32,
                ctx.r5.u32, ctx.r6.u32);
    h3_game_sub_820F6DD8(ctx, base);
}

// InterlockedPushEntrySList (sub_8259F9E0, r3 = list head): pushes onto
// the queue of effect requests that sub_82116310 turns into effects each
// tick (head 0x82A33F60), as [effectpush] lines (same switch): which thread
// queues them, and when.
PPC_FUNC_IMPL(__imp__sub_8259F9E0);
PPC_FUNC(sub_8259F9E0)
{
    constexpr uint32_t kEffectRequests = 0x82A33F60;
    static const bool log = h3::EnvFlag("H3_LOG_EFFECT_STARTS");
    if (log && ctx.r3.u32 == kEffectRequests)
        fprintf(stderr, "[effectpush] thread %08X tick %u lr %08X entry %08X\n", h3::kernel::CurrentThread()->kthread,
                h3::hooks::CurrentGameTick(), uint32_t(ctx.lr), ctx.r4.u32);
    __imp__sub_8259F9E0(ctx, base);
}
