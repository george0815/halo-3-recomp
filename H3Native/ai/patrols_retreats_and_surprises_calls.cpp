// Functions for actors that patrol, look after a friend, meet after a fight, throw grenades at an enemy in cover, retreat, sense an
// enemy, and are stunned.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "ai/what_actors_know.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFF38, object_aim_state_get);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820C3870, actor_get_cover_properties);
H3_GAME_FUNCTION(820C3EC0, actor_get_grenade_delay);
H3_GAME_FUNCTION(820C4510, actor_squad_task_recently_started);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820C8F30, actor_get_retreat_properties);
H3_GAME_FUNCTION(820CB3C0, actor_get_presearch_properties);
H3_GAME_FUNCTION(820CB4A8, behavior_search_wants);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CD5F0, path_search_prepare);
H3_GAME_FUNCTION(820CD758, path_search_start);
H3_GAME_FUNCTION(820D1C58, actor_damage_or_copy);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211BB78, actor_target_memory_get);
H3_GAME_FUNCTION(8211D450, path_measure);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82510AD0, ai_task_leader_order_grenades);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(8251BF28, actor_learn_and_tell_about_object);
H3_GAME_FUNCTION(825340C8, behavior_flee_wants);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(82564ED8, actor_say_for_clump);
H3_GAME_FUNCTION(8256FF70, actor_try_throwing_grenade);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    namespace behaviors = h3::native::behaviors;
    using namespace h3::native::ai::knowledge;
    using namespace h3::native::objects::call_helpers;
    namespace speech = h3::native::speech;
    using h3::native::ai::wishes::ForgetDestination;
    using h3::native::ai::wishes::LookAt;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kTeams = 276;  // which teams are friends, one bit for each pair

    // Places in the game's memory
    constexpr uint32_t kFarthest = 0x82022850;  // 10.0: how far it looks at most
    constexpr uint32_t kFriendDistance = 0x82022BC4;  // 3.5: how near a dead friend must be
    constexpr uint32_t kLeaderKinds = 0x8202429C;  // which kind of character leads each kind, 2 bytes each
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kMeetingDistance = 0x82026484;  // 1.5: how near they come to each other
    constexpr uint32_t kNearFriendSquared = 0x8202A1A4;  // 4.0: the square of how near is near enough
    constexpr uint32_t kLongestWay = 0x82033B90;  // 50.0: the longest way it would go
    constexpr uint32_t kStillLooksThere = 0x820586B0;  // how well its direction must fit to stagger on
    constexpr uint32_t kNothing = 0x8272D274;  // the handle of nothing
    constexpr uint32_t kLastRetreatRecord = 0x8272D748;  // what is remembered about the last retreat

    constexpr uint32_t kIsThere = 2;  // how far an actor is with its way, +1828: it has arrived
    constexpr uint32_t kSquadSize = 176, kGroupSize = 264;
    constexpr uint32_t kPathMemory = 104;  // so large is the description of a destination

    // The orders for hiding: {.., +12 and +13 (bytes) how, .., +16 (2 bytes) the reason, ..}
    uint32_t HideBecause(uint32_t state, uint32_t reason)
    {
        Store8(state + 12, 4);
        Store8(state + 13, 8);
        Store16(state + 16, reason);
        return behaviors::kSelfPreservation;
    }

    // Begins the description of a destination: all of it 0. (The original clears the second half twice)
    void ClearDestination(PPCContext& ctx, uint8_t* base, uint32_t destination)
    {
        Call(ctx, base, memory_fill, destination + 56, 0u, 48u);
        SetToZero(destination, kPathMemory);
    }
}

// Chooses the next point of a patrol by chance, but none twice before all had their turn.
//   In:  r3 pointCount: how many points there are
//        r4 state: the behavior's state: {.., +38 the point, .., +44 a bit for each point that had its turn}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(825379B0, patrol_choose_next_point, {
    const uint32_t pointCount = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kPoint = 38, kVisited = 44;
    const int32_t count = int16_t(pointCount);
    const auto IsVisited = [&](int32_t point) { return (ShiftBit(uint32_t(point)) & Load32(state + kVisited)) != 0; };
    uint32_t left = 0;
    while (true)
    {
        // How many points had no turn yet?
        left = 0;
        for (int32_t point = 0; point < count; ++point)
            if (!IsVisited(point))
                left = Signed16(left + 1);
        if (int32_t(left) > 0)
            break;
        // All had their turn: begin anew, but not with the point where it is now
        Store32(state + kVisited, ShiftBit(SignedShort(state + kPoint)));
    }
    // Take one of them by chance
    const int32_t chosen = int16_t(NextRandomBelow(TlsSlot(ctx, tls::kRandomState), int32_t(left)));
    int32_t number = 0;
    for (int32_t point = 0; point < count; ++point)
    {
        if (IsVisited(point))
            continue;
        if (number == chosen)
        {
            Store16(state + kPoint, uint32_t(point));
            Store32(state + kVisited, Load32(state + kVisited) | ShiftBit(uint32_t(point)));
            return 1;
        }
        ++number;
    }
    return 1;
})

