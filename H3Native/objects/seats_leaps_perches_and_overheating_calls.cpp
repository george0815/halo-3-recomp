// Functions for what characters and vehicles do with their bodies (their "motor", see types/motor_names.h): getting in and out,
// reloading, perching on a wall, leaping.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(820A05D8, weapon_any_trigger_is_held);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820BBCF0, basis_from_forward_with_up_fallback);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DB5A8, matrix4x3_to_orientation);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD7A8, motor_slot_begin);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E6C18, biped_plan_and_move);
H3_GAME_FUNCTION(820E8C70, biped_move);
H3_GAME_FUNCTION(820EE150, unit_draw_wanted_weapon);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(821031D8, unit_child_iterator_next);
H3_GAME_FUNCTION(8210B210, biped_update_on_ground);
H3_GAME_FUNCTION(8210FCB0, quaternion_interpolate);
H3_GAME_FUNCTION(8210FD50, quaternion_normalize);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(8219CDE0, quaternion_mix);
H3_GAME_FUNCTION(8219D0C8, placement_multiply);
H3_GAME_FUNCTION(8219D1F8, orientation_scale_from_node);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8232E0E0, vehicle_close_for_seat);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82356178, unit_get_combat_or_armored_mode);
H3_GAME_FUNCTION(823561F8, unit_begin_moving_animation);
H3_GAME_FUNCTION(82356738, unit_begin_body_movement);
H3_GAME_FUNCTION(82356830, unit_sit_down);
H3_GAME_FUNCTION(82356E80, unit_settle_in_seat);
H3_GAME_FUNCTION(82357718, unit_begin_task_with_animation);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(82361F60, unit_change_seat_animation);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(8237E5B0, unit_weapon_in_hand_is_overheated);
H3_GAME_FUNCTION(8237E6A8, unit_put_away_weapon);
H3_GAME_FUNCTION(8237F0E0, action_reload_begin);
H3_GAME_FUNCTION(8238B800, biped_perch_turn_and_move);
H3_GAME_FUNCTION(8238CD68, matrix4x3_from_axis_matrix);
H3_GAME_FUNCTION(8238CDD8, unit_plan_leap);
H3_GAME_FUNCTION(8238D000, biped_leap_begin_flight);
H3_GAME_FUNCTION(82395420, unit_begin_simple_animation);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace motor_tasks = h3::native::motor_tasks;
    namespace actions = h3::native::actions;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kTooFar = 0x820009E0;  // -0.25: below this the two directions differ too much
    constexpr uint32_t kOneFifteenth = 0x8203AA44;  // 0.06666667: how long the arms take to change over
    constexpr uint32_t kNoTurn = 0x8203AAA8;  // a turn and a move that change nothing, 32 bytes
    constexpr uint32_t kForwardX = 0x8203AACC;  // the direction forward
    constexpr uint32_t kForwardY = 0x8203AAD0;
    constexpr uint32_t kForwardZ = 0x8203AAD4;
    constexpr uint32_t kUpX = 0x8203AAE4;  // the direction up
    constexpr uint32_t kUpY = 0x8203AAE8;
    constexpr uint32_t kUpZ = 0x8203AAEC;
    constexpr uint32_t kNearlyHalfTurn = 0x820587B8;  // 2.5132742: an angle
    constexpr uint32_t kUsualPing = 0x8273BC10;  // the function of the usual task "ping"
}

// Once somebody sits in a seat, or while they get in: hides them if the seat is closed all around, and lets the vehicle close behind
// them.
//   In:  r3 unit: who gets in
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82356E80, unit_settle_in_seat, {
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), vehicle = Load32(data + 16), seat = SignedShort(data + 582);
    constexpr uint32_t kSeatBytes = 228, kIsClosed = 1, kClosesWithBone = 1 << 19, kNeverCloses = 1 << 30;
    GuestFrame frame(ctx, base, 64);
    if (vehicle == kNone || seat == kNone)
        return unit;
    // The seat in the vehicle's tag {bits, .., +224 a bone}
    const uint32_t vehicleData = Data(ctx, vehicle), definition = Load32(TagData(Load32(vehicleData)) + 676) + seat * kSeatBytes;
    uint32_t last = Call(ctx, base, object_set_hidden, unit, Load32(definition) & kIsClosed);
    // Some are hidden only as long as a certain bone of the vehicle is small
    if ((Load32(definition) & kClosesWithBone) != 0 && Load32(definition + 224) != kNone)
    {
        const uint32_t countAt = frame.Address(0), bonesAt = frame.Address(4);
        Call(ctx, base, object_get_node_counts, Load32(data + 16), countAt, frame.Address(8), 0u, bonesAt);
        const uint32_t bone = Load32(definition + 224);
        const bool isSmall = int32_t(bone) < int32_t(Load32(countAt)) && int8_t(Load8(Load32(bonesAt) + bone * 8 + 1)) < 3;
        last = Call(ctx, base, object_set_hidden, unit, isSmall ? 1u : 0u);
    }
    if ((Load32(vehicleData + 372) & kNeverCloses) != 0)
        return last;
    return Call(ctx, base, vehicle_close_for_seat, Load32(data + 16), SignedShort(data + 582), 0u, 0u, 0u);
})

// Begins to get into a vehicle. The seat and the vehicle go into the wish for the task "enter".
//   In:  r3 unit: who gets in
//        r4 wish: what was asked for: +4 the vehicle, +8 the seat, +10 with or without an animation, +11 at once
//   Out: r3 = 1 if it began
H3_REPLACE_INT(82378BF8, action_vehicle_enter_begin, {
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // Which vehicle and which seat
    Store32(frame.Address(12), Load32(wish + 4));
    Store16(frame.Address(16), Load16(wish + 8));
    const uint32_t atOnce = Load8(wish + 11);
    Store8(frame.Address(18), Load8(wish + 10));
    Store8(frame.Address(1), atOnce);
    // Action 17 (get in), task 26 (enter)
    Store32(frame.Address(8), actions::kVehicleEnter);
    Store32(frame.Address(4), motor_tasks::kUnitEnter);
    Store8(frame.Address(0), 1);
    const uint32_t result = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (result != 0 ? 1u : 0u);
})

