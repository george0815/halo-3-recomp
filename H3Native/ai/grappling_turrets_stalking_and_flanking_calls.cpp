// Functions for actors that pull themselves to an enemy, set up a turret, follow an enemy unseen, come from the side, sleep, and for the
// tables of squads and their groups.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820BBF40, prop_reference_record_initialize);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820E5898, equipment_definition_get_type);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211BB78, actor_target_memory_get);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(823282F0, unit_cancel_weapon_pickup);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251A178, actor_set_vehicle_seat);
H3_GAME_FUNCTION(82544CD0, actor_has_grapple_markers);
H3_GAME_FUNCTION(82545D28, behavior_stalk_wants);
H3_GAME_FUNCTION(825484D8, actor_command_script_is_done);
H3_GAME_FUNCTION(8254A0A8, squads_tie_to_groups);
H3_GAME_FUNCTION(8254A408, squad_new);
H3_GAME_FUNCTION(8254BD20, vehicle_set_squad);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(82552FE0, prop_get_player_direction);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::ForgetDestination;
    using h3::native::ai::wishes::LookAt;
    using h3::native::ai::wishes::LookAtVector;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace behaviors = h3::native::behaviors;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kStalkNear = 0x82022C0C;  // 2.5: nearer than this it hides
    constexpr uint32_t kFive = 0x82024264;  // 5.0: a distance, or seconds
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kFlankNumber1 = 0x82024448;  // 25.0: how the places are valued
    constexpr uint32_t kFlankNumber2 = 0x82026480;  // 8.0: how the places are valued
    constexpr uint32_t kLooksRight = 0x820265BC;  // 0.9: how well the direction must fit to put the turret down
    constexpr uint32_t kGrappleSeconds = 0x8202A1A4;  // 4.0: how many seconds the pull lasts at most
    constexpr uint32_t kStalkAttack = 0x8202B210;  // 1.25: nearer than this it attacks
    constexpr uint32_t kFlankNumber3 = 0x820397E4;  // 6.0: how the places are valued
    constexpr uint32_t kStalkFar = 0x82058A14;  // 3.75: farther than this it goes after the enemy again
    constexpr uint32_t kStalkHide = 0x82058A54;  // 1.75: nearer than this it looks for a place to hide
    constexpr uint32_t kNothing = 0x8272D274;  // the handle of nothing
    constexpr uint32_t kGrappleRecord = 0x8272DA78;  // where the time of the last pull is kept
}

// Tells how much an actor wants to pull itself to its enemy: not too far away, not too often, and by chance.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if so, otherwise 0
H3_REPLACE_INT(82544D78, behavior_grapple_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Actor(ctx, actorHandle);
    // Only with an enemy
    if (Load32(actor + 1196) == kNone)
        return 0;
    const uint32_t hasGrappleMarkers = Call(ctx, base, actor_has_grapple_markers, actorHandle);
    // Its body needs places for the rope.
    if (!True(hasGrappleMarkers))
        return 0;
    const uint32_t knownHandle = Load32(actor + 1196);
    const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60);
    const uint32_t hasMarkers = Call(ctx, base, prop_reference_position, known);
    // The enemy must be something that a rope can pull: it stands on the ground, or it is a vehicle
    if (Load32(hasMarkers + 68) == kNone && Load8(ObjectEntry(ctx, Load32(known + 16)) + 3) != 1)
        return 0;
    const uint32_t chargeProperties = Call(ctx, base, actor_get_charge_properties, actorHandle);
    // The enemy must be near enough; then it happens by chance.
    if (chargeProperties == 0)
        return 0;
    const double x = Real(actor + 856);
    const double targetX = Real(hasMarkers + 4);
    const double targetY = Real(hasMarkers + 8);
    const double y = Real(actor + 860);
    const double differenceY = Single(targetY - y);
    const double differenceX = Single(targetX - x);
    // How far is it, seen from above?
    if (!(Single(std::sqrt(Single(differenceY * differenceY + Single(differenceX * differenceX)))) > Real(chargeProperties
        + 4)))
    {
        const uint32_t lastTime = Load32(actor + 720);
        // The last time must be long enough ago
        if (lastTime != kNone)
        {
            const double pauseSeconds = Real(chargeProperties + 24);
            const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
            const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
            if (!((Single(ToReal(now - lastTime) * secondsPerTick)) > pauseSeconds))
                return 0;
        }
        ctx.f1.f64 = Real(chargeProperties + 8);
        Call(ctx, base, tick_part_of_second);
        const double chance = ctx.f1.f64;
        // The next random number of the game's own row, which is the same each time a film is played
        const double newSeedUnit = NextRandomUnit(TlsSlot(ctx, tls::kRandomState));
        if (newSeedUnit < chance)
            return 3;
    }
    return 0;
})