// Begins to patrol between the points that the map gives the actor.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the set of points, +38 the point, .., +44 which had their turn}
//   Out: r3 = 1 if there are some
H3_REPLACE_INT(82537EC0, behavior_patrol_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kHasPoints = 1, kSetSize = 52;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load16(actor + 1352) != kHasPoints)
        return 0;
    // The level has sets of points; the actor knows the number of its own one
    const uint32_t setNumber = SignedShort(actor + 1356);
    if (int32_t(setNumber) < 0)
        return 0;
    const uint32_t sets = Load32(Load32(kScenario) + 1064);
    if (int32_t(setNumber) >= int32_t(Load32(sets)))
        return 0;
    // An empty set is of no use
    if (int32_t(Load32(Load32(sets + 4) + SignedShort(state + 36) * kSetSize + 32)) <= 0)
        return 0;
    ForgetDestination(ctx, base, actor);
    // No point has had its turn
    const uint32_t bits = Load16(state + 58);
    Store16(state + 38, kNone);
    Store32(state + 44, 0);
    Store32(state + 48, 0);
    Store16(state + 40, 0);
    Store16(state + 36, Load16(actor + 1356));
    Store16(state + 42, kNone);
    Store16(state + 56, kNone);
    Store16(state + 60, kNone);
    Store16(state + 58, (bits & ~7u) | 3);
    return 1;
})

// Tells how much an actor wants to look after a friend who lies dead near it.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if there is one, otherwise 0
H3_REPLACE_INT(82538948, behavior_check_friend_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kDeadFriend = 7, kWants = 3;
    const double farthest = Real(kFriendDistance);
    for (uint32_t handle = Load32(Actor(ctx, actorHandle) + kFirstKnown), next = 0; handle != kNone; handle = next)
    {
        const uint32_t known = Known(ctx, handle);
        next = Load32(known + kNextKnown);
        if (Load8(known + 2) != kDeadFriend || !(Real(known + kDistance) < farthest))
            continue;
        // It must know where, and nobody may have looked after them yet
        if (Load32(LastSeen(ctx, known)) != kNone && (Load8(Data(ctx, Load32(known + kObject)) + 187) & 1) == 0)
            return kWants;
    }
    return 0;
})

// Tells whether an actor still looks after a dead friend.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the friend, +40 time to look, +42 time to go there, .., +46 1 = it is there}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82538D08, behavior_check_friend_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kFriend = 36, kTimeToLook = 40, kTimeToGo = 42, kIsNear = 46;
    if (Load32(state + kFriend) == kNone)
        return behaviors::kIsOver;
    // One clock for the way, and another one from when it is there
    const bool isThere = Load16(Actor(ctx, actorHandle) + 1828) == kIsThere || Load8(state + kIsNear) != 0;
    const uint32_t clock = state + (isThere ? kTimeToLook : kTimeToGo), left = Load16(clock) - 1u;
    Store16(clock, left);
    return int16_t(left) > 0 ? behaviors::kGoOn : behaviors::kIsOver;
})

// Sends an actor to a dead friend.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +45 1 = it goes, +46 1 = it is there, .., +48 the place, .., +64 the part of the map}
//   Out: r3 = 1 if it can go
H3_REPLACE_INT(82538D88, behavior_check_friend_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kGoes = 45, kIsNear = 46, kGoal = 48, kGoalGround = 64;
    if (Load8(Actor(ctx, actorHandle) + 60) == 0 || Load8(state + kIsNear) != 0)
        return 1;
    if (!True(Call(ctx, base, pathfinding_sector_reference_valid, state + kGoalGround)))
        return 0;
    // Go there, as near as 1
    const uint32_t destination = frame.Address(0);
    ClearDestination(ctx, base, destination);
    // The place of the friend was noted when this began
    Call(ctx, base, path_point_record_initialize, destination, state + kGoal, state + kGoalGround);
    StoreFloat(destination + 36, Real(kOne));
    if (!True(Call(ctx, base, actor_set_destination, actorHandle, destination, 0u)))
        return 0;
    Store8(state + kGoes, 1);
    return 1;
})