// Begins to get out of a vehicle. An AI forgets that it wanted to be in there. Nobody can get out while somebody else sits in a seat
// that blocks the way.
//   In:  r3 unit: who gets out
//        r4 wish: what was asked for: +0 the action, +4 without an animation, +5 the AI shall forget the vehicle
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(82378D10, action_vehicle_exit_begin, {
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kSeatSize = 228, kKeepsShut = 1 << 11, kHidesRider = 1;
    const uint32_t action = Load32(wish), forgets = Load8(wish + 5), data = Data(ctx, unit);
    const bool isAtOnce = action == actions::kVehicleExitImmediate;
    if (const uint32_t actor = Load32(data + 364); forgets != 0 && actor != kNone)
        Call(ctx, base, actor_set_vehicle_to_enter, actor, kNone, 0u);
    const auto Seats = [&](uint32_t vehicle) { return Load32(TagData(Load32(Data(ctx, vehicle))) + 676); };
    // Getting out at once always works. Otherwise look who else is in the vehicle: does the seat of one of them keep this one shut?
    if (const uint32_t vehicle = Load32(data + 16), seat = SignedShort(data + 582); !isAtOnce && vehicle != kNone && seat != kNone)
    {
        // {the vehicle, +4 the unit that was found last, +8 (2 bytes) its seat, +12 where to go on}
        const uint32_t riders = frame.Address(0), seats = Seats(vehicle);
        Store32(riders, vehicle);
        Store32(riders + 4, kNone);
        Store16(riders + 8, kNone);
        Store32(riders + 12, Load32(Data(ctx, vehicle) + 12));
        bool isShut = false;
        while (Call(ctx, base, unit_child_iterator_next, riders) != 0)
            if (const uint32_t other = SignedShort(riders + 8); other != kNone)
                isShut |= (Load32(seats + other * kSeatSize) & kKeepsShut) != 0 && SignedShort(seats + other * kSeatSize + 66) == seat;
        if (isShut)
            return 0;
    }
    // A seat that hides its rider has no animation for getting out
    uint32_t isHidden = 0;
    if (const uint32_t vehicle = Load32(data + 16), seat = SignedShort(data + 582); vehicle != kNone && seat != kNone)
        isHidden = Load8(Seats(vehicle) + seat * kSeatSize) & kHidesRider;
    // {(byte) 1, .., +4 the task, +8 the action, +12 (bytes) without an animation, at once, ..}
    const uint32_t task = frame.Address(16);
    Store8(task, 1);
    Store8(task + 1, 0);
    Store32(task + 4, motor_tasks::kBipedVehicleExit);
    Store32(task + 8, actions::kVehicleExit);
    Store8(task + 12, Load8(wish + 4) | isHidden);
    Store8(task + 13, isAtOnce ? 1 : 0);
    Store8(task + 14, 0);
    Store8(task + 15, 0);
    return Call(ctx, base, motor_submit_task, unit, task) != 0 ? 1 : 0;
})

// Begins to sit down on a wall, as drones do.
//   In:  r3 unit: the drone
//        r4 wish: what was asked for: +4 how it turns, +8 where, +20 in which direction
//   Out: r3 = 1 if it began
H3_REPLACE_INT(823799D0, action_perch_begin, {
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t side = Load16(wish + 4);
    // Describe the task: {1 it has an action, 0, +4 the task, +8 the action, +12 ... what the action needs}
    Store8(frame.Address(1), 0);
    const uint32_t placeX = Load32(wish + 8);
    Store16(frame.Address(12), side);
    Store32(frame.Address(16), placeX);
    // Action 28, task 13, and the place and the direction
    Store32(frame.Address(8), actions::kPerch);
    const uint32_t placeZ = Load32(wish + 16);
    Store32(frame.Address(20), Load32(wish + 12));
    Store32(frame.Address(24), placeZ);
    Store32(frame.Address(4), motor_tasks::kBipedPerch);
    Store8(frame.Address(0), 1);
    Store32(frame.Address(28), Load32(wish + 20));
    Store32(frame.Address(32), Load32(wish + 24));
    Store32(frame.Address(36), Load32(wish + 28));
    // Hand it to what moves the unit
    const uint32_t order = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (order != 0 ? 1u : 0u);
})

// Begins to close a vehicle.
//   In:  r3 the vehicle
//        r4 wish: what was asked for: +4 and +5 are handed to the task
//   Out: r3 = 1 if it closes now and takes a while
H3_REPLACE_INT(82379C80, action_close_begin, {
    const uint32_t vehicle = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t first = Load8(wish + 4);
    const uint32_t second = Load8(wish + 5);
    Store8(frame.Address(12), first);
    Store8(frame.Address(13), second);
    Store8(frame.Address(1), 0);
    // Action 19, task 24
    Store32(frame.Address(8), actions::kClose);
    Store32(frame.Address(4), motor_tasks::kVehicleClose);
    Store8(frame.Address(0), 1);
    const uint32_t order = Call(ctx, base, motor_submit_task, vehicle, frame.Address(0));
    // 2: the task goes on for a while
    return ((order - 2) == 0 ? 1u : 0u);
})

// After an AI has struck: characters of a kind that lives for only one blow break apart then.
//   In:  r3 unit: who struck
H3_REPLACE_INT(8237A048, action_melee_ai_ended, {
    const uint32_t unit = ctx.r3.u32;
    // Only units
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 0x1003) == 0)
        return unit;
    // Does its definition say so (flag 8)?
    if ((((Load32(TagData(Load32(Data(ctx, unit))) + 248)) >> 8) & 1) == 0)
        return unit;
    return Call(ctx, base, object_break_completely, unit, 0u, 0u, 0u, 0u);
})