// Begins to pull itself to the enemy.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36, +40 when it began, +44 when it was pulled, +48 1 = it is pulled, +52 the enemy}
//   Out: r3 = 1
H3_REPLACE_INT(82544F08, behavior_grapple_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Nothing was done yet; it begins now, with this enemy
    Store8(state + 36, 0);
    Store8(state + 48, 0);
    Store32(state + 40, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store32(state + 44, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store32(state + 52, Load32(Actor(ctx, actorHandle) + 1196));
    const uint32_t actor = Actor(ctx, actorHandle);
    // It stands still for that
    ForgetDestination(ctx, base, actor);
    return 1;
})

// Tells whether an actor still pulls itself to its enemy.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +40 when it began, +44 when it was pulled, +48 1 = it is pulled, +52 the enemy}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82544FA0, behavior_grapple_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kVehicle = 1;  // a kind of object: vehicles can be pulled in any case
    // When it ends: note in which round of the behaviors that was
    const auto End = [&] {
        Store32(Load32(kGrappleRecord) + 8, Load32(kBehaviorRound));
        return behaviors::kIsOver;
    };
    const uint32_t actor = Actor(ctx, actorHandle);
    // Still the same enemy, and does its body still have places for the rope?
    if (Load32(actor + 1196) != Load32(state + 52) || Load32(actor + 1196) == kNone || !True(Call(ctx, base, actor_has_grapple_markers, actorHandle)))
        return End();
    const uint32_t known = TlsElement(ctx, kProps, Load32(actor + 1196), 60), place = Call(ctx, base, prop_reference_position, known);
    // Its body still does what it was told (the gesture): wait
    if (True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return behaviors::kGoOn;
    // Can the enemy still be pulled?
    if (Load32(place + 68) == kNone && Load8(ObjectEntry(ctx, Load32(known + 16)) + 3) != kVehicle)
        return End();
    // {.., +16 how far away the enemy may be, +20 how long it may take before it pulls}
    const uint32_t properties = Call(ctx, base, actor_get_charge_properties, actorHandle);
    const auto IsTooLong = [&](uint32_t since, uint32_t seconds) {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const uint32_t ticks = ToWhole(Single(ToReal(SignedShort(time + 4)) * Real(seconds) + Real(kHalf)));  // to the nearest whole number
        return int32_t(Load32(time + 12) - since) > int32_t(ticks);
    };
    if (Load8(state + 48) != 0)
        return IsTooLong(Load32(state + 44), kGrappleSeconds) ? End() : behaviors::kGoOn;
    // It doesn't pull yet: the enemy may not be too far away, and it may not take too long
    const double x = Single(Real(place + 4) - Real(actor + 856)), y = Single(Real(place + 8) - Real(actor + 860));
    if (Single(std::sqrt(Single(y * y + Single(x * x)))) > Real(properties + 16) || IsTooLong(Load32(state + 40), properties + 20))
        return End();
    return behaviors::kGoOn;
})

// The enemy is gone.
//   In:  r4 state: the behavior's state: {.., +52 the enemy}
//        r5 knownHandle: who is gone
// (name unconfirmed)
H3_REPLACE_INT(825455D8, behavior_grapple_forget, {
    const uint32_t state = ctx.r4.u32, knownHandle = ctx.r5.u32;
    if (Load32(state + 52) != knownHandle)
        return ctx.r3.u32;
    Store32(state + 52, kNone);
    return ctx.r3.u32;
})

// Begins to set up a turret that the actor carries.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36, +40 the turret, .., +56 1 = there is a direction}
//   Out: r3 = 1
H3_REPLACE_INT(825455F0, behavior_deploy_turret_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actor);
    // No turret yet, and no direction for it
    Store8(state + 36, 0);
    Store32(state + 40, kNone);
    Store8(state + 56, 0);
    return 1;
})