// What an actor does each moment while it looks after a dead friend: goes there, says something, looks at it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the friend, .., +44 1 = it said something, .., +46 1 = it is there, .., +48 the place,
//          .., +68 how near}
//   Out: r3 = nothing of use
H3_REPLACE_INT(82538EA0, behavior_check_friend_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kFriend = 36, kHasSpoken = 44, kIsNear = 46, kGoal = 48, kHowNear = 68;
    const uint32_t actor = Actor(ctx, actorHandle);
    uint32_t last = Call(ctx, base, ai_point_distance_squared_to_position, state + kGoal, actor + 856);
    const double distanceSquared = ctx.f1.f64, nearEnough = Real(state + kHowNear);
    if (distanceSquared < Single(nearEnough * nearEnough))
        last = Call(ctx, base, actor_stay_here, actorHandle);
    const uint32_t friendHandle = Load32(state + kFriend);
    if (friendHandle == kNone)
        return last;
    if (!(distanceSquared < Real(kNearFriendSquared)))
    {
        // On the way there it looks out for enemies
        LookAt(actor, wishes::kAims, wishes::kEnemy);
        Store8(actor + 1636, 0);
        return last;
    }
    if (Load8(state + kHasSpoken) == 0)
    {
        // Say something, but not if it has just seen how they died: that must be longer ago than a second
        const uint32_t known = Known(ctx, friendHandle), room = frame.Address(0);
        last = Call(ctx, base, prop_reference_position, known);
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4), age = Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(last + 92);
        // The original converts the number on the stack, and leaves it there
        Store64(room, uint64_t(int64_t(int32_t(ticksPerSecond))));
        const uint32_t second = ToWhole(Single(ToReal(ticksPerSecond) + Real(kHalf)));
        Store32(room, second);
        if (int32_t(age) > int32_t(second))
            last = Call(ctx, base, actor_say_for_clump, actorHandle, speech::kFriendIsDead, Load32(known + kObject), 1u);
        Store8(state + kHasSpoken, 1);
    }
    Store8(state + kIsNear, 1);
    LookAt(actor, wishes::kAimsAndTurns, wishes::kSomebody, Load32(state + kFriend));
    // The same for its eyes
    Store16(actor + 1536, wishes::kAims);
    Store32(actor + 1540, wishes::kSomebody);
    Store32(actor + 1544, Load32(state + kFriend));
    Store8(actor + 1628, 1);
    Store8(actor + 1629, 0);
    Store8(actor + 1636, 0);
    return last;
})

// Tells how much an actor wants to go to another one after a fight.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if it has a group and did it not yet, otherwise 0
H3_REPLACE_INT(825390C0, behavior_postcombat_approach_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    constexpr uint32_t kWasDone = 1, kSomebodyCame = 2, kWants = 3;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 108) == kNone)
        return 0;
    return (Load32(actor + 1116) & (kWasDone | kSomebodyCame)) == 0 ? kWants : 0;
})

// Begins to go to another actor after a fight.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36, +40 to whom}
//   Out: r3 = 1
H3_REPLACE_INT(82539110, behavior_postcombat_approach_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kHasChosen = 36, kToWhom = 40, kWasDone = 1;
    Store8(state + kHasChosen, 0);
    Store32(state + kToWhom, kNone);
    ForgetDestination(ctx, base, Actor(ctx, actorHandle));
    // Only once after each fight
    const uint32_t actor = Actor(ctx, actorHandle);
    Store32(actor + 1116, Load32(actor + 1116) | kWasDone);
    return 1;
})

// Tells whether an actor still goes to another one after a fight. When it is there, it says something.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36, +40 to whom}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(825391A0, behavior_postcombat_approach_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kHasChosen = 36, kToWhom = 40;
    // It found nobody to go to
    if (Load8(state + kHasChosen) != 0 && Load32(state + kToWhom) == kNone)
        return behaviors::kIsOver;
    if (Load16(Actor(ctx, actorHandle) + 1828) != kIsThere)
        return behaviors::kGoOn;
    if (const uint32_t other = Load32(state + kToWhom); other != kNone)
        Call(ctx, base, actor_say_for_clump, actorHandle, speech::kAsksHowYouAre, Load32(Actor(ctx, other) + 20), 1u);
    return behaviors::kIsOver;
})

