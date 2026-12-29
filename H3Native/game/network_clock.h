// The clock of the network code, in milliseconds.

#pragma once

#include "guest_call.h"
#include "objects/object_reads.h"
#include "types/variables_network.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_82080608);  // system_milliseconds

namespace h3::native::game
{
    // What time is it? While the game works through one step of the network, the clock can be held, so that all of the step has the same
    // time. Then it is the time at which it was held.
    inline uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        if (objects::Load8(vars::kClockIsHeld) == 0)
            return Call(ctx, base, sub_82080608);
        // Leave it in r3, too, as if it had been asked: some functions give back what is left there
        ctx.r3.u64 = objects::Load32(vars::kHeldTime);
        return ctx.r3.u32;
    }
}