// Begins an animation that a script or the AI has asked for. The unit goes into a state in which it does nothing else.
//   In:  r3 the unit
//        r4 wish: what was asked for: +4 the set of animations, +8 the name, +16 in which object, +24 where, +36 in which direction, and
//          flags
//   Out: r3 = 1 if it began
H3_REPLACE_INT(8237E2D0, action_custom_animation_begin, {
    constexpr uint32_t kAllOfTheBody = 15, kCustomAnimationState = 11;
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // Without an animation there is nothing to do; and it must be possible to break off what the unit does at the moment
    const uint32_t name = Load32(wish + 8);
    if (Load32(wish + 4) == kNone || name == kNone || name == 0)
        return 0;
    if (!True(Call(ctx, base, motor_action_may_begin, unit, actions::kCustomAnimation, kAllOfTheBody)))
        return 0;

    // Stop everything else, and change to the state for these animations
    const uint32_t data = Data(ctx, unit);
    const uint32_t motorOffset = Load16(data + 358);
    const uint32_t order = frame.Address(0);
    Store8(order, 0);
    Store8(order + 1, 0);
    Call(ctx, base, motor_stop_slots, unit, kAllOfTheBody, 0u);
    const uint32_t motor = Signed16(motorOffset) + data;
    if (Load32(motor) != kCustomAnimationState)
    {
        const uint32_t isInState = Call(ctx, base, unit_state_change, motor, unit, kCustomAnimationState);
        if (!True(isInState))
            return isInState;
    }

    // The order: which action and task, and all that belongs to the animation
    const bool hasPlace = Load8(wish + 21) != 0;
    const uint32_t relativeTo = Load32(wish + 16);
    const uint32_t lastFlag = Load8(wish + 48);
    Store32(order + 8, actions::kCustomAnimation);
    Store32(order + 4, motor_tasks::kUnitCustomAnimationPlayAnimation);
    Store32(order + 24, relativeTo);
    Copy(order + 12, wish + 4, 8);
    Store8(order + 20, Load8(wish + 12));
    Store8(order + 28, Load8(wish + 20));
    Store8(order + 29, Load8(wish + 13));
    // It can have a place in the level where it begins, and a direction. Otherwise it begins where the unit is
    if (relativeTo == kNone && hasPlace)
    {
        Store8(order + 30, 1);
        Copy(order + 32, wish + 24, 24);
    }
    else
        Store8(order + 30, 0);
    Store8(order + 56, lastFlag);
    // Now it may be carried out
    Store8(order, 1);
    return Call(ctx, base, motor_submit_task, unit, order) != 0 ? 1 : 0;
})

// Stops an animation that was asked for by a script or the AI.
//   In:  r3 the unit
//        r4 wish: +0 the action
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(8237E488, action_stop_custom_animation_begin, {
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t action = Load32(wish);
    Store8(frame.Address(1), 0);
    // Ask with a request of kind 40
    Store32(frame.Address(8), action);
    Store32(frame.Address(4), motor_tasks::kUnitCustomAnimationStopAnimation);
    Store8(frame.Address(0), 1);
    // Hand it to what moves the unit
    const uint32_t order = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    if (order != 0)
        return 1;
    return 0;
})

// Chooses how someone sits. In the seat of a gunner the animations follow the gun of the vehicle, everywhere else they are the usual
// ones.
//   In:  r3 unit: who sits {.., +16 in which vehicle, .., +582 (2 bytes) in which seat}
//        r4 atOnce: 1: no crossover
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8237EAB0, unit_change_seat_animation_for_weapon, {
    const uint32_t unit = ctx.r3.u32, atOnce = ctx.r4.u32, data = Data(ctx, unit);
    constexpr uint32_t kIsDriver = 1 << 2, kIsGunner = 1 << 3, kSeatBytes = 228, kUsual = 1;
    GuestFrame frame(ctx, base, 32);
    uint32_t first = kUsual, second = kUsual;
    if (const uint32_t vehicle = Load32(data + 16), seat = SignedShort(data + 582); vehicle != kNone && seat != kNone)
    {
        // Which weapon does the vehicle hold at the moment? {.., +602 (byte) which one, .., +608 its weapons}
        const uint32_t vehicleData = Data(ctx, vehicle), slot = Signed8(Load8(vehicleData + 602));
        const uint32_t weapon = slot != kNone ? Load32(vehicleData + 608 + slot * 4) : kNone;
        const uint32_t seatBits = Load32(Load32(TagData(Load32(vehicleData)) + 676) + seat * kSeatBytes);
        // The weapon's tag has two names for the animations of its gunner
        if ((seatBits & (kIsGunner | kIsDriver)) == kIsGunner && weapon != kNone)
        {
            const uint32_t definition = TagData(Load32(Data(ctx, weapon)));
            second = Load32(definition + 1020);
            first = Load32(definition + 1024);
        }
    }
    return Call(ctx, base, unit_change_seat_animation, unit, second, first, atOnce);
})

// Changes to the other weapon: puts the one in the hand away and draws the other.
//   In:  r3 the unit
//        r4 action: 54 for the first hand, 55 for the second
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(8237EDA8, action_weapon_change_over_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isSecondHand = action - 54;
    // First put the weapon away; if that can't be done now, nothing changes
    const uint32_t isPutAway = Call(ctx, base, unit_put_away_weapon, unit, 54u, 1u, 0u, 0u, (isSecondHand == 0 ? 1u : 0u));
    if (!True(isPutAway))
        return isPutAway;
    return Call(ctx, base, unit_draw_wanted_weapon, unit, 226u, 0u, 0u, (isSecondHand == 0 ? 1u : 0u));
})

// Begins one of the animations for a weapon that got too hot: the start or the end, for the weapon in the first or in the second hand.
//   In:  r3 unit: who holds the weapon
//        r4 action: 78 to 82
// (name unconfirmed)
H3_REPLACE_INT(8237EFF0, action_weapon_overheat_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // 78 and 79 are for the first hand: it begins, and it goes on. 81 and 82 are the same for the second hand
    if (action < 78 || action > 82 || action == 80)
        return unit;
    const bool isSecondHand = action >= 81, goesOn = action == 79 || action == 82;
    const double changeover = Real(goesOn ? kZero : kOneFifteenth);  // there is none when it only goes on
    const uint32_t isOverheated = Call(ctx, base, unit_weapon_in_hand_is_overheated, unit, isSecondHand ? 1u : 0u);
    if (!True(isOverheated))
        return isOverheated;
    // The task: {allowed, at once, .., +4 which task, +8 which action goes on from here, +12 the name of the animation, +16 which part of
    // the body, +20 how long the changeover takes}
    const uint32_t slot = isSecondHand ? 3 : 0;
    Store32(frame.Address(8), isSecondHand ? actions::kSecondaryWeaponOverheatLoop : actions::kPrimaryWeaponOverheatLoop);
    Store32(frame.Address(12), isSecondHand ? 666 : 106);
    Store32(frame.Address(16), slot);
    StoreFloat(frame.Address(20), changeover);
    Store32(frame.Address(4), motor_tasks::kWeaponAnimation);
    Store8(frame.Address(1), 0);
    Store8(frame.Address(0), 1);
    return Call(ctx, base, motor_submit_task, unit, frame.Address(0));
})