// Chooses the actor of the group with the shortest way, and goes to it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 1 = it has chosen, +40 to whom}
//   Out: r3 = 1 if it goes on
H3_REPLACE_INT(82539248, behavior_postcombat_approach_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    constexpr uint32_t kHasChosen = 36, kToWhom = 40, kSomebodyCame = 2;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 108) == kNone)
        return 0;
    // It can't walk just now, or has chosen already
    if (Load8(actor + 60) == 0 || Load8(state + kHasChosen) != 0)
        return 1;
    const uint32_t lengthAt = frame.Address(0), memoryAt = frame.Address(4), settings = frame.Address(16), task = frame.Address(48);
    // A search for ways that begins where the actor is: {how wide it is, .., +12 the place, 16 bytes, +28 on which ground, .., +60 how far, ..}
    // How wide it is decides where it fits through
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    Call(ctx, base, actor_update_own_location, actorHandle);
    SetToZero(task, 76);
    StoreFloat(task, Real(movement + 4));
    Store8(task + 69, 0);
    Store8(task + 68, 1);
    StoreFloat(task + 64, Real(kZero));
    Store32(task + 4, kNone);
    Store32(task + 8, kNone);
    Copy(task + 12, actor + 920, 16);
    StoreFloat(task + 60, Real(kFarthest));
    Store8(task + 70, 1);
    Store32(task + 28, Load32(actor + 936));
    Call(ctx, base, actor_get_pathfinding_settings, actorHandle, settings);
    // The search needs a lot of memory, which is lent for a moment
    const uint32_t memory = Call(ctx, base, shared_buffer_take);
    Store32(memoryAt, memory);
    Call(ctx, base, path_search_prepare, task, memory, 0u, 0u, settings, 0u);
    uint32_t goes = 0;
    if (True(Call(ctx, base, path_search_start, memory)))
    {
        // How long is the way to each of the others in its group? But not to those who are on their way to somebody themselves
        double shortest = Real(kLongestWay);
        uint32_t best = kNone;
        for (uint32_t member = Load32(TlsElement(ctx, kActorSquads, Load32(actor + 108), kGroupSize) + 32), next = 0; member != kNone; member = next)
        {
            const uint32_t other = Actor(ctx, member);
            next = Load32(other + 112);
            if (other == actor || int16_t(Call(ctx, base, actor_find_behavior_depth, member, behaviors::kPostcombatApproach)) != -1)
                continue;
            Call(ctx, base, actor_update_own_location, member);
            if (!True(Call(ctx, base, path_measure, memory, other + 920, Load32(other + 936), lengthAt, 0u, 0u)))
                continue;
            if (const double length = Real(lengthAt); length < shortest)
            {
                shortest = length;
                best = member;
            }
        }
        if (best != kNone)
        {
            // Go to the nearest one, and tell them, so that they don't go away
            const uint32_t destination = task, other = Actor(ctx, best);
            ClearDestination(ctx, base, destination);
            Call(ctx, base, path_point_record_initialize, destination, other + 920, other + 936);
            StoreFloat(destination + 36, Real(kMeetingDistance));
            Store32(destination + 24, Load32(other + 20));
            if (True(Call(ctx, base, actor_set_destination, actorHandle, destination, 0u)))
            {
                Store32(state + kToWhom, best);
                Store32(other + 1116, Load32(other + 1116) | kSomebodyCame);
                goes = 1;
            }
        }
    }
    Call(ctx, base, shared_buffer_release, memoryAt);
    return goes;
})

// Forgets two numbers of what an actor does after a fight.
//   In:  r4 state: the behavior's state: {.., +64, +66}
// (name unconfirmed)
H3_REPLACE_INT(825397E8, behavior_postcombat_clear, {
    const uint32_t state = ctx.r4.u32;
    Store16(state + 64, kNone);
    Store16(state + 66, kNone);
    return ctx.r3.u32;
})

// Begins with the last thing after a fight.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the enemy, +40, +44, .., +47}
//   Out: r3 = 1
H3_REPLACE_INT(82539800, behavior_post_postcombat_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    Store16(state + 40, 0);
    Store8(state + 44, 0);
    const uint32_t knownHandle = Load32(Actor(ctx, actorHandle) + 1196);
    Store8(state + 47, 0);
    // Its last enemy
    Store32(state + 36, knownHandle);
    return 1;
})

// An actor throws a grenade at an enemy that hides, to drive it out. Its squad gets the order to go on.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -1
H3_REPLACE_INT(825398E0, impulse_grenade_uncover, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kTheyHide = 3, kKnowsHowToThrow = 6, kChance = 44, kLastGrenade = 2500;
    const uint32_t actor = Actor(ctx, actorHandle), knownHandle = Load32(actor + kEnemyKnown);
    if (knownHandle == kNone)
        return kNone;
    // Not while it burns or the like
    if (True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return kNone;
    // It has seen itself that the enemy hides, and where
    const uint32_t view = OwnView(ctx, Known(ctx, knownHandle));
    if (view == 0 || Load16(view + 8) != kTheyHide || int32_t(Load32(view + 16)) < 0)
        return kNone;
    const uint32_t grenades = Call(ctx, base, actor_get_current_grenade_properties, actorHandle);
    if (grenades == 0 || Load16(grenades + kKnowsHowToThrow) == 0xFFFF)
        return kNone;
    // Its last grenade must be long enough ago
    if (const uint32_t lastTime = Load32(actor + kLastGrenade); lastTime != kNone)
    {
        const uint32_t age = Now(ctx) - lastTime;
        const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
        Call(ctx, base, actor_get_grenade_delay, actorHandle);
        if (Single(ToReal(age) * secondsPerTick) < ctx.f1.f64)
            return kNone;
    }
    // It throws by chance, but always with a certain skull, or right after its squad has got a new task
    const bool wants = SkullIsOn(ctx, kCatch) || Random(ctx) < Real(grenades + kChance);
    if (!True(Call(ctx, base, actor_squad_task_recently_started, actorHandle, wants ? 1u : 0u)))
        return kNone;
    if (!True(Call(ctx, base, actor_try_throwing_grenade, actorHandle, view + 24, kNone, 0u)))
        return kNone;
    Call(ctx, base, actor_say, actorHandle, speech::kFlushesOut, kNone);
    // The leader of its task tells the others to do the same
    if (const uint32_t squadHandle = Load32(actor + 48); squadHandle != kNone)
    {
        const uint32_t squad = TlsElement(ctx, tls::kSquads, squadHandle, kSquadSize);
        if (True(Call(ctx, base, objective_task_reference_valid, squad)))
            Call(ctx, base, ai_task_leader_order_grenades, uint32_t(Load16(squad + 96)), uint32_t(Load16(squad + 98)));
    }
    return kNone;
})