// Tells whether an actor still sets up a turret. At the place it puts it down, and then sits down at it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 1 = it puts it down, +40 the turret, +44 the direction, +56 1 = there is one, +57 1 =
//          a script asked for it}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82545660, behavior_deploy_turret_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kOrderSize = 52, kPutDown = 38, kGetIn = 17;         // orders for the body
    constexpr uint32_t kHasArrived = 2, kSeatSize = 228, kIsGunner = 1 << 3;  // how the actor moves; seats of the turret
    const uint32_t actor = Actor(ctx, actorHandle);
    // Without an enemy only if a script wants it
    if (Load32(actor + 1196) == kNone && Load8(state + 57) == 0)
        return behaviors::kIsOver;
    // On the way still, or busy with a gesture: go on
    if (Load16(actor + 1828) != kHasArrived)
        return behaviors::kGoOn;
    const bool hasTurretInHand = Load8(actor + 826) != 0;
    if (True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return behaviors::kGoOn;
    if (hasTurretInHand)
    {
        // At the place: put the turret down. If it shall point in a certain direction, the actor has to look there (the cosine between both)
        const uint32_t hasDirection = Load8(state + 56), direction = state + 44, looksTo = actor + 940, order = frame.Address(0);
        if (hasDirection != 0
            && !(Single(Real(direction) * Real(looksTo) + Single(Real(direction + 8) * Real(looksTo + 8)
                + Single(Real(direction + 4) * Real(looksTo + 4)))) > Real(kLooksRight)))
            return behaviors::kGoOn;
        // {which order, +4 (byte) has a direction, .., +8 the direction}
        SetToZero(order, kOrderSize);
        Store32(order, kPutDown);
        Store8(order + 4, hasDirection);
        if (hasDirection != 0)
            Copy(order + 8, direction, 12);
        Store8(state + 36, Call(ctx, base, object_submit_action, Load32(actor + 20), order));
        return behaviors::kGoOn;
    }

    // The turret stands: get into it. Which seat of the turret is for the one who shoots?
    const uint32_t turret = Load32(state + 40);
    if (turret == kNone)
        return behaviors::kIsOver;
    const uint32_t definition = TagData(Load32(Data(ctx, turret)));
    uint32_t seat = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 672)) && seat == kNone; ++i)
        if ((Load32(Load32(definition + 676) + i * kSeatSize) & kIsGunner) != 0)
            seat = i;
    if (seat == kNone || Call(ctx, base, unit_rider_in_seat, turret, seat) != kNone)
        return behaviors::kIsOver;
    // Nobody sits there: note that it goes into this vehicle, and tell its body {which order, +4 the vehicle, +8 (2 bytes) the seat, ..}
    const uint32_t order = frame.Address(64);
    SetToZero(order, kOrderSize);
    Call(ctx, base, actor_set_vehicle_to_enter, actorHandle, turret, 1u);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, actor_set_vehicle_seat, actorHandle, Load32(state + 40), seat, 0u, 1u);
    Store32(order, kGetIn);
    Store32(order + 4, Load32(state + 40));
    Store16(order + 8, seat);
    Store8(order + 10, 0);
    Store8(order + 11, 0);
    Call(ctx, base, object_submit_action, Load32(actor + 20), order);
    return behaviors::kIsOver;
})

// Chooses the place for a turret: the point of a script, or the best one that the map has.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +44 the direction, +56 (byte) 1 = there is one, +57 (byte) 1 = a script asked for it, +60 the
//          script's point: its set in the upper half, its number in the lower half}
//   Out: r3 = 1 if there is one
H3_REPLACE_INT(825458F8, behavior_deploy_turret_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr uint32_t kOnItsWay = 1, kIsThere = 2;                        // how far it is (+1828)
    constexpr uint32_t kPointSets = 1064, kSetBytes = 52, kPointBytes = 60;  // the points for scripts in the level's tag
    constexpr uint32_t kChoiceBytes = 5924, kForTurret = 4;                 // what matters for choosing a place
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6208);
    // Only when it is time to decide anew, and not while it is on the way or there
    if (Load8(actor + 60) == 0 || (Load8(actor + 1836) != 0 && Load16(actor + 1828) == kOnItsWay) || Load16(actor + 1828) == kIsThere)
        return 1;
    // Points the turret into a direction along the ground. Each place has an angle for it
    const auto PointTo = [&](uint32_t angleAt) {
        ctx.f1.f64 = Real(angleAt);
        Call(ctx, base, math_cosine);
        StoreFloat(state + 44, Single(ctx.f1.f64));
        ctx.f1.f64 = Real(angleAt);
        Call(ctx, base, math_sine);
        StoreFloat(state + 48, Single(ctx.f1.f64));
        StoreFloat(state + 52, Real(kZero));
        Store8(state + 56, 1);
    };
    const uint32_t goal = frame.Address(32), sector = frame.Address(4);
    if (Load8(state + 57) != 0)
    {
        // A script has named the point {.., +32 the place, +44 on what it is, +48 in which part of the map, +52 the angle}
        wishes::EmptyGoal(goal);
        const uint32_t place = frame.Address(16), which = Load32(state + 60);
        const uint32_t set = Load32(Load32(Load32(kScenario) + kPointSets) + 4) + (which >> 16) * kSetBytes;
        const uint32_t point = Load32(set + 36) + (which & 0xFFFF) * kPointBytes;
        Store32(sector, Load32(point + 48));
        Copy(place, point + 32, 16);
        Call(ctx, base, path_point_record_initialize, goal, place, sector);
        if (!True(Call(ctx, base, actor_set_destination, actorHandle, goal, 0u)))
            return 0;
        PointTo(point + 52);
        return 1;
    }

    // No script: look for the best place. First write down what matters
    const uint32_t memory = Call(ctx, base, shared_buffer_take), memoryAt = frame.Address(8), wanted = frame.Address(176),
        keepsMemory = frame.Address(0);
    Store32(memoryAt, memory);
    Call(ctx, base, memory_fill, wanted, 0u, kChoiceBytes);
    for (uint32_t at : { 21u, 23u, 86u, 2000u })
        Store8(wanted + at, 1);
    StoreFloat(wanted + 2004, Real(kZero));
    Store16(wanted, kForTurret);
    // Go there. It can happen that another place is taken
    uint32_t place = Call(ctx, base, actor_choose_position, actorHandle, wanted, goal, sector, memory, keepsMemory);
    if (place != Load32(kNothing))
        place = Call(ctx, base, actor_set_firing_position, actorHandle, place, goal, Load32(sector), Load8(keepsMemory) != 0 ? memory : 0, 1u);
    const bool isFound = place != Load32(kNothing);
    if (isFound)
        PointTo(Call(ctx, base, firing_position_get, place) + 36);
    else
        Store8(Actor(ctx, actorHandle) + 60, 0);
    Call(ctx, base, shared_buffer_release, memoryAt);
    return isFound ? 1 : 0;
})

