// What a function leaves on the stack.
//
// A function on the console begins by storing the registers that it wants to use on the stack, and at the end it
// gets them back. The numbers stay there, and later another function may read them by mistake (the game really does
// that). So a version of ours leaves the same numbers there; these helpers do that. They go into the "stores" like
// any other change (replace.h).

#pragma once

#include "cseries/store_overlay.h"

#include <ppc_recomp_shared.h>

#include <cstdint>

namespace h3::native::cseries
{
    // Stores 64 bits, the upper half first, as this processor does
    inline void Store64(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // What a function leaves on the stack when it saves registers: the last ones, from "first" to 31 (32:
    // none), and the return address. It uses the registers as they are now, so call it before changing them
    inline void SaveRegisters(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        uint32_t sp = ctx.r1.u32;
        for (int n = first; n <= 31; n++)
            Store64(memory, sp - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        memory.Store32(sp - 8, uint32_t(ctx.lr));
    }

    // The same, and it takes room on the stack ("bytes"). At the new top it notes where the old one was.
    // Returns the new top
    inline uint32_t PushFrame(StoreOverlay& memory, const PPCContext& ctx, int first, uint32_t bytes)
    {
        uint32_t sp = ctx.r1.u32;
        SaveRegisters(memory, ctx, first);
        memory.Store32(sp - bytes, sp);
        return sp - bytes;
    }
}