// An actor was surprised by an enemy: it retreats.
//   In:  r3 actorHandle: the actor
//        r4 state: the state for the retreat: {.., +36 1 = from a certain one, +40 from whom, +44 what it says}
//   Out: r3 = 82 (retreat) if so, otherwise -1
H3_REPLACE_INT(8253A3C8, impulse_surprise_retreat, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Short(actor + 1308) <= 0)
        return kNone;
    // Who has surprised it? They must be a danger
    const uint32_t knownHandle = Load32(actor + 1312);
    if (knownHandle == kNone || Load8(SharedOf(ctx, Known(ctx, knownHandle)) + 45) == 0)
        return kNone;
    // Retreat from this one, and say nothing about it
    Store32(state + 40, knownHandle);
    Store8(state + 36, 1);
    Store16(state + 44, kNone);
    return behaviors::kRetreat;
})

// An actor has no leader any more: maybe it retreats.
//   In:  r3 actorHandle: the actor
//        r4 state: the state for the retreat: {.., +36 1 = from a certain one, +40 from whom, +44 what it says}
//   Out: r3 = 82 (retreat) if so, otherwise -1
H3_REPLACE_INT(8253A460, impulse_leader_dead_retreat, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kChance = 44;
    const uint32_t actor = Actor(ctx, actorHandle);
    // Only two kinds have leaders: Grunts an Elite, Brutes a Prophet. Is one of them still in the group?
    for (uint32_t member = Load32(TlsElement(ctx, kActorSquads, Load32(actor + 108), kGroupSize) + 32); member != kNone;)
    {
        const uint32_t other = Actor(ctx, member);
        if (Load16(other + 4) == Load16(kLeaderKinds + SignedShort(actor + 4) * 2))
            return kNone;
        member = Load32(other + 112);
    }
    // It happens by chance, but always with a certain skull
    const uint32_t properties = Call(ctx, base, actor_get_retreat_properties, actorHandle);
    if (!SkullIsOn(ctx, kToughLuck) && properties != 0 && !(Random(ctx) < Real(properties + kChance)))
        return kNone;
    Store32(state + 40, Load32(actor + kEnemyKnown));
    Store16(state + 44, speech::kLeaderIsDead);
    Store8(state + 36, 1);
    return behaviors::kRetreat;
})

// One of its kind died: maybe an actor retreats. More likely if it happened twice in short time.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 82 if so, otherwise -1
H3_REPLACE_INT(8253A5D0, impulse_peer_dead_retreat, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kChance = 48, kChanceSoonAgain = 52, kLastTime = 1060;
    double chance = Real(kOne);
    if (const uint32_t properties = Call(ctx, base, actor_get_retreat_properties, actorHandle); properties != 0)
    {
        // Did it see another one die in the last two seconds?
        const uint32_t age = Now(ctx) - Load32(Actor(ctx, actorHandle) + kLastTime), twoSeconds = SignedShort(TlsSlot(ctx, kGameTime) + 4) * 2;
        chance = Real(properties + (int32_t(age) < int32_t(twoSeconds) ? kChanceSoonAgain : kChance));
    }
    const bool retreats = Random(ctx) < chance;
    Store32(Actor(ctx, actorHandle) + kLastTime, Now(ctx));
    return retreats ? behaviors::kRetreat : kNone;
})

// An actor that can't get away hides and waits for its enemy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 96 (ambush) if so, otherwise -1
H3_REPLACE_INT(8253A6B8, impulse_nowhere_to_run_ambush, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t wish = Call(ctx, base, behavior_flee_wants, actorHandle);
    if (int16_t(wish) >= 3 && Load32(Load32(kLastRetreatRecord) + 8) == Load32(kBehaviorRound))
    {
        Store8(Actor(ctx, actorHandle) + 821, 1);
        return behaviors::kAmbush;
    }
    return kNone;
})

// Begins to retreat, and says so.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 1 = from a certain one, +40 from whom, +44 what it says}
//   Out: r3 = 1
H3_REPLACE_INT(8253AA28, behavior_retreat_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kIsFromOne = 36, kFromWhom = 40, kLine = 44;
    const uint32_t actor = Actor(ctx, actorHandle);
    uint32_t line = kNone;
    if (Load8(state + kIsFromOne) != 0)
    {
        Store32(actor + kFearedKnown, Load32(state + kFromWhom));
        line = Load16(state + kLine);
    }
    else
    {
        // From its enemy
        const uint32_t enemy = Load32(actor + kEnemyKnown);
        Store32(actor + kFearedKnown, enemy);
        Store32(state + kFromWhom, enemy);
    }
    // Say something about them
    if (const uint32_t feared = Load32(actor + kFearedKnown); feared != kNone)
        Call(ctx, base, actor_say, actorHandle, int16_t(line) == -1 ? speech::kRetreats : line, Load32(Known(ctx, feared) + kObject));
    return 1;
})

