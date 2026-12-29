// How an AI character chooses what to do: its behaviors lie in each other, and each step of the game the whole pile is asked again.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"

#include <cstdint>

H3_GAME_FUNCTION(820AE6C8, actor_stamp_behaviors);
H3_GAME_FUNCTION(820B66F8, actor_firing_point_flags_get);
H3_GAME_FUNCTION(820B70F0, actor_task_evaluate);
H3_GAME_FUNCTION(820B7250, actor_behavior_level_for);
H3_GAME_FUNCTION(820B7348, actor_behavior_begin);
H3_GAME_FUNCTION(8252A8A0, actor_update_allowed_behaviors);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kActorSize = 2700, kLevels = 8;
    constexpr uint32_t kDeepest = 644;  // (short) in the character: the deepest level that is in use

    // The kinds of behaviors, 12 bytes each, with the address of a definition {.., +2 (short) what sort it is, +4 where it may be used, one bit each,
    // +8 the round in which it was refused last, .., +16 may it begin?, +20 may it go on?, .., +68 what to do now?}
    constexpr uint32_t kBehaviorSize = 12;
    constexpr int32_t kBehaviorCount = 197;
    enum : uint32_t  // sorts of behaviors
    {
        kImpulse = 0,  // something short that only leads to others
        kAction = 2    // doesn't contain others
    };
    enum : int32_t  // answers of a behavior instead of another one
    {
        kGoOn = -2,
        kIsOver = -1
    };
    // What a behavior must know about those inside it: (short) at +4 of its data
    constexpr uint32_t kMustEnd = 2, kChildEnded = 3;

    uint32_t DefinitionOf(int32_t behavior) { return Load32(kBehaviorTable + uint32_t(behavior) * kBehaviorSize); }

    // May this behavior be used now, and wasn't it refused in this round already?
    bool IsUsable(uint32_t definition, int32_t behavior)
    {
        if (Load32(definition + 8) == Load32(kBehaviorRound))
            return false;
        const uint32_t needed = Load32(kBehaviorMask);
        return (Load32(definition + 4) & needed) == needed && (Load32(kBehaviorsAllowed + uint32_t(behavior >> 5) * 4) >> (behavior & 31) & 1) != 0;
    }

    // Where a character keeps what the behavior at a level needs {(short) which behavior, .., +4 (short) see above, ..}, or 0
    uint32_t StateAt(uint32_t actorData, int32_t level)
    {
        if (level < 0 || level >= int32_t(kLevels))
            return 0;
        return actorData + uint32_t(Short(actorData + 628 + uint32_t(level) * 2)) + 116;
    }
}