// What an actor does each moment: at the place it looks in the right direction.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +44 the direction, .., +56 1 = there is one}
H3_REPLACE_INT(82545BD8, behavior_deploy_turret_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    // Only when it is there and has a direction
    if (Load16(actor + 1828) != 2)
        return ctx.r3.u32;
    if (Load8(state + 56) == 0)
        return ctx.r3.u32;
    LookAtVector(actor, wishes::kAimsAndTurns, wishes::kDirection, state + 44);
    // Its whole body turns
    Store8(actor + 1567, 1);
    return ctx.r3.u32;
})

// A turret was put down by an actor: the behavior remembers it, and it belongs to the squad now.
//   In:  r3 actorHandle: the actor {.., +48 its squad, .., +628 (2 bytes each) where the state of each behavior lies, from +116 on, .., +826
//          (byte) 1 = carries a turret}
//        r4 the turret
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82545C50, actor_turret_was_deployed, {
    const uint32_t actorHandle = ctx.r3.u32, turret = ctx.r4.u32;
    constexpr uint32_t kIsVehicle = 1 << 1, kDeployTurret = 196;  // (turrets are vehicles, too)
    constexpr int32_t kMostBehaviors = 8;
    GuestFrame frame(ctx, base, 16);
    uint32_t last = actorHandle;
    if ((ShiftBit(Signed8(Load8(Data(ctx, turret) + 154))) & kIsVehicle) != 0)
    {
        // Behaviors lie on top of each other; find the one that sets up turrets. Now it knows which turret it has made
        if (const int32_t depth = int16_t(Call(ctx, base, actor_find_behavior_depth, actorHandle, kDeployTurret)); depth != -1)
        {
            const uint32_t actor = Actor(ctx, actorHandle);
            const bool isThere = depth >= 0 && depth < kMostBehaviors;
            const uint32_t state = isThere ? actor + 116 + SignedShort(actor + 628 + uint32_t(depth) * 2) : 0;
            Store32(state + 40, turret);
        }
        last = Call(ctx, base, vehicle_set_squad, turret, Load32(Actor(ctx, actorHandle) + 48));
    }
    Store8(Actor(ctx, actorHandle) + 826, 0);
    return last;
})

// Begins to follow an enemy unseen; the actor thinks only of this one.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state {.., +36 the enemy, +40 (byte) 1 = it hides, +41 (byte) 1 = it attacks}
//   Out: r3 = 1
H3_REPLACE_INT(82545D90, behavior_stalk_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr uint32_t kHoldsOnToEnemy = 4, kPropBytes = 60;
    GuestFrame frame(ctx, base, 64);
    // Begin from the start: no way, not hidden, this enemy
    ForgetDestination(ctx, base, actor);
    Store8(state + 40, 0);
    Store32(state + 36, Load32(actor + 1196));
    Store16(actor + 1188, Load16(actor + 1188) | kHoldsOnToEnemy);
    // Work out for all that it knows about how much they matter now
    for (uint32_t known = Load32(Actor(ctx, actorHandle) + 100), next = kNone; known != kNone; known = next)
    {
        next = Load32(TlsElement(ctx, kProps, known, kPropBytes) + 36);
        Call(ctx, base, actor_update_prop_importance, actorHandle, known);
    }
    return 1;
})

// Ends following an enemy.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82545E58, behavior_stalk_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    Store16(actor + 1188, SignedShort(actor + 1188) & 0xFFFFFFFB);
    return ctx.r3.u32;
})