// Ends the retreat.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(8253AAD8, behavior_retreat_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    Store32(Actor(ctx, actorHandle) + 1204, kNone);
    return ctx.r3.u32;
})

// An actor sees its enemy: it tells the others where that one is.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -1
H3_REPLACE_INT(8253AD70, impulse_refresh_target, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 61) == 0)
        return kNone;
    // Everybody near it learns where the enemy is
    if (const uint32_t enemy = Load32(actor + kEnemyKnown); enemy != kNone)
        Call(ctx, base, actor_learn_and_tell_about_object, actorHandle, Load32(Known(ctx, enemy) + kObject), enemy);
    return kNone;
})

// An actor senses an enemy near it that it can't see, points at it, and tells the others.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -1
H3_REPLACE_INT(8253ADE8, impulse_sense_target, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    constexpr uint32_t kSeesWell = 5, kPoints = 61, kPointsWhileSearching = 62, kLastSensed = 764;
    const uint32_t actor = Actor(ctx, actorHandle);
    uint32_t found = Load32(actor + kEnemyKnown);
    if (found == kNone)
    {
        // Is there somebody near who can't be seen? Take the nearest one
        const uint32_t target = frame.Address(0), own = frame.Address(64);  // {the head, +12 the middle, ..}
        const double farthest = Real(kFarthest);
        double nearest = Real(kLargest);
        for (uint32_t handle = Load32(actor + kFirstKnown), next = 0; handle != kNone; handle = next)
        {
            const uint32_t known = Known(ctx, handle);
            next = Load32(known + kNextKnown);
            if (Load8(LastSeen(ctx, known) + 100) != 0 || Load8(SharedOf(ctx, known) + 43) == 0)
                continue;
            Call(ctx, base, object_aim_state_get, Load32(known + kObject), target);
            Call(ctx, base, actor_damage_or_copy, actorHandle, target + 12, own);
            const auto Away = [&](uint32_t i) { return Single(Real(target + 12 + i) - Real(own + 12 + i)); };
            const double x = Away(0), y = Away(4), z = Away(8);
            const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
            if (distance < nearest && distance < farthest)
            {
                nearest = distance;
                found = handle;
            }
        }
    }
    if (found != kNone)
    {
        const uint32_t known = Known(ctx, found), view = OwnView(ctx, known);
        // If it doesn't see them, it points there
        if (view == 0 || Short(view + 2) < int32_t(kSeesWell))
        {
            const bool searches = int16_t(Call(ctx, base, actor_find_behavior_depth, actorHandle, behaviors::kSearch)) != -1;
            Call(ctx, base, actor_make_gesture, actorHandle, searches ? kPointsWhileSearching : kPoints, 0u, 0u);
        }
        Call(ctx, base, actor_learn_and_tell_about_object, actorHandle, Load32(known + kObject), found);
    }
    Store32(actor + kLastSensed, Now(ctx));
    return kNone;
})

// Tells whether an actor still ends its search, or begins again.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 56 to search again, -1 if it is there, otherwise -2
H3_REPLACE_INT(8253B368, behavior_postsearch_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Has it a new reason to search?
    if (int16_t(Call(ctx, base, behavior_search_wants, actorHandle)) > 0)
        return behaviors::kSearch;
    return Load16(Actor(ctx, actorHandle) + 1828) == kIsThere ? behaviors::kIsOver : behaviors::kGoOn;
})

// Chooses a place where an actor goes after a search.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(8253B3E8, behavior_postsearch_decide, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5968);
    constexpr uint32_t kChoiceSize = 5924, kAfterSearch = 8;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 1836) != 0 || Load8(actor + 60) == 0)
        return 1;
    const uint32_t isNew = frame.Address(0), memoryAt = frame.Address(4), choice = frame.Address(16);
    const uint32_t memory = Call(ctx, base, shared_buffer_take);
    Store32(memoryAt, memory);
    // What to look for: {(2 bytes) why, ..}
    Call(ctx, base, memory_fill, choice, 0u, kChoiceSize);
    Store16(choice, kAfterSearch);
    Store8(choice + 21, 1);
    Store16(choice + 1982, 1);
    Store8(choice + 1980, 1);
    const uint32_t place = Call(ctx, base, actor_choose_position, actorHandle, choice, 0u, 0u, memory, isNew);
    // Go there, if there is one
    if (place != Load32(kNothing))
        Call(ctx, base, actor_set_firing_position, actorHandle, place, 0u, kNone, Load8(isNew) == 0 ? 0 : memory, 1u);
    Call(ctx, base, shared_buffer_release, memoryAt);
    return 1;
})