// An AI character decides what to do in this step. Its behaviors lie in each other, up to 8 deep: "fight" contains "take cover", which contains "peek
// out". From the outermost on, each says what should be inside of it now. One that can't go on is taken away, and the one around it is asked again.
//   In:  r3 the character {.., +7 (bool) it belongs to a swarm, .., +116 what its behaviors need, .., +628 (shorts) where that is for each level,
//        +644 (short) the deepest level, .., +821 (bool) it must not retreat}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B6130, actor_choose_behaviors, {
    constexpr int32_t kOutermost = 1, kOutermostOfSwarm = 142, kRetreat = 82;  // root, swarm_root, retreat
    constexpr uint32_t kChoiceSize = 128;
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, kActors, actor, kActorSize);
    GuestFrame frame(ctx, base, 272);
    const uint32_t choice = frame.Address(0);  // what the one that is chosen gets to begin with
    Store32(kBehaviorRound, Load32(kBehaviorRound) + 1);
    Call(ctx, base, actor_update_allowed_behaviors, actor);
    Store32(kBehaviorMask, Call(ctx, base, actor_firing_point_flags_get, actor));
    const auto Refuse = [](uint32_t definition) { Store32(definition + 8, Load32(kBehaviorRound)); };
    if (Load8(data + 821) != 0)
        Refuse(DefinitionOf(kRetreat));

    int32_t level = 0;
    while (level >= 0)
    {
        const uint32_t state = StateAt(data, level);
        int32_t behavior = level < int32_t(kLevels) ? Short(state) : -1;
        if (behavior < 0 || behavior >= kBehaviorCount)
        {
            // It does nothing yet: begin with the outermost
            behavior = Load8(data + 7) != 0 ? kOutermostOfSwarm : kOutermost;
            if (!True(Call(ctx, base, actor_behavior_begin, actor, 0u, uint32_t(behavior), 0u)))
            {
                --level;
                continue;
            }
        }
        const uint32_t definition = DefinitionOf(behavior), currentState = StateAt(data, level);
        if (!IsUsable(definition, behavior))
        {
            --level;
            continue;
        }
        if (level > 0 && Load16(StateAt(data, level - 1) + 4) == kMustEnd)
        {
            --level;
            Refuse(definition);
            continue;
        }
        const uint32_t decide = Load32(definition + 68);
        if (Load16(definition + 2) == kAction)
        {
            // This one does something itself: when it is content, all is decided
            if (decide == 0 || True(CallIndirect(ctx, base, decide, actor, currentState)))
            {
                Call(ctx, base, actor_stamp_behaviors, actor);
                return ctx.r3.u32;
            }
            Refuse(definition);
            --level;
            Store16(StateAt(data, level) + 4, kChildEnded);
            continue;
        }
        for (uint32_t i = 0; i < kChoiceSize; i += 8)
            Store64(choice + i, 0);
        const uint32_t answer = CallIndirect(ctx, base, decide, actor, uint32_t(level), choice);
        const int32_t wanted = int16_t(answer);
        // Which one is it: the one that it contains already, or another?
        int32_t child = wanted;
        if (wanted == kGoOn)
            child = level + 1 < int32_t(kLevels) ? Short(StateAt(data, level + 1)) : -1;
        if (wanted == kIsOver || !IsUsable(DefinitionOf(child), child))
        {
            Refuse(definition);
            if (level > 0)
                Store16(StateAt(data, level - 1) + 4, kChildEnded);
            --level;
            continue;
        }
        if (wanted == kGoOn)
        {
            ++level;
            continue;
        }
        const uint32_t newLevel = Call(ctx, base, actor_behavior_level_for, data, uint32_t(level), answer);
        if (int16_t(newLevel) != -1 && True(Call(ctx, base, actor_behavior_begin, actor, newLevel, answer, choice)))
            level = int16_t(newLevel);
        else
        {
            // It didn't want to begin: ask the present one again
            Refuse(DefinitionOf(child));
            Store16(currentState + 4, kChildEnded);
        }
    }
    return ctx.r3.u32;
})

