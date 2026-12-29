// The game's own variables: the characters that the game itself plays.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    // for each kind of knowledge about others, 16 bytes: {.., +4 what can be noticed, +6 it is only a memory, +8 how it is treated}
    inline constexpr uint32_t kKnowledgeKinds = 0x8272D2B8;
    // the AI's behaviors, 12 bytes for each: {where its description is, +4 (2 bytes) the size of its data}
    inline constexpr uint32_t kBehaviorTable = 0x8272D358;

    // the number of this round of choosing behaviors; one that was refused in it has it at +8 of its description (-1 at the start)
    inline constexpr uint32_t kBehaviorRound = 0x8272DFB4;

    // how ways are looked for if nobody says anything else: {which parts of the ground can be used, ..}
    inline constexpr uint32_t kUsualPathSettings = 0x8272FAFC;
    inline constexpr uint32_t kActorNow = 0x8272FBF8;  // the AI character whose turn it is now, or -1
    // for each way of moving that a script can ask for (9): the number of its animation's name
    inline constexpr uint32_t kMovementModeNames = 0x8272FBFC;
    // the 29 kinds of steps in an AI character's plan: for each, where its functions are {begin, +4 go on, +8 end}
    inline constexpr uint32_t kPlanStepKinds = 0x8272FC20;

    inline constexpr uint32_t kScriptOwner = 0x82897E18;  // for whom the script runs: {the AI character, +4 the squad or the task}, or 0
    inline constexpr uint32_t kBehaviorChildCounts = 0x82897E20;  // (shorts) how many children each group of behaviors has
    inline constexpr uint32_t kBehaviorMask = 0x82897E68;  // which behaviors are allowed now, one bit for each
    inline constexpr uint32_t kAllBehaviorChildren = 0x82897E70;  // the children of all behaviors, 4 bytes each

    // for each behavior where its children begin in kAllBehaviorChildren and how many there are: {2 bytes, (byte)}, 4 bytes for each kind of
    // character
    inline constexpr uint32_t kBehaviorChildLists = 0x8289CE70;

    inline constexpr uint32_t kOrderedPlace = 0x828A1E84;  // the place that "right where I am" stands for: {.., +20 none, +24 ..}

    inline constexpr uint32_t kOrderedPlaceIsUsed = 0x828C4956;  // (byte) whether kOrderedPlace is used

    inline constexpr uint32_t kBehaviorsAllowed = 0x8315FBB4;  // which behaviors are switched on, one bit for each, 32 in each word
    // eight AI characters to watch, or -1; also the list of behaviors for those without a style
    inline constexpr uint32_t kWatchedActors = 0x8315FC40;
}