// What an actor does each moment after a search.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(8253B4F0, behavior_postsearch_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    Store8(Actor(ctx, actorHandle) + 1625, 1);
    return ctx.r3.u32;
})

// An actor leaves those who search together: if it went ahead, nobody does now.
//   In:  r4 state: the behavior's state: {.., +36 what they do together}
//        r5 member: the actor
// (name unconfirmed)
H3_REPLACE_INT(8253BCE8, search_member_leaves, {
    const uint32_t state = ctx.r4.u32, member = ctx.r5.u32;
    const uint32_t jointHandle = Load32(state + 36);
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, jointHandle, 204);
    if (Load32(joint + 148) != member)
        return ctx.r3.u32;
    Store32(joint + 148, kNone);
    return ctx.r3.u32;
})

// Those who search together don't have somebody who goes ahead any more, if they are in the first part of it.
//   In:  r4 state: the behavior's state: {.., +36 what they do together}
// (name unconfirmed)
H3_REPLACE_INT(8253BD20, search_leader_is_done, {
    const uint32_t state = ctx.r4.u32;
    const uint32_t jointHandle = Load32(state + 36);
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, jointHandle, 204);
    if (Load16(joint + 164) != 1)
        return ctx.r3.u32;
    Store32(joint + 148, kNone);
    return ctx.r3.u32;
})

// An actor can't reach its enemy: it goes into cover.
//   In:  r3 actorHandle: the actor
//        r4 state: the state for the cover
//   Out: r3 = 66 (self preservation) if so, otherwise -1
H3_REPLACE_INT(8253C4B8, impulse_unreachable_enemy_cover, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kDangerLimit = 64, kReason = 76;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 834) != 0)
        return kNone;
    const uint32_t enemy = Load32(actor + kEnemyKnown);
    if (enemy == kNone)
        return kNone;
    // Its tag says how much danger is too much
    const uint32_t properties = Call(ctx, base, actor_get_cover_properties, actorHandle);
    if (properties == 0)
        return kNone;
    // The enemy stands on something where the actor can't go, and is dangerous (+1432)
    if (!True(Call(ctx, base, prop_is_attached, enemy)) || Real(actor + 1432) < Real(properties + kDangerLimit))
        return kNone;
    return HideBecause(state, kReason);
})

// An actor lost its shield: maybe it goes into cover.
//   In:  r3 actorHandle: the actor
//        r4 state: the state for the cover
//   Out: r3 = 66 (self preservation) if so, otherwise -1
H3_REPLACE_INT(8253C780, impulse_shield_depleted_cover, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kFights = 7, kChance = 72, kReason = 80;
    const uint32_t properties = Call(ctx, base, actor_get_cover_properties, actorHandle), actor = Actor(ctx, actorHandle);
    // Not if it hides or retreats already
    if (properties == 0 || Load8(actor + 834) != 0 || Load8(actor + 832) != 0 || (Load8(actor + 835) & 1) != 0)
        return kNone;
    if (int16_t(Call(ctx, base, actor_target_memory_get, actor)) < int32_t(kFights))
        return kNone;
    // It happens by chance, but always with a certain skull
    if (!SkullIsOn(ctx, kToughLuck) && !(Random(ctx) < Real(properties + kChance)))
        return kNone;
    return HideBecause(state, kReason);
})

// An actor was stunned: for a while it can only stagger. How long depends on how hard it was hit.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left, .., +40 the direction}
//   Out: r3 = 1 if it can be stunned
H3_REPLACE_INT(8253CC08, behavior_stunned_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kIsHit = 1316, kHowHard = 1320, kFromWhere = 1324, kStunTime = 84;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + kIsHit) == 0)
        return 0;
    // Its tag says how long: at least, and at most. 0 for those that can't be stunned
    const uint32_t properties = Call(ctx, base, character_get_vitality_properties, Load32(actor + 92));
    const double least = Real(properties + kStunTime), most = Real(properties + kStunTime + 4);
    if (!(most > Real(kZero)))
        return 0;
    // The harder it was hit, the longer
    const double more = Single(Random(ctx) * Single(most - least));
    Store16(state + 36, Ticks(ctx, Single(more * Real(actor + kHowHard) + Real(properties + kStunTime))));
    Copy(state + 40, actor + kFromWhere, 12);
    return 1;
})

// What a stunned actor does each moment: it staggers in the direction of the hit.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left, .., +40 the direction}
H3_REPLACE_INT(8253CD38, behavior_stunned_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTime = 36, kWay = 40, kStunnedAnimations = 186;  // "stunned"
    Store16(state + kTime, Load16(state + kTime) - 1u);
    const uint32_t actor = Actor(ctx, actorHandle);
    Store32(actor + 1572, kStunnedAnimations);
    // Only as long as it still looks there
    if (Single(Real(state + kWay) * Real(actor + 940) + Single(Real(state + kWay + 8) * Real(actor + 948)
            + Single(Real(state + kWay + 4) * Real(actor + 944)))) > std::bit_cast<double>(Load64(kStillLooksThere)))
    {
        Store8(actor + 1568, 1);
        Copy(actor + 1576, state + kWay, 12);
    }
    Store8(actor + 1636, 0);
    LookAt(actor, wishes::kAims, wishes::kWayAhead);
    return ctx.r3.u32;
})

