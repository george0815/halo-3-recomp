// What a behavior wants from its actor in this step of the game.
//
// The "act" function of a behavior (behavior_grapple_act, behavior_stalk_act ..) moves nothing by itself. It only writes wishes into the
// actor's data: where to go, where to look, whether to crouch or to shoot. The actor carries them out later in the same step;
// actor_update_looking does it for everything about looking and aiming.
//
// (always_inline: so a proof tool can show that the program is the same as when these lines stood in each function.)
// All functions here take the address of the actor's data, which Actor(ctx, handle) gives.

#pragma once

#include "objects/call_helpers.h"

PPC_EXTERN_FUNC(sub_8211EAC8);  // destination_initialize

namespace h3::native::ai::wishes
{
    using namespace h3::native::objects::call_helpers;

    // What to look at (actor_get_direction_to_goal finds the direction)
    enum LookGoal : uint32_t
    {
        kWayAhead = 0,       // where it goes; nothing special if it stands
        kSomebody = 1,       // one that it knows about: the entry in the list of all that actors know ("prop")
        kEnemy = 2,          // whom it fights just now
        kPlace = 3,          // a point
        kPlaceOnObject = 4,  // a point that moves with an object
        kDirection = 5,
        kSound = 6,          // where it has heard something
        kObject = 7,
    };

    // How much that matters
    enum LookImportance : uint32_t
    {
        kNotAtAll = 0,
        kOnlyGlances = 1,  // it looks around as it likes
        kAims = 2,         // the weapon points there as far as the body allows, and not while it runs in a fight
        kTurns = 3,        // only the body turns there
        kAimsAndTurns = 4  // body and weapon, always
    };

    // Look at something that needs no more words: the way ahead, the enemy
    [[gnu::always_inline]] inline void LookAt(uint32_t actor, uint32_t importance, uint32_t goal)
    {
        Store16(actor + 1512, importance);
        Store32(actor + 1516, goal);
    }

    // Look at one object, or at somebody that it knows about
    [[gnu::always_inline]] inline void LookAt(uint32_t actor, uint32_t importance, uint32_t goal, uint32_t which)
    {
        LookAt(actor, importance, goal);
        Store32(actor + 1520, which);
    }

    // Look in a direction, or at a place. from: the address of its three numbers
    [[gnu::always_inline]] inline void LookAtVector(uint32_t actor, uint32_t importance, uint32_t goal, uint32_t from)
    {
        LookAt(actor, importance, goal);
        Copy(actor + 1520, from, 12);
    }

    // Makes an empty goal: where to go, and how. destination_initialize or path_point_record_initialize fill it in, and actor_set_destination
    // takes it. Gives its address back
    constexpr uint32_t kGoalSize = 104;
    [[gnu::always_inline]] inline uint32_t EmptyGoal(uint32_t goal)
    {
        for (uint32_t at = 0; at < kGoalSize; at += 4)
            Store32(goal + at, 0);
        return goal;
    }

    // It doesn't want to go anywhere any more: forgets its destination and the way there
    [[gnu::always_inline]] inline void ForgetDestination(PPCContext& ctx, uint8_t* base, uint32_t actor)
    {
        Store8(actor + 1836, 0);      // no way was found
        Store32(actor + 1892, kNone);
        Store16(actor + 1896, 0);
        Store16(actor + 2012, 0);
        Store16(actor + 2014, 0);
        Store16(actor + 1828, 0);     // how far it is: 0 nowhere to go, 1 on the way, 2 there
        Call(ctx, base, sub_8211EAC8, actor + 1724);  // destination_initialize
    }
}
