// Choosing the next goal of a match: the next hill, the next place for the VIP or for the juggernaut.
//
// The original has this function three times, once for each kind of match. Only the size of a goal and the functions that switch it on and off
// are different, so here they share one.

#pragma once

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "types/simulation_kinds.h"

namespace h3::native::game::goals
{
    // How a kind of match keeps its goals: a list {the goals, one behind the other, each with the object that marks it at +96, .., how many}
    struct Kind
    {
        uint32_t goalSize;        // in bytes
        uint32_t countAt;         // where in the list the number of goals is
        PPCFunc* findActive;      // finds the goal that is switched on, or 0
        PPCFunc* switchOnOrOff;  // takes the goal and 1 or 0
    };

    // Switches the old goal off and another one on.
    //   list: the goals.  inOrder: 1 for one after the other, 0 for one by chance
    // Gives what r3 is in the original, which nobody uses
    inline uint32_t ChooseNext(PPCContext& ctx, uint8_t* base, const Kind& kind, uint32_t list, uint32_t inOrder)
    {
        using namespace h3::native::objects::call_helpers;
        // Only the host chooses
        if (objects::Load8(objects::TlsSlot(ctx, kGame) + 20) == simulation::kClient)
            return list;
        const uint32_t old = Call(ctx, base, kind.findActive, list);
        if (old != 0)
            Call(ctx, base, kind.switchOnOrOff, old, 0u);

        uint32_t next;
        if (old == 0 || inOrder != 0)
        {
            // The next one in the list, and after the last the first again. Without an old one also the first
            const uint32_t count = objects::Load32(list + kind.countAt);
            if (int32_t(count) <= 0)
                return ctx.r3.u32;
            const uint32_t oldIndex = old != 0 ? uint32_t(int32_t(old - list) / int32_t(kind.goalSize)) : kNone;
            const uint32_t index = oldIndex + 1, timesAround = cseries::whole_numbers::Divide(index, count);
            next = list + (index - timesAround * count) * kind.goalSize;
        }
        else
        {
            // One by chance, but not the same again if there are others
            const uint32_t oldObject = objects::Load32(old + 96);
            do
            {
                // The game's own row of random numbers, which is the same each time a film is played. The upper 16 bits, times how many
                // there are, divided by 65536
                const uint32_t count = objects::Load32(list + kind.countAt);
                const uint32_t random = NextRandom(objects::TlsSlot(ctx, tls::kRandomState)) >> 16;
                next = list + Signed16(random * Signed16(count) >> 16) * kind.goalSize;
            } while (int32_t(objects::Load32(list + kind.countAt)) > 1 && objects::Load32(next + 96) == oldObject);
        }
        return next != 0 ? Call(ctx, base, kind.switchOnOrOff, next, 1u) : next;
    }
}