// Begins to reload.
//   In:  r3 the unit
//        r4 wish: +0 one of the four actions for reloading: which of two hands, which of two kinds of ammunition
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(8237F2A0, action_reload_begin_by_kind, {
    const uint32_t unit = ctx.r3.u32, action = Load32(ctx.r4.u32);
    const bool isLeftHand = int32_t(action) > int32_t(actions::kPrimaryWeaponSecondaryReload);
    const bool isFirstKind = action == actions::kPrimaryWeaponPrimaryReload || action == actions::kSecondaryWeaponPrimaryReload;
    return Call(ctx, base, action_reload_begin, unit, action, isLeftHand ? 1u : 0u, isFirstKind ? 0u : 1u);
})

// Tells whether the weapon is still being reloaded.
//   In:  r3 the unit {.., +602 and +603 which weapon is in the right and in the left hand, +608 its weapons}
//        r4 action: one of the four actions for reloading: which of two hands, which of two kinds of ammunition
//   Out: r3 = 1 while it goes on
// (name unconfirmed)
H3_REPLACE_INT(8237F2F0, action_reload_goes_on, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32, data = Data(ctx, unit);
    const bool isLeftHand = int32_t(action) > int32_t(actions::kPrimaryWeaponSecondaryReload);
    const bool isFirstKind = action == actions::kPrimaryWeaponPrimaryReload || action == actions::kSecondaryWeaponPrimaryReload;
    // The weapon in that hand
    const uint32_t slot = Signed8(Load8(data + (isLeftHand ? 603 : 602)));
    const uint32_t weapon = slot != kNone ? Load32(data + 608 + slot * 4) : kNone;
    if (weapon == kNone)
        return 0;
    return Call(ctx, base, weapon_any_trigger_is_held, weapon, isFirstKind ? 0u : 1u, 0u);
})

// Goes back to the usual animations for standing and walking.
//   In:  r3 the unit
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82382AA0, motor_go_back_to_moving, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t combatOrArmoredMode = Call(ctx, base, unit_get_combat_or_armored_mode, unit);
    Call(ctx, base, unit_begin_moving_animation, unit, combatOrArmoredMode, 226u, 226u, 12u);
    return 1;
})

// Begins to sit down on a wall: chooses the animation for how the wall lies, moves the drone there, and changes to the state "perch".
//   In:  r3 biped: the drone
//        r4 wish: +8 the action, +12 how the wall lies (0 to 3), +16 where, +28 in which direction
//   Out: r3 = 0 if it can't, 1 when it is done, 2 when it goes on for a while
H3_REPLACE_INT(8238B248, motor_task_biped_perch_begin, {
    const uint32_t biped = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t side = SignedShort(wish + 12);
    if (side > 3)
        return 0;
    uint32_t animationName = 0;
    uint32_t sideNumber = 0;
    // An animation for each side
    switch (side)
    {
    case 0:
        animationName = 479;
        sideNumber = 1;
        break;
    case 1:
        animationName = 480;
        sideNumber = 2;
        break;
    case 2:
        animationName = 493;
        break;
    default:
        animationName = 481;
        sideNumber = 3;
        break;
    }
    // Coming from the flight or from a wall, it goes quicker
    const uint32_t movement = Load8(Data(ctx, biped) + 1218);
    const uint32_t changeover = movement == 5 || movement == 4 ? 12 : 84;
    const uint32_t atOnce = Load8(wish + 1);
    const uint32_t action = Load32(wish + 8);
    // More for the call, on the stack: where to note whether the animation runs, and which parts of the body
    Store32(frame.Address(20), frame.Address(32));
    Store16(frame.Address(6), 15);
    Store8(frame.Address(15), atOnce);
    const uint32_t began = Call(ctx, base, unit_begin_body_movement, biped, motor_tasks::kBipedPerch, action, changeover, animationName, 1u,
        wish + 16, wish + 28);
    if (began == 0)
        return 0;
    const uint32_t data = Data(ctx, biped);
    // State 5 is "perch"; note there how it sits
    const uint32_t changed = Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, biped, 5u);
    if (!True(changed))
        return 0;
    const uint32_t isLater = Load8(frame.Address(32));
    Store8(SignedShort(data + 358) + data + 10, sideNumber);
    return (isLater == 0 ? 1u : 0u) + 1;
})