// Tells whether an actor still follows its enemy unseen; begins again if there is another one, or if it is too far away.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state {.., +36 the enemy, +40 (byte) 1 = it hides, +41 (byte) 1 = it attacks}
//   Out: r3 = kGoOn, or kIsOver if it doesn't want to any more
H3_REPLACE_INT(82545E88, behavior_stalk_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (int16_t(Call(ctx, base, behavior_stalk_wants, actorHandle)) == 0)
        return behaviors::kIsOver;
    const uint32_t actor = Actor(ctx, actorHandle), enemy = Load32(actor + 1196);
    const auto BeginAgain = [&] {
        Store8(state + 40, 0);
        Store8(state + 41, 0);
        ForgetDestination(ctx, base, Actor(ctx, actorHandle));
    };
    // Another enemy than before
    if (enemy != Load32(state + 36))
    {
        Store32(state + 36, enemy);
        BeginAgain();
    }
    // How far away is the enemy? If it hides, that may be a little farther
    const double distance = Real(TlsElement(ctx, kProps, enemy, 60) + 52);
    if (Load8(state + 40) != 0)
    {
        if (distance > Real(kStalkFar))
            BeginAgain();
    }
    else if (distance < Real(kStalkNear))
        ForgetDestination(ctx, base, Actor(ctx, actorHandle));
    return behaviors::kGoOn;
})

// Sends an actor after its enemy, or to a place near it where nobody sees it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +40 1 = it hides}
//   Out: r3 = 1
H3_REPLACE_INT(82545FF0, behavior_stalk_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle), enemy = Load32(actor + 1196);
    constexpr uint32_t kPropBytes = 60, kIsEnemy = 1;                              // what it knows about others
    constexpr uint32_t kChoiceBytes = 5924, kMostAvoided = 32, kAvoidedBytes = 20;  // what matters for choosing a place
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6272);
    // Only when it is time to decide anew
    if (Load8(actor + 60) == 0)
        return 1;
    const double distance = Real(TlsElement(ctx, kProps, enemy, kPropBytes) + 52);
    if (distance > Real(kFive))
    {
        // Far away: just go nearer
        const uint32_t goal = wishes::EmptyGoal(frame.Address(16));
        Call(ctx, base, prop_reference_record_initialize, goal, enemy);
        StoreFloat(goal + 36, Real(kStalkNear));
        Call(ctx, base, actor_set_destination, actorHandle, goal, 0u);
        return 1;
    }
    // It doesn't hide yet, and the enemy isn't so near that it has to
    if (Load8(state + 40) == 0 && !(distance < Real(kStalkHide)))
        return 1;

    // Look for a place, far away from all enemies that it knows about {.., +112 how many, +116 {how far, where} for each}
    const uint32_t memory = Call(ctx, base, shared_buffer_take), memoryAt = frame.Address(4), wanted = frame.Address(272),
        avoidedCount = wanted + 112;
    Store32(memoryAt, memory);
    Call(ctx, base, memory_fill, wanted, 0u, kChoiceBytes);
    Store16(wanted, 0);
    for (uint32_t other = Load32(Actor(ctx, actorHandle) + 100); other != kNone && int32_t(Load32(avoidedCount)) < int32_t(kMostAvoided);)
    {
        const uint32_t known = TlsElement(ctx, kProps, other, kPropBytes);
        other = Load32(known + 36);
        if (Load8(known + 2) != kIsEnemy)
            continue;
        // Where it was seen the last time
        const uint32_t seen = Call(ctx, base, prop_reference_position, known), avoided = wanted + 116 + Load32(avoidedCount) * kAvoidedBytes;
        Copy(avoided + 8, seen + 4, 12);
        StoreFloat(avoided + 4, Real(kStalkFar));
        Store32(avoidedCount, Load32(avoidedCount) + 1);
    }
    const uint32_t where = frame.Address(128), sector = frame.Address(8), keepsMemory = frame.Address(0);
    const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, actorHandle, wanted, where, sector, memory, keepsMemory);
    if (place != Load32(kNothing))
        Call(ctx, base, actor_set_firing_position, actorHandle, place, where, Load32(sector), Load8(keepsMemory) != 0 ? memory : 0, 1u);
    Store8(state + 40, 1);
    Call(ctx, base, shared_buffer_release, memoryAt);
    return 1;
})

// What an actor does each moment while it follows its enemy: it sneaks, until it is near enough to attack.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +40 1 = it hides, +41 1 = it attacks}
H3_REPLACE_INT(82546248, behavior_stalk_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t knownHandle = Load32(actor + 1196);
    LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    // It hasn't begun to attack
    if (Load8(state + 41) == 0)
    {
        const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60);
        if (Load8(state + 40) == 0 || !(Real(known + 52) < Real(kStalkAttack)))
        {
            // Near: slowly
            if (Real(known + 52) < Real(kStalkNear))
                Store8(actor + 1629, 1);
            // It sneaks: walks, and crouches
            Store8(actor + 1624, 1);
            Store8(actor + 1628, 1);
            return ctx.r3.u32;
        }
    }
    // Near enough, and it came out of its place: attack
    Store8(state + 41, 1);
    Store8(actor + 1628, 1);
    return ctx.r3.u32;
})

// Begins to go around the enemy.
//   In:  r4 state: the behavior's state: {.., +36 1 = it needs a new place}
//   Out: r3 = 1
H3_REPLACE_INT(82546378, behavior_flank_begin, {
    const uint32_t state = ctx.r4.u32;
    Store8(state + 36, 1);
    return 1;
})

