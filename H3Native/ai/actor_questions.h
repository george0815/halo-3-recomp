// Questions about the characters of the computer ("actors") that many functions ask.
//
// See what_actors_know.h for what an actor knows about somebody ("known": the address of such an entry), and actor_wishes.h for where it goes
// and looks.
#pragma once

#include "objects/object_reads.h"
#include "types/variables_ai.h"

#include <cstdint>

namespace h3::native::ai::questions
{
    // Is an actor on its way somewhere? {+1828 how far it is: 0 nowhere to go, 1 on the way, 2 there, +1836 a way was found}
    // actor: the address of its data
    inline bool IsOnItsWay(uint32_t actor) { return objects::Load8(actor + 1836) != 0 && objects::Load16(actor + 1828) == 1; }

    // Does it know of somebody because it sees them itself? {+28 how it knows of them: 1 and 2 are that}
    inline bool IsSeen(uint32_t known) { return objects::Load8(known + 28) == 1 || objects::Load8(known + 28) == 2; }

    // How well it sees somebody, -8 to 7: the upper four bits at +30. Below 2 it doesn't really see them
    inline int32_t HowWellSeen(uint32_t known) { return int8_t(objects::Load8(known + 30)) >> 4; }

    // May behaviors like this one begin now? Each has a definition {+4 for which situations it is, one bit each, +8 the round in which it was
    // tried last}; the bits of the situation now all have to be among them. And scripts can switch behaviors off.
    // behavior: its number, see types/behavior_names.h
    inline bool IsBehaviorAllowed(uint32_t behavior)
    {
        const uint32_t definition = objects::Load32(vars::kBehaviorTable + behavior * 12), situation = objects::Load32(vars::kBehaviorMask);
        const uint32_t switchedOn = objects::Load32(vars::kBehaviorsAllowed + behavior / 32 * 4);
        return (objects::Load32(definition + 4) & situation) == situation && (switchedOn >> behavior % 32 & 1) != 0;
    }

    // Was it tried already in this round of choosing a behavior?
    inline bool WasTriedInThisRound(uint32_t behavior)
    {
        return objects::Load32(objects::Load32(vars::kBehaviorTable + behavior * 12) + 8) == objects::Load32(vars::kBehaviorRound);
    }
}