// Moves a drone that sits on a wall, each tick. If it sits on something that hangs on another thing which the physics don't move, only
// the animation counts; otherwise it is moved like a walking character, so that it stays on the ground.
//   In:  r3 biped: the drone
//   Out: r3 = 1 if something changed
H3_REPLACE_INT(8238B928, motor_perch_move, {
    const uint32_t biped = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 576);
    constexpr uint32_t kIsMoved = 1 << 26;  // in +4 of an object: the physics move it
    // What the animation does, how far it goes, and the step that is to be made {.., +16 and +60 two contacts, +104 (2 bytes) how many}
    const uint32_t animation = frame.Address(16), movement = frame.Address(0), step = frame.Address(64), plan = frame.Address(176);
    Call(ctx, base, record36_initialize, animation);
    const uint32_t data = Data(ctx, biped);
    // Up along the chain, from the one that holds it to the one that holds that: do the physics move them all?
    const auto IsMovable = [&] {
        if (Load32(data + 160) == kNone)
            return false;
        for (uint32_t above = Load32(data + 16); above != kNone; above = Load32(Data(ctx, above) + 16))
            if ((Load32(Data(ctx, above) + 4) & kIsMoved) == 0)
                return false;
        return true;
    };
    bool hasMoved = false;
    if (IsMovable())
    {
        // Plan where it goes. If it may go there, turn it, and then move it
        Store16(plan + 80, kNone);
        Store16(plan + 82, kNone);
        ctx.f1.f64 = Real(kZero);
        if (True(Call(ctx, base, biped_plan_and_move, biped, plan, step, 0u, 0u, 0u, 0u, 0u)))
        {
            Call(ctx, base, biped_perch_turn_and_move, biped, animation, 0u, step);
            Call(ctx, base, biped_move, biped, plan, step, animation + 9);
            hasMoved = true;
        }
    }
    // Then begin with an empty step, and let the animation go one step further
    Call(ctx, base, record44_reset, step + 16);
    Call(ctx, base, record44_reset, step + 60);
    Store16(step + 104, 0);
    SetToZero(movement, 12);
    Call(ctx, base, object_write_down_animation, biped, animation, movement, step);
    const uint32_t goesOn = Call(ctx, base, unit_begin_task, biped, 0u, kNone, step, 1u, uint32_t(Load8(animation + 8)));
    return goesOn != 0 || hasMoved ? 1 : 0;
})

// Decides whether a drone stops sitting on a wall: when it was told to take off, it goes over to flying.
//   In:  r3 biped: the drone
//   Out: r3 = 1 (in the air) or -1 to stay
H3_REPLACE_INT(8238BA88, motor_perch_choose_next, {
    const uint32_t biped = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, biped);
    const uint32_t value = SignedShort(data + 358);
    Call(ctx, base, biped_update_on_ground, biped, 0u, 0u, 0u, 0u, frame.Address(0));
    // It was told to take off
    if (Load8(value + data + 11) != 0)
    {
        Call(ctx, base, unit_begin_moving_animation, biped, 138u, 226u, 226u, 31u);
        return 1;
    }
    return kNone;
})

// A character that hangs on a wall or a ceiling is hit. A hard hit makes it lose its hold: it is turned around so that it faces away
// from the wall with its head up, without the picture jumping, because the bones are moved back by the same amount.
//   In:  r3 biped: the character
//        r4 wish: +12 how hard
//   Out: r3 = 0 if it can't, 1 when it is done, 2 when it goes on for a while
H3_REPLACE_INT(8238CA78, motor_task_biped_climbing_ping_begin, {
    constexpr uint32_t kIsHitHard = 0x800, kLosesHold = 0x1000;  // bits of the character (+1096)
    constexpr int8_t kHardHit = 3;
    constexpr uint32_t kGoesOn = 2;  // the answer when the task goes on for a while
    const uint32_t biped = ctx.r3.u32, wish = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t forward = frame.Address(0), place = frame.Address(16), up = frame.Address(32), turn = up;
    // Turns with a place: +0 the scale, +4 three directions, +40 the place
    const uint32_t matrix = frame.Address(48), oldBone = frame.Address(112), inverse = frame.Address(176);
    const auto isHard = [&]() { return int8_t(Load8(wish + 12)) >= kHardHit; };

    // Hard enough: it falls. Remember how its first bone lies now, and which way it looks
    bool losesHold = false;
    if (isHard())
    {
        const uint32_t data = Data(ctx, biped);
        Store16(data + 1096, Load16(data + 1096) | kIsHitHard | kLosesHold);
        Call(ctx, base, memory_copy, oldBone, SignedShort(data + 316) + data, 52u);
        Call(ctx, base, object_get_orientation, biped, forward, up);
        losesHold = true;
    }
    // The usual "ping": it twitches
    const uint32_t answer = CallIndirect(ctx, base, Load32(kUsualPing), biped, wish);
    if (answer != kGoesOn || !isHard() || !losesHold)
        return answer;

    const uint32_t data = Data(ctx, biped);
    const double radius = Real(TagData(Load32(data)) + 920);
    const double zero = Real(kZero), one = Real(kOne);
    // Its new place. It clings to the wall there, so its middle is away from the wall by its radius (up points away from the wall). The new
    // feet are below the middle, again by the radius
    Call(ctx, base, object_get_origin, biped, place);
    const double noHeight = Single(radius * zero);
    const double middleX = Single(Real(up) * radius + Real(place));
    const double middleY = Single(Real(up + 4) * radius + Real(place + 4));
    const double middleZ = Single(Real(up + 8) * radius + Real(place + 8));
    StoreFloat(place, Single(noHeight + middleX));
    StoreFloat(place + 4, Single(noHeight + middleY));
    StoreFloat(place + 8, -Single(radius * one - middleZ));
    // Its new up is the up of the level. The direction to its left stands at right angles to that and to where it looked
    const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8);
    const double noZ = Single(z * zero);
    Store32(up, Load32(kUpX));
    Store32(up + 4, Load32(kUpY));
    Store32(up + 8, Load32(kUpZ));
    const uint32_t left = forward;
    StoreFloat(left, Single(noZ - y));
    StoreFloat(left + 4, Single(x - noZ));
    StoreFloat(left + 8, Single(y * zero - Single(x * zero)));
    Call(ctx, base, vector3d_normalize, left);
    if (!(ctx.f1.f64 > zero))
    {
        // It looked straight up or down: any direction will do
        Store32(left, Load32(kForwardX));
        Store32(left + 4, Load32(kForwardY));
        Store32(left + 8, Load32(kForwardZ));
    }
    // It looks forward again, at right angles to its left and to up: the old direction, but level with the ground
    const double leftX = Real(left), leftY = Real(left + 4), leftZ = Real(left + 8);
    const double noLeftZ = Single(leftZ * zero);
    StoreFloat(forward, Single(leftY - noLeftZ));
    StoreFloat(forward + 4, Single(noLeftZ - leftX));
    StoreFloat(forward + 8, Single(leftX * zero - Single(leftY * zero)));
    Call(ctx, base, vector3d_normalize, forward);
    if (!(ctx.f1.f64 > zero))
        return answer;

    // Put it there
    Call(ctx, base, object_move_and_tell, biped, place, forward, up, 0u, 0u);
    const auto copyPlace = [](uint32_t from, uint32_t to)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    };
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, forward, up);
    const uint32_t firstBone = SignedShort(data + 308) + data;
    copyPlace(place, matrix + 40);
    // How does the first bone lie, seen from the new place, if it stays where it was in the level?
    Call(ctx, base, matrix4x3_inverse, matrix, inverse);
    Call(ctx, base, matrix4x3_multiply, inverse, oldBone, matrix);
    // Write that down as its turn (four numbers) and its place. So nothing jumps, and the animation brings it to its new place from there
    Call(ctx, base, matrix3x3_to_quaternion, matrix + 4, turn);
    copyPlace(matrix + 40, firstBone + 16);
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(firstBone + i, Load32(turn + i));
    Call(ctx, base, object_place_with_children, biped);
    return answer;
})

