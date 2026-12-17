// The stack stores of a recompiled function's prologue (docs/ROADMAP.md
// 6.2, cseries), for H3_REPLACE_STORES bodies whose originals have a
// frame: what they leave below the caller's stack pointer is recorded like
// any other store, so a native leaves the same stale stack behind.

#pragma once

#include "cseries/store_overlay.h"

#include <ppc_recomp_shared.h>

#include <cstdint>

namespace h3::native::cseries
{
    // A 64-bit store (std), high word first.
    inline void Store64(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // rN .. r31 at -8 x (33 - N) .. -16 (first = N, 14 to 31; 32: none) and
    // LR at -8, as __savegprlr_N leaves them (a function without a frame of
    // its own does only this). Uses ctx's registers: call it before
    // changing them.
    inline void SaveRegisters(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        uint32_t sp = ctx.r1.u32;
        for (int n = first; n <= 31; n++)
            Store64(memory, sp - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        memory.Store32(sp - 8, uint32_t(ctx.lr));
    }

    // The same and the back chain at -bytes, as with stwu or the short
    // prologues (stw r12 / std r30 / std r31). Returns the new stack
    // pointer.
    inline uint32_t PushFrame(StoreOverlay& memory, const PPCContext& ctx, int first, uint32_t bytes)
    {
        uint32_t sp = ctx.r1.u32;
        SaveRegisters(memory, ctx, first);
        memory.Store32(sp - bytes, sp);
        return sp - bytes;
    }
}