// Tests whether one of the behaviors that another may contain wants to begin now.
//   In:  r3 the character; r4 the entry {(short) which behavior, .., +10 (short) when it is asked: 0 always, 1 when its timer has run, 2 when
//        something has just happened, 3 after a certain event, +12 (short) which timer or event, +16 seconds, +20 (bool) there are values, +24 the
//        values}; r5 where to put the behavior (short), or -1; r6 where to put how important it is (short); r7 {.., +8 in which tick it has
//        happened}; r8 what the containing behavior needs
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B6C10, behavior_test_child, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFirstTimer = 712, kEvents = 816, kNormal = 3;
    constexpr int32_t kTimers = 14;
    const uint32_t actor = ctx.r3.u32, entry = ctx.r4.u32, behaviorAt = ctx.r5.u32, importanceAt = ctx.r6.u32;
    const uint32_t happened = ctx.r7.u32, state = ctx.r8.u32;
    const int32_t behavior = Short(entry);
    Store16(behaviorAt, 0xFFFF);
    Store16(importanceAt, 0);
    // Is that a behavior at all, and may one use it now?
    if (behavior < 0 || behavior >= kBehaviorCount)
        return actor;
    const uint32_t definition = DefinitionOf(behavior);
    if (!IsUsable(definition, behavior))
        return actor;
    const uint32_t data = TlsElement(ctx, kActors, actor, kActorSize);
    const int32_t timer = Short(entry + 12);
    const bool hasTimer = timer >= 0 && timer < kTimers;
    const uint32_t timerAt = data + kFirstTimer + uint32_t(timer) * 4;  // in which tick it was asked last
    const auto MayAsk = [&] {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        // When is it asked? Always, when its timer has run, when something has just happened, or after a certain event
        switch (Load16(entry + 10))
        {
        case 0:
            return true;
        case 1:
        {
            // The timer counts from the last time that it was asked, and the entry says how many seconds must pass
            if (!hasTimer)
                return false;
            const uint32_t before = Load32(timerAt);
            if (before == kNone)
                return true;
            const double ticks = double(float(int32_t(Load32(time + 12) - before)));
            return Single(ticks * Real(time + 8)) > Real(entry + 16);
        }
        case 2:
            return Load32(time + 12) == Load32(happened + 8);
        case 3:
            return (ShiftRight(Load32(data + kEvents), uint32_t(timer)) & 1) != 0;
        default:
            return false;
        }
    };
    if (!MayAsk())
        return actor;
    GuestFrame frame(ctx, base, 112);
    // Then its own function says how important it is just now: 0 = it doesn't want to
    const uint32_t mayBegin = Load32(definition + 16);
    if (Load16(definition + 2) == kImpulse)
    {
        // An impulse names another behavior
        const uint32_t answer = CallIndirect(ctx, base, mayBegin, actor, state, 0u);
        const int32_t other = int16_t(answer);
        // (only if that one may be used now, too)
        if (other >= 0 && other < kBehaviorCount && IsUsable(DefinitionOf(other), other))
        {
            Store16(behaviorAt, answer);
            Store16(importanceAt, kNormal);
        }
    }
    else
    {
        // All others: the entry may have values of its own, for example how near something must be
        Store16(behaviorAt, uint32_t(behavior));
        const uint32_t values = Load8(entry + 20) != 0 ? entry + 24 : 0;
        Store16(importanceAt, mayBegin != 0 ? CallIndirect(ctx, base, mayBegin, actor, state + 12, values) : 0);
    }
    // Remember when it was asked
    if (hasTimer)
        Store32(timerAt, Load32(TlsSlot(ctx, kGameTime) + 12));
    return ctx.r3.u32;
})

// The behavior of a character that a mission's script commands: what it does is what the script says.
//   In:  r3 the character {.., +24 its swarm or -1, .., +2692 the script's commands}; r4 (short) the behavior's level; r5 what the one that it
//        contains gets to begin with
//   Out: r3 (short) the behavior that it shall contain; 2 none, -2 go on
// (name from the game's own list of behaviors: "obey")
H3_REPLACE_INT(820B6EE8, behavior_obey_decide, {
    constexpr uint32_t kNothing = 2, kIsRunning = 1, kHasChild = 42;
    const uint32_t actor = ctx.r3.u32, choice = ctx.r5.u32, data = TlsElement(ctx, kActors, actor, kActorSize);
    const int32_t level = int16_t(ctx.r4.u32), next = int16_t(level + 1);
    const uint32_t state = StateAt(data, level);
    GuestFrame frame(ctx, base, 64);
    const uint32_t result = frame.Address(0);
    Store16(result, kNothing);

    // Does what it contains want to go on?
    const auto ChildGoesOn = [&] {
        if (next < 0 || next >= int32_t(kLevels) || next > Short(data + kDeepest))
            return false;
        const uint32_t childState = StateAt(data, next);
        const int32_t child = Short(childState);
        if (child < 0 || child >= kBehaviorCount)
            return false;
        const uint32_t definition = DefinitionOf(child);
        if (!IsUsable(definition, child) || Load16(state + 4) != kIsRunning)
            return false;
        return int16_t(CallIndirect(ctx, base, Load32(definition + 20), actor, childState, choice)) == kGoOn;
    };
    // As long as it wants to go on, nothing else happens
    if (Load8(state + kHasChild) != 0)
    {
        if (ChildGoesOn())
            Store16(result, uint32_t(kGoOn));
        else
            Store8(state + kHasChild, 0);
    }
    // Else the script says what comes next
    if (Load8(state + kHasChild) == 0)
    {
        Call(ctx, base, actor_task_evaluate, actor, Load32(data + 2692), result, choice);
        if (Load16(result) != kNothing)
            Store8(state + kHasChild, 1);
    }
    // A swarm doesn't look at anything meanwhile
    if (Load32(data + 24) != kNone)
    {
        Store8(data + 1665, 0);
        Store8(data + 1664, 7);
        Store32(data + 1668, kNone);
    }
    return Load16(result);
})