// Begins a long jump from one place to another, where the ground may lie quite differently (walls and ceilings too). It works out the
// way through the air, and how the body turns on the way, so that it lands on its feet.
//   In:  r3 biped: who jumps
//        r4 wish: +16 where to, +28 the direction away from the ground there
//   Out: r3 = 1 if it jumps, 0 if it can't
H3_REPLACE_INT(8238D130, motor_task_biped_leap_begin, {
    const uint32_t biped = ctx.r3.u32, wish = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    const uint32_t data = Data(ctx, biped);
    const uint32_t motorOffset = SignedShort(data + 358);
    // Only a character that stands on the ground, with a body in the physics
    if (Load32(data + 160) == kNone || Load8(data + 1218) != 1)
        return 0;
    const uint32_t motor = motorOffset + data;
    if (!True(Call(ctx, base, unit_state_change, motor, biped, 8u)))
        return 0;
    const uint32_t definition = TagData(Load32(data));
    // What is kept about the leap. Four turns: +8 at the start, +24 and +40 on the way, first and last, +56 at the landing; +104 the speed at
    // the start, +116 and +168 the matrices of start and landing, +236 whether it turns the other way around, +237 whether it can get there
    const uint32_t leap = SignedShort(data + 358) + data;

    struct Vector
    {
        double x, y, z;
    };
    const auto load = [](uint32_t from) { return Vector{ Real(from), Real(from + 4), Real(from + 8) }; };
    const auto store = [](uint32_t to, const Vector& v)
    {
        StoreFloat(to, v.x);
        StoreFloat(to + 4, v.y);
        StoreFloat(to + 8, v.z);
    };
    const auto minus = [](const Vector& a, const Vector& b) { return Vector{ Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z) }; };
    // The direction at right angles to two others
    const auto across = [](const Vector& a, const Vector& b)
    {
        return Vector{ Single(a.y * b.z - Single(a.z * b.y)), Single(a.z * b.x - Single(a.x * b.z)), Single(a.x * b.y - Single(a.y * b.x)) };
    };
    // The place at some distance from another one in a direction
    const auto moved = [](const Vector& place, const Vector& direction, double distance)
    {
        return Vector{ Single(direction.x * distance + place.x), Single(direction.y * distance + place.y),
            Single(direction.z * distance + place.z) };
    };

    // Two matrices, for the start and for the landing: +4 the direction forward, +16 left, +28 up, +40 the place
    const uint32_t start = frame.Address(80), landing = frame.Address(16);
    const uint32_t direction = frame.Address(0);
    Call(ctx, base, object_get_world_matrix, biped, start);
    const Vector startPlace = load(start + 40);
    const uint32_t targetPlace = wish + 16, targetUp = wish + 28;

    // Sideways: at right angles to the way there and to the up at the target
    store(direction, across(load(targetUp), minus(load(targetPlace), startPlace)));
    Call(ctx, base, vector3d_normalize, direction);
    const double zero = Real(kZero);
    if (ctx.f1.f64 == zero)
    {
        // The way goes straight up: take its own direction instead, forward or, if that fails too, left
        store(direction, across(load(targetUp), load(start + 4)));
        Call(ctx, base, vector3d_normalize, direction);
        if (ctx.f1.f64 == zero)
        {
            store(direction, across(load(targetUp), load(start + 16)));
            Call(ctx, base, vector3d_normalize, direction);
        }
    }
    // The direction in which it will look when it lands, and with that the matrix for the landing
    store(direction, across(load(direction), load(targetUp)));
    Call(ctx, base, matrix4x3_from_forward_and_up, landing, direction, targetUp);
    Store32(landing + 40, Load32(targetPlace));
    Store32(landing + 44, Load32(targetPlace + 4));
    Store32(landing + 48, Load32(targetPlace + 8));
    Store8(leap + 237, 0);

    // Can it get there at all? In which direction must it jump, and how fast?
    const uint32_t speedAt = frame.Address(68);
    const uint32_t hasPlan = Call(ctx, base, unit_plan_leap, biped, landing + 40, landing + 28, 0u, direction, speedAt);
    if (!True(hasPlan))
    {
        // No: back into the air
        Call(ctx, base, unit_state_change, motor, biped, 1u);
        return 0;
    }
    Store8(leap + 236, 0);
    Store8(leap + 237, 1);

    // From here on the places are those of the middle of the body: from the feet its radius upwards
    const double radius = Real(definition + 920);
    const Vector landingUp = load(landing + 28);
    const Vector from = moved(startPlace, load(start + 28), radius);
    const Vector to = moved(load(landing + 40), landingUp, radius);
    store(start + 40, from);
    store(landing + 40, to);
    // The speed at the start
    Call(ctx, base, vector3d_normalize, direction);
    const double speed = Real(speedAt);
    const Vector jump = load(direction);
    store(leap + 104, Vector{ Single(jump.x * speed), Single(jump.y * speed), Single(jump.z * speed) });

    // Two sets of three directions along the straight way: one that fits the up at the start, one that fits the forward at the landing
    const uint32_t firstTurn = frame.Address(192), lastTurn = frame.Address(144);
    store(direction, minus(to, from));
    Call(ctx, base, vector3d_normalize, direction);
    Call(ctx, base, basis_from_forward_with_up_fallback, direction, start + 28, firstTurn, firstTurn + 12, firstTurn + 24);
    Call(ctx, base, basis_from_forward_with_up_fallback, direction, landing + 4, lastTurn, lastTurn + 12, lastTurn + 24);
    const Vector lastUp = load(lastTurn + 24);
    if (Single(lastUp.x * landingUp.x + Single(lastUp.z * landingUp.z + Single(lastUp.y * landingUp.y))) < Real(kTooFar))
    {
        // The up of the last one is too far away from the up at the target. Make it from that one, and turn the landing to fit
        Call(ctx, base, basis_from_forward_with_up_fallback, direction, landing + 28, lastTurn, lastTurn + 12, lastTurn + 24);
        for (uint32_t offset = 0; offset < 36; offset += 4)
            Store32(landing + 4 + offset, Load32(lastTurn + offset));
        Call(ctx, base, matrix4x3_from_axis_matrix, targetUp, landing, landing);
    }

    // Keep the matrices of start and landing, and the turns for the way
    Call(ctx, base, memory_copy, leap + 116, start, 52u);
    Call(ctx, base, memory_copy, leap + 168, landing, 52u);
    Call(ctx, base, matrix3x3_to_quaternion, landing + 4, leap + 56);
    Call(ctx, base, matrix3x3_to_quaternion, start + 4, leap + 8);
    Call(ctx, base, matrix3x3_to_quaternion, firstTurn, leap + 24);
    Call(ctx, base, matrix3x3_to_quaternion, lastTurn, leap + 40);

    // Look at the turn in the middle of the way. The matrix for it goes to where the one for the landing was; the third number of its last
    // direction says how much of that points up in the world
    const double half = Real(kHalf);
    const uint32_t middleTurn = frame.Address(0), middle = frame.Address(16);
    const auto getUpright = [&]()
    {
        Call(ctx, base, matrix3x3_from_quaternion, middle, middleTurn);
        return Single(Single(Real(middle + 28) + Real(middle + 24)) * zero + Real(middle + 32));
    };
    ctx.f1.f64 = half;
    Call(ctx, base, quaternion_interpolate, leap + 24, leap + 40, 0u, middleTurn);
    Call(ctx, base, quaternion_normalize, middleTurn);
    if (getUpright() < zero)
    {
        // Upside down there. If it nearly turns around, try whether the other way around is better
        Call(ctx, base, vector3d_angle_between_any, firstTurn + 24, lastTurn + 24);
        const double angle = ctx.f1.f64;
        if (angle > Real(kNearlyHalfTurn))
        {
            ctx.f1.f64 = half;
            Call(ctx, base, quaternion_mix, leap + 24, leap + 40, 0u, middleTurn);
            if (getUpright() > zero)
                Store8(leap + 236, 1);
        }
    }
    // All is worked out
    Call(ctx, base, biped_leap_begin_flight, biped, leap);
    return 1;
})