// Tells whether an actor still goes around its enemy: not if it was found out, or if it took too long.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state {.., +38 (2 bytes) for how many ticks}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82546388, behavior_flank_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr uint32_t kPropBytes = 60, kTrackingBytes = 256, kFlanks = 17;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // What does it know about how the enemy looks at it {.., +116 {.., +52 (byte) how sure the enemy is, .., +64 how far off it looks}}?
    const uint32_t trackingHandle = Load32(TlsElement(ctx, kProps, Load32(actor + 1196), kPropBytes) + 20);
    const uint32_t tracking = TlsElement(ctx, kTrackings, trackingHandle, kTrackingBytes);
    const uint32_t sight = trackingHandle != kNone && tracking != 0 ? tracking + 116 : 0;
    // It doesn't feel safe enough any more
    if (!(Real(actor + 1008) > Real(kZero)))
        return behaviors::kIsOver;
    const auto TicksOf = [&](uint32_t seconds) {
        return ToWhole(Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * Real(seconds) + Real(kHalf)));
    };
    const bool isFoundOut = sight != 0 && Real(sight + 64) < Real(kHalf) && int8_t(Load8(sight + 52)) > 2;
    if (!isFoundOut && Short(state + 38) <= int32_t(TicksOf(kThree)))
        return behaviors::kGoOn;
    // Found out, or it took longer than three seconds: stop, and don't do that again for five
    Call(ctx, base, actor_key_slot_set, actorHandle, kFlanks, Signed16(TicksOf(kFive)), 3u);
    return behaviors::kIsOver;
})

// Chooses the next place on the way around the enemy.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 1 = it needs a new place, +38 how long it is here}
//   Out: r3 = 1 if it goes on
H3_REPLACE_INT(82546538, behavior_flank_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6176);
    const uint32_t actor = Actor(ctx, actorHandle);
    // It has no place yet
    if (Load32(actor + 1488) == Load32(kNothing))
        Store8(state + 36, 1);
    else if (Load16(actor + 1828) == 2)
    {
        // Has the enemy noticed it?
        const uint32_t certainty = Call(ctx, base, actor_target_memory_get, actor);
        if (int16_t(certainty) <= 4)
            return 0;
        // Not found out: stay here for one second
        if (Load8(state + 36) == 0)
        {
            const uint32_t value = SignedShort(state + 38);
            const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
            Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksPerSecond))));
            const double half = Real(kHalf);
            const double ticks2 = ToReal(ticksPerSecond);
            const double rounded = Single(ticks2 + half);
            const uint32_t second = ToWhole(rounded);
            Store32(frame.Address(4), second);
            if (int32_t(value) > int32_t(second))
            {
                Store8(state + 36, 1);
                Call(ctx, base, actor_recent_value_add, actorHandle, Load32(actor + 1488), 0u);
            }
        }
    }
    // Look for a new place. First write down what matters
    if (Load8(actor + 60) == 0 || Load8(state + 36) == 0)
        return 1;
    Call(ctx, base, memory_fill, frame.Address(176), 0u, 5924u);
    StoreFloat(frame.Address(2432), Real(kThree));
    const uint32_t knownHandle = Load32(actor + 1196);
    Store8(frame.Address(246), 1);
    Store16(frame.Address(2158), 6);
    Store16(frame.Address(176), 0);
    StoreFloat(frame.Address(2436), Real(kFlankNumber3));
    StoreFloat(frame.Address(2440), Real(kFlankNumber2));
    StoreFloat(frame.Address(248), Real(kFlankNumber1));
    StoreFloat(frame.Address(252), Real(kTwo));
    // In which direction does the player look? Places beside and behind that are better
    const uint32_t hasDirection = Call(ctx, base, prop_get_player_direction, knownHandle, frame.Address(8));
    if (True(hasDirection))
    {
        const uint32_t directionX = Load32(frame.Address(8));
        Store8(frame.Address(2076), 1);
        Store8(frame.Address(2077), 1);
        Store32(frame.Address(2080), directionX);
        Store32(frame.Address(2084), Load32(frame.Address(12)));
        Store32(frame.Address(2088), Load32(frame.Address(16)));
    }
    // Not the same place as now
    const uint32_t lastPlace = Load32(actor + 1488);
    if (lastPlace != Load32(kNothing))
    {
        Store8(frame.Address(2108), 1);
        Store8(frame.Address(2109), 1);
        Store32(frame.Address(2110), lastPlace);
    }
    const uint32_t memory = Call(ctx, base, shared_buffer_take);
    Store32(frame.Address(8), memory);
    const uint32_t positionOrKeep = Call(ctx, base, actor_choose_position_or_keep, actorHandle, frame.Address(176), frame.Address(32),
        frame.Address(4), memory, frame.Address(0));
    // Go to the side of the player.
    if (positionOrKeep != Load32(kNothing))
    {
        const uint32_t choice = Load8(frame.Address(0)) == 0 ? 0 : memory;
        Call(ctx, base, actor_set_firing_position, actorHandle, positionOrKeep, frame.Address(32), Load32(frame.Address(4)), choice,
            1u);
        if (Load32(actor + 1488) == Load32(kNothing))
            Call(ctx, base, actor_recent_value_add, actorHandle, positionOrKeep, 0u);
        Store8(state + 36, 0);
    }
    Call(ctx, base, shared_buffer_release, frame.Address(8));
    return 1;
})

