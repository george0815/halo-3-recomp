// For natives whose calls a hook must recognize.
//
// Most hooks in H3Recomp/hooks/ stand around a function and work on every call of it. A few only do something when the call comes from
// one certain place in the game: they compare the return address, which the original has in the register "lr" while it calls. Our
// versions of the game's functions have no such addresses. So a native that contains one of these places sets it for that call:
//
//     {
//         const ComesFrom place(ctx, 0x82477E34);
//         Call(ctx, base, sub_8228EF98, animation);
//     }
//
// Without it nothing seems to be wrong: the function does the same as the original, only what the hook adds is missing.
// tools/re/callers_in_hooks.py lists all such places and says which natives have forgotten it.

#pragma once

#include <ppc_recomp_shared.h>

namespace h3::native
{
    class ComesFrom
    {
    public:
        ComesFrom(PPCContext& context, uint32_t returnAddress) : ctx(context), before(context.lr) { ctx.lr = returnAddress; }
        ~ComesFrom() { ctx.lr = before; }
        ComesFrom(const ComesFrom&) = delete;
        ComesFrom& operator=(const ComesFrom&) = delete;

    private:
        PPCContext& ctx;
        const uint64_t before;
    };
}