// Begins the state "leap": the character is off the ground now, and has not begun to turn yet.
//   In:  r3 biped: who jumps
//   Out: r3 = always 1
H3_REPLACE_INT(8238D610, motor_leap_enter, {
    const uint32_t biped = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, biped);
    const uint32_t motorOffset = SignedShort(data + 358);
    if (Load8(data + 1218) != 1)
        Call(ctx, base, character_movement_set_way, data + 1216, 1u);
    const uint32_t motor = motorOffset + data;
    Store8(motor + 237, 0);
    Store8(motor + 236, 0);
    // A turn that changes nothing
    Copy(motor + 72, kNoTurn, 32);
    return 1;
})

// At the end of a leap: puts the character onto the ground with a new up direction. The bones keep their places for the eye, and all
// that was moving is stopped.
//   In:  r3 biped: the character
//        r4 landing: the matrix of the place where it stands now; it begins with the up
// (name unconfirmed)
H3_REPLACE_INT(8238E088, biped_leap_put_on_ground, {
    const double time = ctx.f1.f64;
    const uint32_t biped = ctx.r3.u32, landing = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t data = Data(ctx, biped);
    const uint32_t motorOffset = SignedShort(data + 358);
    // How it lies now, together with the turn that the leap has given it
    Call(ctx, base, object_get_world_matrix, biped, frame.Address(32));
    Call(ctx, base, matrix4x3_to_orientation, frame.Address(32), frame.Address(0));
    const uint32_t motor = motorOffset + data;
    const uint32_t turn = motor + 72;
    Call(ctx, base, placement_multiply, frame.Address(0), turn, frame.Address(0));
    // Make a matrix out of it again: {scale, three directions, place}
    Call(ctx, base, matrix3x3_from_quaternion, frame.Address(100), frame.Address(0));
    const uint32_t placeX = Load32(frame.Address(16));
    StoreFloat(frame.Address(96), Real(frame.Address(28)));
    Store32(frame.Address(136), placeX);
    Store32(frame.Address(140), Load32(frame.Address(20)));
    Store32(frame.Address(144), Load32(frame.Address(24)));
    // The new matrix, and the middle of the body one radius above the feet
    Call(ctx, base, matrix4x3_from_axis_matrix, landing, frame.Address(96), frame.Address(160));
    // Where its middle is, and its up now and after the landing
    const double upY = Real(frame.Address(64));
    const double upZ = Real(frame.Address(68));
    const double newUpY = Real(landing + 4);
    const double newUpZ = Real(landing + 8);
    const double radius = Real(TagData(Load32(data)) + 920);
    const double middleY = Real(frame.Address(76));
    const double middleZ = Real(frame.Address(80));
    const double minusRadius = -radius;
    // The new place of the feet: one radius along the old up to the middle, then one along the new up back
    StoreFloat(frame.Address(200),
        Single(Real(landing) * minusRadius + Single(Real(frame.Address(60)) * radius + Real(frame.Address(72)))));
    StoreFloat(frame.Address(204), Single(newUpY * minusRadius + Single(upY * radius + middleY)));
    StoreFloat(frame.Address(208), Single(newUpZ * minusRadius + Single(upZ * radius + middleZ)));
    Call(ctx, base, matrix4x3_to_orientation, frame.Address(160), frame.Address(96));
    // The difference between the two stays as a turn, which then fades away
    Call(ctx, base, orientation_scale_from_node, frame.Address(96), frame.Address(32));
    Call(ctx, base, placement_multiply, frame.Address(32), frame.Address(0), turn);
    // Put it there
    Call(ctx, base, object_move_and_tell, biped, frame.Address(200), frame.Address(164), frame.Address(188), 0u, 0u);
    const uint32_t x = Load32(data + 96);
    const uint32_t z = Load32(data + 104);
    const uint32_t y = Load32(data + 100);
    // It doesn't move: the same place goes into each entry for the last ticks
    Store32(data + 464, Load32(data + 100));
    Store32(data + 460, x);
    Store32(data + 468, z);
    Store32(data + 452, y);
    Store32(data + 424, x);
    Store32(data + 448, x);
    const double zero = Real(kZero);
    Store32(data + 412, x);
    Store32(data + 456, z);
    Store32(data + 432, z);
    Store32(data + 420, z);
    Store32(data + 416, y);
    Store32(data + 408, z);
    Store32(data + 428, y);
    Store32(data + 400, x);
    Store32(data + 404, y);
    // It has no speed any more
    const uint32_t data2 = Data(ctx, biped);
    const uint32_t speedsOffset = SignedShort(data2 + 336);
    const uint32_t speeds = speedsOffset + data2;
    StoreFloat(speeds + 104, zero);
    Store16(speeds + 114, 0);
    StoreFloat(speeds + 108, zero);
    // The physics must look at it again, and the bones follow
    Call(ctx, base, object_wake, biped);
    ctx.f1.f64 = time;
    const uint32_t bonesMoved = Call(ctx, base, object_update_node_functions, biped);
    // From now on no turn any more
    Copy(turn, kNoTurn, 32);
    return bonesMoved;
})