// Ends sitting or standing in a special way.
//   In:  r3 actorHandle: the actor
//   Out: r3 = nothing of use
H3_REPLACE_INT(82547E48, behavior_posture_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    return Call(ctx, base, actor_tell_unit_alertness, actorHandle);
})

// Tells how much an actor wants to fall asleep, by the record of what it does.
//   In:  r4 the record
//   Out: r3 = 3 if so, otherwise 0
H3_REPLACE_INT(82547FC0, behavior_fall_sleep_wants, {
    const uint32_t record = ctx.r4.u32;
    if (Load8(record) != 5)
        return 0;
    if (Load8(record + 1) != 9)
        return 0;
    if (Load16(record + 4) != 23)
        return 0;
    return 3;
})

// Ends falling asleep: the actor sleeps now.
//   In:  r3 actorHandle: the actor
//   Out: r3 = nothing of use
H3_REPLACE_INT(82548178, behavior_fall_sleep_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    Store16(Actor(ctx, actorHandle) + 770, 1);
    return Call(ctx, base, actor_tell_unit_alertness, actorHandle);
})

// Begins the usual thing that an actor does while nothing happens.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(82548308, behavior_activity_default_begin, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t actor = Actor(ctx, actorHandle);
    // If it has a body
    if (Load32(actor + 20) == kNone)
        return 1;
    Store8(frame.Address(1), 0);
    Store32(frame.Address(8), kNone);
    // Order 9 with a 1: the body moves a bit, as somebody does who has nothing to do
    Store32(frame.Address(4), 9);
    Store8(frame.Address(12), 1);
    Store8(frame.Address(0), 1);
    Call(ctx, base, motor_submit_task, Load32(actor + 20), frame.Address(0));
    return 1;
})

// Ends the usual thing that an actor does while nothing happens.
//   In:  r3 actorHandle: the actor
//   Out: r3 = nothing of use
H3_REPLACE_INT(82548380, behavior_activity_default_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t actor = Actor(ctx, actorHandle);
    // It has no body any more
    if (Load32(actor + 20) == kNone)
        return actorHandle;
    Store8(frame.Address(1), 0);
    Store32(frame.Address(8), kNone);
    // Order 9 with a 0: stop that
    Store8(frame.Address(12), 0);
    Store32(frame.Address(4), 9);
    Store8(frame.Address(0), 1);
    return Call(ctx, base, motor_submit_task, Load32(actor + 20), frame.Address(0));
})

// Tells how much an actor wants to do what the map gives it for the time while nothing happens.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if there is something, otherwise 0
H3_REPLACE_INT(82548568, behavior_activity_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load16(Actor(ctx, actorHandle) + 1352) == 0xFFFF)
        return 0;
    const uint32_t isDone = Call(ctx, base, actor_command_script_is_done, actorHandle);
    if (True(isDone))
        return 3;
    return 0;
})

// An actor uses its piece of equipment: throws it or sets it up, with a gesture.
//   In:  r3 actorHandle: the actor
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82549AC0, actor_spend_equipment, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 416);
    const uint32_t actor = Actor(ctx, actorHandle);
    // Which piece of equipment does its body carry?
    const uint32_t equipmentTag = Load32(Data(ctx, Load32(Data(ctx, Load32(actor + 20)) + 640)));
    const uint32_t equipmentType = Call(ctx, base, equipment_definition_get_type, equipmentTag, 0u);
    // Kind 2 has a grenade or something like that in it: then that is thrown
    const uint32_t objectTag = equipmentType == 2 ? Load32(Load32(TagData(equipmentTag) + 480) + 12) : equipmentTag;
    if (objectTag != kNone)
    {
        // Make the object, from this character
        Store16(frame.Address(340), 0);
        Store8(frame.Address(347), 0);
        Call(ctx, base, object_description_begin, frame.Address(0), objectTag, Load32(actor + 20), 0u);
        Store32(frame.Address(324), Load32(actor + 20));
        Store32(frame.Address(328), 177);
        Store32(frame.Address(332), 167);
        Call(ctx, base, object_new, frame.Address(0));
        // Throw it
        Call(ctx, base, actor_make_gesture, actorHandle, 796u, 0u, 0u);
    }
    // The body has none any more
    return Call(ctx, base, unit_cancel_weapon_pickup, Load32(actor + 20));
})