// Tells whether an actor is still stunned.
//   In:  r4 state: the behavior's state: {.., +36 time left}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(8253CDD8, behavior_stunned_check, {
    const uint32_t state = ctx.r4.u32;
    const uint32_t chosen = Short(state + 36) <= 0 ? behaviors::kIsOver : behaviors::kGoOn;
    return Signed16(chosen);
})

// Begins to shoot at the place where an enemy was seen last.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 when it began, +40 the place, .., +56 how long it shoots, +58 how long it stays}
//   Out: r3 = 1 if the actor knows such a place
H3_REPLACE_INT(8253CF00, behavior_suppressing_fire_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kBegan = 36, kPlace = 40, kTimeToShoot = 56, kTimeToStay = 58;
    const uint32_t properties = Call(ctx, base, actor_get_presearch_properties, actorHandle);
    const uint32_t known = Known(ctx, Load32(Actor(ctx, actorHandle) + kEnemyKnown)), seen = LastSeen(ctx, known), view = OwnView(ctx, known);
    // It must have seen itself where the enemy hides
    if (view == 0 || properties == 0 || Load32(view + 16) == kNone)
        return 0;
    // Shoot for a time from its tag, or up to two seconds longer. The second time is between two numbers of the tag
    const double first = Random(ctx), second = Random(ctx);
    const double shootTime = Single(first * Real(kTwo) + Real(properties + 8)), stayTime = Between(second, properties + 28);
    // At the height of the enemy's head (+64, and +12 where they stand)
    Copy(state + kPlace, view + 24, 16);
    StoreFloat(state + kPlace + 8, Single(Single(Real(seen + 64) - Real(seen + 12)) + Real(state + kPlace + 8)));
    ForgetDestination(ctx, base, Actor(ctx, actorHandle));
    Store16(state + kTimeToShoot, Ticks(ctx, shootTime));
    Store32(state + kBegan, Now(ctx));
    Store16(state + kTimeToStay, Ticks(ctx, stayTime));
    return 1;
})

// Tells how much an actor with a vehicle wants to fetch a player who waits for it.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if one waits for more than two seconds, otherwise 0
H3_REPLACE_INT(8253FA18, behavior_vehicle_player_pickup_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kWaits = 1420, kSince = 1422, kStateSize = 44, kPlayerSize = 880, kTeam = 312, kWants = 3;
    const uint32_t actor = Actor(ctx, actorHandle), number = SignedShort(actor + kWaits);
    if (number == kNone)
        return 0;
    const uint32_t waited = SignedShort(actor + kSince), room = frame.Address(0);
    // The original converts the number on the stack, and leaves it there
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    Store64(room, uint64_t(int64_t(int32_t(ticksPerSecond))));
    const uint32_t longEnough = Ticks(ctx, Real(kTwo));
    Store32(room, longEnough);
    if (int32_t(waited) <= int32_t(longEnough))
        return 0;
    // Who is it? Nobody drives an enemy around
    const uint32_t player = Load32(TlsSlot(ctx, tls::kAiPlayerStates) + number * kStateSize);
    if (player == kNone)
        return 0;
    const uint32_t areEnemies = Call(ctx, base, teams_are_enemies, SignedShort(actor + 32), Load32(TlsElement(ctx, kPlayers, player, kPlayerSize)
        + kTeam));
    return True(areEnemies) ? 0 : kWants;
})

// Begins to fetch a player with a vehicle, if the teams are friends.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1 if so
H3_REPLACE_INT(8253FB18, behavior_vehicle_player_pickup_begin, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
    {
        // At first it has no goal.
        const uint32_t actor2 = Actor(ctx, actorHandle);
        ForgetDestination(ctx, base, actor2);
        return 1;
    }
    const uint32_t team = SignedShort(Actor(ctx, actorHandle) + 32);
    uint32_t areEnemies = 0;
    if (team != 1)
    {
        // Do the two teams fight each other?
        areEnemies = 1;
        if (team != kNone && team <= 15)
        {
            const uint32_t row = team << 4;
            const uint32_t bitNumber = row + 1;
            areEnemies = (((Load32(((uint32_t(int32_t(bitNumber) >> 5) + 89) << 2) + TlsSlot(ctx,
                kTeams))) & ShiftBit(bitNumber & 0x1F)) == 0 ? 1u : 0u);
        }
    }
    if (True(areEnemies))
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actor);
    return 1;
})

// Tells whether an actor still fetches a player.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(8253FC20, behavior_vehicle_player_pickup_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    if (Load16(Actor(ctx, actorHandle) + 1420) != 0xFFFF)
        return behaviors::kGoOn;
    return behaviors::kIsOver;
})