// Begins the state "vehicle": vehicles that stand still for good are fixed in the physics; then the vehicle opens, or simply starts its
// usual animation if it has nothing to open.
//   In:  r3 the vehicle
//   Out: r3 = always 1
H3_REPLACE_INT(8238F6D0, motor_vehicle_enter, {
    const uint32_t vehicle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    if (((Load32(TagData(Load32(Data(ctx, vehicle))) + 904)) & 1) != 0)
        Call(ctx, base, object_set_fixed_in_physics, vehicle, 1u);
    // Task 23: open
    Store32(frame.Address(24), kNone);
    Store8(frame.Address(17), 0);
    Store8(frame.Address(29), 0);
    Store32(frame.Address(20), motor_tasks::kVehicleOpen);
    Store8(frame.Address(28), 1);
    Store8(frame.Address(16), 1);
    const uint32_t opens = Call(ctx, base, motor_submit_task, vehicle, frame.Address(16));
    // It has no such animation
    if (opens != 0)
        return 1;
    Store8(frame.Address(15), 0);
    Store32(frame.Address(4), 31);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, unit_begin_task_with_animation, vehicle, 0u, kNone, 1u, 12u, 0u, 1u, 0u);
    return 1;
})

// Begins the task "play one animation" for a character that stands on the ground.
//   In:  r3 biped: the character
//        r4 wish: which animation
//   Out: r3 = 0 if it can't, 1 when it is done, 2 when it goes on for a while
H3_REPLACE_INT(823954F8, motor_task_biped_animation_begin, {
    const uint32_t biped = ctx.r3.u32, wish = ctx.r4.u32;
    return Call(ctx, base, unit_begin_simple_animation, biped, 35u, wish);
})

// Begins to get into a vehicle: either at once, or with the animation for it. Then the state changes to "seated".
//   In:  r3 unit: who gets in
//        r4 wish: +1 at once, +8 the action, +12 the vehicle, +16 the seat, +18 a choice of the animation
//   Out: r3 = 0 if it can't, 1 when it is done, 2 when it goes on for a while
H3_REPLACE_INT(823958B0, motor_task_unit_enter_begin, {
    constexpr uint32_t kAllOfTheBody = 15, kSeatedState = 3;
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t atOnce = Load8(wish + 1);
    const uint32_t choice = Load8(wish + 18);
    const uint32_t seat = Load16(wish + 16);
    const uint32_t vehicle = Load32(wish + 12);
    const uint32_t action = Load32(wish + 8);
    const uint32_t isInAt = frame.Address(0);
    Store8(isInAt, 0);

    // At once, whatever it does; or in the usual way, only if what it does at the moment may be broken off
    bool isRunning = false;
    if ((atOnce != 0 || True(Call(ctx, base, motor_action_may_begin, unit, action, kAllOfTheBody)))
        && True(Call(ctx, base, unit_sit_down, unit, vehicle, seat, choice, 0u, isInAt, atOnce)))
    {
        // It sits there already, or an animation for getting in runs, which takes up the whole body
        if (Load8(isInAt) == 0)
            isRunning = Call(ctx, base, motor_slot_begin, unit, 0u, 1u, kAllOfTheBody, uint32_t(motor_tasks::kUnitEnter), action) != 0;
        else
            Call(ctx, base, unit_settle_in_seat, unit);
    }
    if (!isRunning && Load8(isInAt) == 0)
        return 0;

    // A character changes its state, too
    if (Load8(ObjectEntry(ctx, unit) + 3) == 0)
    {
        const uint32_t data = Data(ctx, unit);
        Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, kSeatedState);
    }
    return isRunning ? 2 : 1;
})

// The animation for getting in is over: now the unit sits.
//   In:  r3 unit: who got in
//   Out: r3 = always 1
H3_REPLACE_INT(823959D8, motor_task_unit_enter_ended, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, unit_settle_in_seat, unit);
    return 1;
})

// Begins the animation for landing after a leap.
//   In:  r3 biped: the character
//        r4 wish: which animation
//   Out: r3 = 0 if it can't, 1 when it is done, 2 when it goes on for a while
H3_REPLACE_INT(823975A8, motor_task_biped_leap_landing_begin, {
    const uint32_t biped = ctx.r3.u32, wish = ctx.r4.u32;
    return Call(ctx, base, unit_begin_simple_animation, biped, 43u, wish);
})