// Ties the squads and the groups of squads together: each group gets the lists of what is in it.
//   In:  r3 first: handed back if the map has no groups
//   Out: r3 = nothing of use
H3_REPLACE_INT(8254A0A8, squads_tie_to_groups, {
    const uint32_t first = ctx.r3.u32;
    constexpr uint32_t kGroupsHere = 896, kSquadsHere = 908;  // in the level's description: {how many, +4 where they are}
    constexpr uint32_t kFirstGroup = 4, kFirstSquad = 8, kNextGroup = 12, kOuterGroup = 16;  // in a group
    constexpr uint32_t kGroupOfSquad = 112, kNextSquad = 120;  // in a squad
    const uint32_t scenario = Load32(kScenario), groupCount = Load32(scenario + kGroupsHere), squadCount = Load32(scenario + kSquadsHere);
    const auto Group = [&](uint32_t group) { return TlsElement(ctx, tls::kSquadGroups, group, 36); };
    const auto Squad = [&](uint32_t squad) { return TlsElement(ctx, tls::kSquads, squad, 176); };
    // At first nothing has a member, and nobody a next one. The level says in which group each one is, or -1
    for (uint32_t i = 0; int32_t(i) < int32_t(groupCount); ++i)
    {
        const uint32_t group = Group(i);
        Store32(group + kFirstGroup, kNone);
        Store32(group + kFirstSquad, kNone);
        Store32(group + kNextGroup, kNone);
        Store32(group + kOuterGroup, SignedShort(Load32(scenario + kGroupsHere + 4) + i * 40 + 32));
    }
    for (uint32_t i = 0; int32_t(i) < int32_t(squadCount); ++i)
    {
        Store16(Squad(i) + kNextSquad, kNone);
        Store32(Squad(i) + kGroupOfSquad, SignedShort(Load32(scenario + kSquadsHere + 4) + i * 64 + 38));
    }
    // Groups that belong to other groups: put each one at the end of the outer group's list
    for (uint32_t i = 0; int32_t(i) < int32_t(groupCount); ++i)
    {
        const uint32_t outer = Load32(Group(i) + kOuterGroup);
        if (outer == kNone)
            continue;
        uint32_t last = 0;
        for (uint32_t inner = Load32(Group(outer) + kFirstGroup); inner != kNone; inner = Load32(last + kNextGroup))
            last = Group(inner);
        Store32(last != 0 ? last + kNextGroup : Group(outer) + kFirstGroup, i);
    }
    // The same with the squads
    for (uint32_t i = 0; int32_t(i) < int32_t(squadCount); ++i)
    {
        const uint32_t outer = Load32(Squad(i) + kGroupOfSquad);
        if (outer == kNone)
            continue;
        uint32_t last = 0;
        for (uint32_t squad = Load32(Group(outer) + kFirstSquad); squad != kNone; squad = SignedShort(last + kNextSquad))
            last = Squad(squad);
        if (last == 0)
            Store32(Group(outer) + kFirstSquad, i);
        else
            Store16(last + kNextSquad, i);
    }
    return int32_t(groupCount) > 0 ? Load32(ctx.r13.u32) : first;
})

// Makes the tables with the squads and their groups for a new map.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8254A2F0, squads_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 64);
    const uint32_t scenario = Load32(kScenario);
    // Empty both tables
    Store8(TlsSlot(ctx, tls::kSquads) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kSquads));
    Store8(TlsSlot(ctx, tls::kSquadGroups) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kSquadGroups));
    // One record for each squad of the level.
    for (uint32_t squadNumber = 0; int32_t(squadNumber) < int32_t(Load32(scenario + 908)); ++squadNumber)
        Call(ctx, base, squad_new, (squadNumber << 6) + Load32(scenario + 912));
    // One for each group.
    for (uint32_t groupNumber = 0; int32_t(groupNumber) < int32_t(Load32(scenario + 896)); ++groupNumber)
    {
        const uint32_t groups = Load32(scenario + 900);
        const uint32_t groupHandle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kSquadGroups));
        const uint32_t squadGroupsEntry = TlsElement(ctx, tls::kSquadGroups, groupHandle, 36);
        // It is empty: no groups and no squads in it, nobody alive
        Store32(squadGroupsEntry + 12, kNone);
        Store32(squadGroupsEntry + 4, kNone);
        Store32(squadGroupsEntry + 8, kNone);
        Store16(squadGroupsEntry + 24, kNone);
        Store16(squadGroupsEntry + 26, 0);
        Store8(squadGroupsEntry + 22, 0);
        Store16(squadGroupsEntry + 28, kNone);
        Store16(squadGroupsEntry + 30, kNone);
        Store16(squadGroupsEntry + 2, 0);
        Store8(squadGroupsEntry + 21, 0);
        const uint32_t outerGroup = Load16(groupNumber * 40 + groups + 32);
        Store32(squadGroupsEntry + 12, kNone);
        Store32(squadGroupsEntry + 16, Signed16(outerGroup));
    }
    // Then put them together
    return Call(ctx, base, squads_tie_to_groups);
})
