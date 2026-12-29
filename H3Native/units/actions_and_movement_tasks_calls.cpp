// Functions for actions of characters (second part: grenades, weapons, infection) and for tasks of their movement (flying, dying,
// standing up again, seats, walls).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820B38F0, object_get_attachment_pair);
H3_GAME_FUNCTION(820BF098, actor_get_engage_properties);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820EE150, unit_draw_wanted_weapon);
H3_GAME_FUNCTION(820EE7E0, motor_task_biped_vehicle_ejection_ended);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820FC838, object_refresh_clusters);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FE1F0, quaternion_multiply);
H3_GAME_FUNCTION(821031D8, unit_child_iterator_next);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821B9B38, game_has_room_for_more);
H3_GAME_FUNCTION(821F7700, player_controller_iterator_next);
H3_GAME_FUNCTION(82251388, group_place_body);
H3_GAME_FUNCTION(8225D0D8, physics_find_free_place);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(82328220, unit_drop_second_weapon);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(82329390, unit_get_ways_to_take_weapon);
H3_GAME_FUNCTION(82329A20, weapon_choice_get_answer);
H3_GAME_FUNCTION(8232A180, unit_drop_carried_weapon);
H3_GAME_FUNCTION(8232DC58, unit_throw_out_rider);
H3_GAME_FUNCTION(8233C760, object_repair_damage);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82345970, object_place_near);
H3_GAME_FUNCTION(82346220, biped_begin_lunge);
H3_GAME_FUNCTION(82346428, unit_test_resting_contact);
H3_GAME_FUNCTION(82347670, unit_place_at_wall);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(8234B050, weapon_stop_all);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82354EE0, unit_plays_animation_named);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(82356178, unit_get_combat_or_armored_mode);
H3_GAME_FUNCTION(823561F8, unit_begin_moving_animation);
H3_GAME_FUNCTION(82356738, unit_begin_body_movement);
H3_GAME_FUNCTION(82356830, unit_sit_down);
H3_GAME_FUNCTION(82356E80, unit_settle_in_seat);
H3_GAME_FUNCTION(82357610, unit_start_and_keep_movement);
H3_GAME_FUNCTION(82357718, unit_begin_task_with_animation);
H3_GAME_FUNCTION(823577D8, unit_begin_action);
H3_GAME_FUNCTION(82361D58, unit_get_animation_end);
H3_GAME_FUNCTION(82361F60, unit_change_seat_animation);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(8237E6A8, unit_put_away_weapon);
H3_GAME_FUNCTION(8237E9A8, unit_holster_weapon);
H3_GAME_FUNCTION(8237F460, unit_create_equipment_in_hand);
H3_GAME_FUNCTION(8237FCC8, unit_put_grenade_in_hand);
H3_GAME_FUNCTION(8237FE68, unit_let_grenade_fly);  // action_grenade_interrupted_helper
H3_GAME_FUNCTION(82380DA8, unit_throw_equipment);
H3_GAME_FUNCTION(82381990, unit_do_weapon_drop);
H3_GAME_FUNCTION(823823A0, unit_begin_flying);
H3_GAME_FUNCTION(823870A0, motor_dead_begin_falling);
H3_GAME_FUNCTION(82387480, motor_dead_become_limp);
H3_GAME_FUNCTION(82388668, motor_dead_begin_rest);
H3_GAME_FUNCTION(82389E20, counted_flag_3_set);
H3_GAME_FUNCTION(82389EA0, motor_dead_is_airborne);
H3_GAME_FUNCTION(82389F80, object_timer_running_under_two_seconds);
H3_GAME_FUNCTION(8238A090, unit_finish_boarding);
H3_GAME_FUNCTION(823ABF38, network_tell_reload);
H3_GAME_FUNCTION(8247A720, chud_show_pickup_text);
H3_GAME_FUNCTION(824FA3A0, actor_say_about_weapon_trade);
H3_GAME_FUNCTION(82501020, actor_prepare_weapon_trade);
H3_GAME_FUNCTION(82528780, actor_remember_obstacle_longer);
H3_GAME_FUNCTION(8252E5D0, kamikaze_make_grenades);
H3_GAME_FUNCTION(825505C0, unit_change_into_risen_form);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace motor_tasks = h3::native::motor_tasks;
    namespace actions = h3::native::actions;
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

    // Places in the game's memory
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kEight = 0x82026480;  // 8
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kLeftX = 0x8203AAD8;  // 0
    constexpr uint32_t kUpX = 0x8203AAE4;  // 0
    constexpr uint32_t kNearlyZeroSquared = 0x82058A10;  // 0.000001
    constexpr uint32_t kSmallRadius = 0x8275DD10;  // 0.0328

    namespace motor_states = h3::native::motor_states;
}

// A character puts a piece of equipment down; a weapon in the left hand is dropped first.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(8237DC68, action_equipment_drop_begin, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, unit_drop_second_weapon, unit);
    return 1;
})

// A character begins to rush forward.
//   In:  r3 unit: the character
//        r4 the action: +4 whether there is a goal, +8 the goal, +20 a number for how
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237DC90, action_surge_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Which action it is, and how fast or far
    Store32(frame.Address(8), actions::kSurge);
    StoreFloat(frame.Address(12), Real(action + 20));
    Store8(frame.Address(1), 0);
    Store8(frame.Address(0), 1);
    Store32(frame.Address(4), motor_tasks::kVehicleSurge);
    // The request, as each action puts it together: {there is one, +1 at once, +4 the task, +8 the action, +12 what the task needs}
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    if (accepted == 0)
        return 0;
    // There is a goal: the movement gets it, so that it knows where to rush
    if (Load8(action + 4) == 0)
        return 1;
    const uint32_t data = Data(ctx, unit);
    const uint32_t recordOffset = SignedShort(data + 362);
    const uint32_t record = recordOffset + data;
    Store8(record + 44, 1);
    Store32(record + 48, Load32(action + 8));
    Store32(record + 52, Load32(action + 12));
    Store32(record + 56, Load32(action + 16));
    // It has begun
    return 1;
})

// A character begins to jump to another place without a way between. Riders are thrown off, and things that stick to it fall off.
//   In:  r3 unit: the character
//        r4 the action: +4 the goal, +16 a number for how
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237DFA0, action_phase_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kUnits = 0x1003, kThrownThings = 0x20, kSeatBytes = 228, kThrowsOthersOut = 1 << 11, kIsStuck = 1 << 17;
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 the goal, +24 how}
    const uint32_t request = frame.Address(16);
    StoreFloat(request + 24, Real(action + 16));
    Store8(request + 1, 0);
    Store8(request, 1);
    Store32(request + 8, actions::kPhase);
    Store32(request + 4, motor_tasks::kUnitPhase);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(request + 12 + i, Load32(action + 4 + i));
    if (Call(ctx, base, motor_submit_task, unit, request) == 0)
        return 0;
    const uint32_t data = Data(ctx, unit);
    // Throw off all enemies that hang on seats for boarding
    if ((ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & kUnits) != 0)
    {
        // {the unit, +4 who sits, +8 in which seat, +12 the next one}
        const uint32_t riders = frame.Address(0), definition = TagData(Load32(data));
        Store32(riders, unit);
        Store32(riders + 12, Load32(data + 12));
        Store32(riders + 4, kNone);
        Store16(riders + 8, kNone);
        while (Call(ctx, base, unit_child_iterator_next, riders))
            if (const uint32_t seat = SignedShort(riders + 8); seat != kNone
                && (Load32(Load32(definition + 676) + seat * kSeatBytes) & kThrowsOthersOut) != 0)
                Call(ctx, base, unit_begin_plain_task, Load32(riders + 4), actions::kVehicleExitImmediate);
    }
    // Things that were thrown, such as sticky grenades, come off
    for (uint32_t child = Load32(data + 12), next = kNone; child != kNone; child = next)
    {
        const uint32_t childData = Data(ctx, child);
        next = Load32(childData + 8);
        if ((ShiftBit(Load8(ObjectEntry(ctx, child) + 3)) & kThrownThings) == 0)
            continue;
        // Take away the marks that it is stuck; the first one is only gone while it comes off
        const uint32_t wasStuck = Load32(childData + 4) & kIsStuck;
        Store32(childData + 4, Load32(childData + 4) & ~kIsStuck);
        Store32(childData + 172, Load32(childData + 172) & ~2u);
        Store32(childData + 352, Load32(childData + 352) & ~8u);
        Call(ctx, base, objects_detach, child);
        Store32(childData + 4, (Load32(childData + 4) & ~kIsStuck) | wasStuck);
    }
    return 1;
})

// A character begins to take a posture, such as sitting on the ground, at its own place or at a given one.
//   In:  r3 unit: the character
//        r4 the action: +0 the posture, +4 to +24 place and direction if +28 is 1, +32 to +37 how
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237E160, action_posture_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // The place and the direction: given, or its own
    const bool isGiven = Load8(action + 28) != 0;
    const uint32_t place = isGiven ? action + 4 : frame.Address(0), direction = isGiven ? action + 16 : frame.Address(16);
    if (!isGiven)
    {
        Call(ctx, base, object_get_origin, unit, place);
        Call(ctx, base, object_get_orientation, unit, direction, 0u);
    }
    // The wish: {(byte) there is one, +1 (byte) 0, +4 the task, +8 the posture, +12 how, +16 place, +28 direction, +40 and +41 (bytes) how}
    const uint32_t wish = frame.Address(32);
    Store8(wish, 1);
    Store8(wish + 1, 0);
    Store32(wish + 4, motor_tasks::kExternalBipedPosture);
    Store32(wish + 8, Load32(action));
    Store32(wish + 12, Load32(action + 32));
    Copy(wish + 16, place, 12);
    Copy(wish + 28, direction, 12);
    Store8(wish + 40, Load8(action + 36));
    Store8(wish + 41, Load8(action + 37));
    return Call(ctx, base, motor_submit_task, unit, wish) != 0 ? 1 : 0;
})

// A character begins to leave its posture.
//   In:  r3 unit: the character
//        r4 the action: +4 and +5 how
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237E260, action_posture_exit_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t how = Load8(action + 4);
    Store8(frame.Address(13), Load8(action + 5));
    // Both numbers go on into the request, in the other order
    Store8(frame.Address(14), how);
    Store8(frame.Address(1), 0);
    Store32(frame.Address(8), actions::kPostureExit);
    Store8(frame.Address(15), 0);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 1, +13 and +14 how, +15 0}
    Store32(frame.Address(4), motor_tasks::kPostureExit);
    Store8(frame.Address(12), 1);
    Store8(frame.Address(0), 1);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// A small Flood creature begins to take a body.
//   In:  r3 unit: the creature
//        r4 the action: +0 how, +4 the body, +8 a number
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237E4E8, action_infect_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 the body, +16 the number}
    Store32(frame.Address(8), Load32(action));
    const uint32_t body = Load32(action + 4);
    const uint32_t number = Load16(action + 8);
    Store32(frame.Address(12), body);
    Store16(frame.Address(16), number);
    Store8(frame.Address(1), 0);
    Store32(frame.Address(4), motor_tasks::kCreatureGroundInfect);
    Store8(frame.Address(0), 1);
    // The answer is 0 if it can't do that now, 1 if it is done, 2 if it goes on
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// A body begins to be taken by a small Flood creature.
//   In:  r3 unit: the body
//        r4 the action: +0 how, +4 the creature
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237E550, action_get_infected_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t how = Load32(action);
    const uint32_t creature = Load32(action + 4);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 the creature}
    Store32(frame.Address(8), how);
    Store32(frame.Address(12), creature);
    Store8(frame.Address(1), 0);
    Store32(frame.Address(4), motor_tasks::kBipedGroundGetInfected);
    Store8(frame.Address(0), 1);
    // The answer is 0 if it can't do that now, 1 if it is done, 2 if it goes on
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// Goes on with changing the weapon: when the old one is away, the wanted one is taken out.
//   In:  r3 unit: the character
//        r4 action: the action's number
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8237ED30, action_exchange_weapon_update, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actionFrom54 = action - 54;
    // 54 is the action for the first hand; the other one (55) is for the second hand
    const uint32_t isAway = Call(ctx, base, unit_put_away_weapon, unit, 54u, 1u, 0u, 0u, (actionFrom54 == 0 ? 1u : 0u));
    if (!True(isAway))
        return isAway;
    return Call(ctx, base, unit_draw_wanted_weapon, unit, 226u, 1u, 0u, (actionFrom54 == 0 ? 1u : 0u));
})

// Does nothing.
H3_REPLACE_INT(8237F394, unused_function_8237f394, {
    return ctx.r3.u32;
})

// An action with a weapon is stopped, such as reloading: the weapon stops everything it does.
//   In:  r3 unit: the character
//        r4 action: the action's number: over 62 for the left hand
//   Out: r3 = a leftover
H3_REPLACE_INT(8237F398, action_reload_interrupted, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, unit);
    // Bit 3 of the action's record: nothing needs to be stopped
    if (((Load32(SignedShort(data + 362) + data)) & 8) != 0)
        return unit;
    if (int32_t(action) > 62)
    {
        // +602 and +603: which of the four weapons (+608) each hand holds, or -1
        const uint32_t leftHand = Load8(data + 603);
        const uint32_t leftWeapon = Signed8(leftHand) != kNone ? Load32(((Signed8(leftHand) + 152) << 2) + data) : kNone;
        if (leftWeapon == kNone)
            return leftWeapon;
        // The other consoles must hear of it, too
        Call(ctx, base, weapon_stop_all, leftWeapon, 0u);
        return Call(ctx, base, network_tell_reload, unit, 0u, 1u);
    }
    const uint32_t rightHand = Load8(data + 602);
    const uint32_t rightWeapon = Signed8(rightHand) != kNone ? Load32(((Signed8(rightHand) + 152) << 2) + data) : kNone;
    if (rightWeapon == kNone)
        return rightWeapon;
    Call(ctx, base, weapon_stop_all, rightWeapon, 0u);
    return Call(ctx, base, network_tell_reload, unit, 1u, 0u);
})

// Finds how much of the speed of a character a thrown thing gets: only the part in the direction of the throw. If the character stands
// on something that moves, this is counted separately.
//   In:  r3 unit: the character
//        r4 addsGround: 1 to add the speed of the ground again
//        r5 position: where it is thrown
//        r6 direction: the direction of the throw
//        r7 velocity: gets the speed
//   Out: r3 = 1 if the ground moves
H3_REPLACE_INT(8237FAE0, unit_get_throw_velocity, {
    constexpr uint32_t kOnGround = 1218, kGround = 1324, kBiped = 0;
    const uint32_t unit = ctx.r3.u32, addsGround = ctx.r4.u32, position = ctx.r5.u32, direction = ctx.r6.u32, velocity = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t data = Data(ctx, unit), speedAt = frame.Address(0), groundSpeed = frame.Address(16);
    Call(ctx, base, object_get_velocities, unit, speedAt, 0u);
    // On something that moves only what the character does itself counts at first
    const bool hasGround = (Load32(data + 172) >> 3 & 1) != 0
        && True(Call(ctx, base, object_early_mover_transform_point, unit, position, groundSpeed, frame.Address(32), 1u, 0u));
    double speed[3];
    for (uint32_t i = 0; i < 3; ++i)
        speed[i] = hasGround ? Single(Real(speedAt + i * 4) - Real(groundSpeed + i * 4)) : Real(speedAt + i * 4);
    // How much of the speed goes in this direction
    const auto Along = [&](uint32_t way) {
        return Single(Real(way + 4) * speed[1] + Single(Real(way) * speed[0] + Single(Real(way + 8) * speed[2])));
    };
    if (Load8(ObjectEntry(ctx, unit) + 3) == kBiped && !True(Call(ctx, base, unit_state_ask_at_28, unit)))
        if (const uint32_t now = Data(ctx, unit); Load8(now + kOnGround) == 1)
        {
            // Without the part that goes into the ground
            const double intoGround = Along(now + kGround);
            for (uint32_t i = 0; i < 3; ++i)
                speed[i] = Single(speed[i] - Single(Real(now + kGround + i * 4) * intoGround));
        }
    const double along = Along(direction);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(velocity + i, Single(along * Real(direction + i)));
    if (True(addsGround) && hasGround)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(velocity + i, Single(Real(velocity + i) + Real(groundSpeed + i)));
    return hasGround ? 1 : 0;
})

// A character takes a grenade into the hand. Players must have one left; characters moved by the computer always have some.
//   In:  r3 the character; r4 (byte) 1 if it need not have one
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8237FCC8, unit_put_grenade_in_hand, {
    // Of a character: +362 (short) where its actions are noted, +364 who moves it (an actor, or NONE), +650 (byte) which kind of grenade,
    // +652 how many are left of each kind. Of the action: +7 (byte) it needs none, +16 the kind
    constexpr uint32_t kKind = 650, kLeft = 652;
    // The kinds of grenades in the game's globals: +284 how many, +288 where; of one: +64 its tag
    constexpr uint32_t kKindSize = 68;
    constexpr uint32_t kNumberOfGrenadesHasChanged = 1 << 26, kDoesNotHitItsOwner = 1 << 18;
    const uint32_t unit = ctx.r3.u32;
    const bool isFree = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 96);
    const uint32_t made = frame.Address(0);
    const uint32_t data = Data(ctx, unit), action = data + SignedShort(data + 362), actor = Load32(data + 364);

    // The settings of a character of the game may name a grenade of its own. That one never runs out
    uint32_t tag = kNone;
    bool mayTake = false;
    if (actor != kNone)
        if (const uint32_t settings = Call(ctx, base, actor_get_engage_properties, actor); settings != 0)
            tag = Load32(settings + 36);
    if (tag != kNone)
        mayTake = true;
    else if (const uint32_t kind = Signed8(Load8(data + kKind)); kind != kNone)
    {
        // Otherwise the kind that it has chosen. Must it have one? Then there is one less now
        const uint32_t globals = Load32(kGameGlobalsTag);
        tag = Load32((Load32(globals + 284) != 0 ? Load32(globals + 288) + kind * kKindSize : 0) + 64);
        if (actor != kNone || Load8(action + 7) != 0)
            mayTake = true;
        else if (int8_t(Load8(data + kLeft + kind)) > 0)
        {
            Store8(data + kLeft + kind, uint32_t(Load8(data + kLeft + kind)) - 1);
            Call(ctx, base, object_changed, unit, kNumberOfGrenadesHasChanged);
            mayTake = true;
        }
        else
            mayTake = isFree;
    }
    if (tag == kNone || !mayTake || !True(Call(ctx, base, unit_create_equipment_in_hand, unit, tag, made)))
        return ctx.r3.u32;

    // It is in the hand: the action notes the kind
    Store32(action + 16, Signed8(Load8(data + kKind)));
    if (const uint32_t grenade = Load32(made); grenade != kNone)
    {
        const uint32_t its = Data(ctx, grenade);
        Store32(its + 352, Load32(its + 352) | kDoesNotHitItsOwner);
    }
    return ctx.r3.u32;
})

// Goes on with throwing a grenade: first it is taken into the hand, then it is thrown, then the animation goes to its end.
//   In:  r3 unit: the character
//   Out: r3 = 1 while it goes on
H3_REPLACE_INT(82380AB0, action_grenade_update, {
    const uint32_t unit = ctx.r3.u32;
    enum Step : uint32_t { kIsOver = 0, kReachesForIt = 1, kHoldsIt = 2, kHasThrown = 3 };
    constexpr uint32_t kThrowGrenade = 34, kThrowOverheated = 112;  // names of animations
    constexpr int32_t kTicksToReachIt = 2;
    GuestFrame frame(ctx, base, 32);
    // The task's own data {.., +6 (byte) the step, .., +8 (byte) for how many ticks it has been going on, +9 (byte) at which one the grenade flies}
    const uint32_t data = Data(ctx, unit), task = data + SignedShort(data + 362), step = Load8(task + 6);
    Store8(task + 8, Load8(task + 8) + 1);
    const int32_t ticks = Byte(task + 8);
    if (step == kReachesForIt && ticks >= kTicksToReachIt)
        Call(ctx, base, unit_put_grenade_in_hand, unit, 0u);
    if (step == kHoldsIt && ticks >= Byte(task + 9))
        Call(ctx, base, unit_let_grenade_fly, unit, 0u, 0u, 0u);
    if (step != kHasThrown || True(Call(ctx, base, unit_plays_animation_named, unit, uint32_t(kThrowGrenade))) ||
        True(Call(ctx, base, unit_plays_animation_named, unit, uint32_t(kThrowOverheated))))
        return 1;
    // The animation has ended too early: let it fly now, weaker and less exactly
    Call(ctx, base, unit_let_grenade_fly, unit, 1u, 0u, 0u);
    Store8(task + 6, kIsOver);
    return 0;
})

// Throwing a grenade is stopped: a grenade that is in the hand already falls down.
//   In:  r3 unit: the character
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82380BC8, action_grenade_interrupted, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    const uint32_t value = SignedShort(data + 362);
    const uint32_t left = Call(ctx, base, unit_let_grenade_fly, unit, 1u, 0u, 0u);
    Store8(value + data + 6, 0);
    return left;
})

// Using a piece of equipment is stopped: it falls down.
//   In:  r3 unit: the character
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82381788, action_equipment_interrupted, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    const uint32_t value = SignedShort(data + 362);
    const uint32_t left = Call(ctx, base, unit_throw_equipment, unit, 0u, 0u, 0u);
    Store8(value + data + 6, 0);
    return left;
})

// A small Covenant soldier begins to run at the enemy with a burning grenade in each hand.
//   In:  r3 unit: the character
//   Out: r3 = 1 if it begins at once
H3_REPLACE_INT(823817F0, action_kamikaze_begin, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Only characters of the game do that
    if (Load32(Data(ctx, unit) + 364) == kNone)
        return 0;
    const uint32_t gameGlobals = Load32(kGameGlobalsTag);
    const uint32_t grenadeKinds = Load32(gameGlobals + 284);
    // The game must know at least two kinds of grenades: the second one is the plasma grenade
    if (grenadeKinds == 0)
        return 0;
    Store8(frame.Address(1), 0);
    Store8(frame.Address(25), 0);
    Store8(frame.Address(24), 0);
    StoreFloat(frame.Address(20), Real(kFifth));
    Store32(frame.Address(4), motor_tasks::kBipedAnimation);
    Store32(frame.Address(8), actions::kKamikaze);
    // Animation 53 is "go_kamikaze"
    Store32(frame.Address(16), 53);
    Store32(frame.Address(12), 53);
    Store8(frame.Address(0), 1);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return ((accepted - 2) == 0 ? 1u : 0u);
})

// At a marked moment the two grenades begin to burn. The character drops its weapons for this.
//   In:  r3 unit: the character
//        r5 keys: the marked moments: 1 for this one
//   Out: r3 = a leftover
H3_REPLACE_INT(823818B8, action_kamikaze_key, {
    const uint32_t unit = ctx.r3.u32, keys = ctx.r5.u32;
    constexpr uint32_t kLightUp = 1, kActor = 364, kBehaviorsKept = 8;
    // in the actor: data of its behaviors, and for each of them where its part begins (2 bytes)
    constexpr uint32_t kDataOfBehaviors = 116, kPlacesOfData = 628;
    if ((keys & kLightUp) == 0)
        return unit;
    GuestFrame frame(ctx, base, 32);
    // Does it still run at somebody to blow up? The actor keeps up to 8 behaviors that lie on top of each other, with data for each
    const uint32_t actor = Load32(Data(ctx, unit) + kActor);
    uint32_t answer = Call(ctx, base, actor_find_behavior_depth, actor, h3::native::behaviors::kKamikazeBehavior);
    if (int16_t(answer) == -1)
        return answer;
    const uint32_t depth = Signed16(answer), entry = Actor(ctx, actor);
    const uint32_t data = depth < kBehaviorsKept ? entry + kDataOfBehaviors + SignedShort(entry + kPlacesOfData + depth * 2) : 0;
    answer = Call(ctx, base, kamikaze_make_grenades, actor, data);
    if (!True(answer))
        return answer;
    // It has grenades in its hands now: so the weapons fall down
    Call(ctx, base, unit_begin_plain_task, unit, actions::kPrimaryWeaponDrop);
    return Call(ctx, base, unit_begin_plain_task, unit, actions::kSecondaryWeaponDrop);
})

// A character picks up a weapon, if there is a hand for it. The player reads what it is.
//   In:  r3 unit: the character
//        r4 the action: +4 the weapon, +8 how
//   Out: r3 = 1 if it has the weapon
H3_REPLACE_INT(82381B30, action_weapon_pickup_begin, {
    constexpr uint32_t kPickupText = 280, kIsHeldBy = 364;
    constexpr int32_t kMostUsers = 4, kNoTextFrom = 2;
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t weapon = Load32(action + 4), data = Data(ctx, weapon), ways = frame.Address(8), hands = frame.Address(0);
    const auto How = [&] { return Load32(action + 8); };
    // Nobody may have it already, there must be a way to take it, and hands that are free or can become free
    if (Load32(data + kIsHeldBy) != kNone || !True(Call(ctx, base, unit_get_ways_to_take_weapon, unit, weapon, How(), ways))
        || !True(Call(ctx, base, weapon_choice_get_answer, unit, ways, How(), hands)))
        return 0;
    const uint32_t whichHands = Load16(hands);
    if (!True(Call(ctx, base, motor_action_may_begin, unit, actions::kWeaponPickup, whichHands)))
        return 0;
    Call(ctx, base, motor_stop_slots, unit, whichHands, 0u);  // stop what these hands do
    if (!True(Call(ctx, base, unit_give_weapon, unit, Load32(action + 4), How())))
        return 0;
    Call(ctx, base, unit_stop_zoom, unit, 0u);
    // Everybody at this console who plays this character reads what it was, but not with three or four pictures on the screen
    const uint32_t iterator = frame.Address(8);  // {player, +4 which user}
    Store32(iterator + 4, kNone);
    Store32(iterator, Load32(Data(ctx, unit) + 380));
    while (True(Call(ctx, base, player_controller_iterator_next, iterator)))
    {
        const int32_t user = int32_t(Load32(iterator + 4));
        if (Short(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) < kNoTextFrom && user >= 0 && user < kMostUsers)
            Call(ctx, base, chud_show_pickup_text, uint32_t(user), Load32(TagData(Load32(data)) + kPickupText), 0u);
    }
    return 1;
})

// A player exchanges the weapon with a friend that the computer moves. The friend must stand, not do anything else, and look at the
// player.
//   In:  r3 unit: the friend
//        r4 the action: +4 the player
//   Out: r3 = 1 if it was done, or if the friend shall say no
H3_REPLACE_INT(82381CB8, action_weapon_trade_begin, {
    constexpr uint32_t kInHand = 4, kOnTheBack = 3;  // how a weapon is taken
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + 380) != kNone)
        return 0;
    const uint32_t player = TlsElement(ctx, kPlayers, Load32(action + 4), 880), playerUnit = Load32(player + 40);
    const uint32_t movement = Load32(data + SignedShort(data + 358));

    // How it moves decides: it must stand and look at the player. During other movements it is possible (3, 6, 9) or not
    bool stands = false;
    const auto CanTrade = [&] {
        // Not if it is busy with something else than one of its small movements ("ai impulse")
        if (True(Call(ctx, base, unit_has_active_stimulus, unit)) && !True(Call(ctx, base, unit_does_action, unit, actions::kAiImpulse)))
            return false;
        if (movement != motor_states::kGround && movement != motor_states::kAirborne)
            return movement == motor_states::kSeated || movement == motor_states::kBunker || movement == motor_states::kExternal;
        stands = true;
        const uint32_t playerHead = frame.Address(0), head = frame.Address(16), looks = frame.Address(32);
        Call(ctx, base, object_get_orientation, unit, looks, 0u);
        Call(ctx, base, object_get_head_position, Load32(player + 40), playerHead);
        Call(ctx, base, object_get_head_position, unit, head);
        const auto Away = [&](uint32_t i) { return Single(Real(head + i) - Real(playerHead + i)); };
        // Below 0: from its head to the player's is the same way as it looks
        return Single(Away(0) * Real(looks) + Single(Real(looks + 8) * Away(8) + Single(Real(looks + 4) * Away(4)))) < Real(kZero);
    };
    if (!CanTrade())
    {
        // It isn't possible: the friend may say something about it
        const uint32_t actor = Load32(data + 364);
        if (actor == kNone || !stands)
            return 0;
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
            Call(ctx, base, actor_prepare_weapon_trade, actor, Load32(player + 40));
        return 1;
    }

    // What each of them has in the hand
    const auto WeaponOf = [&](uint32_t who) {
        const uint32_t its = Data(ctx, who), hand = Signed8(Load8(its + 602));
        return hand != kNone ? Load32(its + 608 + hand * 4) : kNone;
    };
    const uint32_t weapon = WeaponOf(unit), playersWeapon = WeaponOf(playerUnit);
    if (weapon == kNone)
        return 0;
    // The friend lets go of the weapon: an action of its own {+0 its kind, +4 at once?, .., 52 bytes}
    const uint32_t letGo = frame.Address(48);
    for (uint32_t i = 0; i < 52; i += 4)
        Store32(letGo + i, 0);
    Store32(letGo, actions::kPrimaryWeaponDrop);
    Store8(letGo + 4, 1);
    Call(ctx, base, unit_do_weapon_drop, unit, letGo);
    // The player takes it. If that is not possible, the friend keeps it
    const uint32_t playerHasIt = Call(ctx, base, unit_give_weapon, playerUnit, weapon, kInHand);
    if (!True(playerHasIt))
    {
        Call(ctx, base, unit_give_weapon, unit, weapon, kOnTheBack);
        return playerHasIt;
    }
    // The friend gets the player's weapon
    bool friendHasIt = false;
    if (playersWeapon != kNone)
    {
        if (Load8(Data(ctx, playersWeapon) + 353) != 0)
            Call(ctx, base, unit_drop_carried_weapon, playerUnit, playersWeapon, 0u, 0u);
        friendHasIt = True(Call(ctx, base, unit_give_weapon, unit, playersWeapon, kOnTheBack));
    }
    if (const uint32_t actor = Load32(data + 364); actor != kNone)
        Call(ctx, base, actor_say_about_weapon_trade, actor, Load32(action + 4), weapon, friendHasIt ? playersWeapon : kNone);
    // If it was in the middle of a small movement, that ends now
    if (True(Call(ctx, base, unit_does_action, unit, actions::kAiImpulse)))
        if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, actions::kAiImpulse); slot != 0)
            Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
    return playerHasIt;
})

// A character begins to take its weapon into the hand.
//   In:  r3 unit: the character
//        r4 the action: +0 how, +4 whether at once
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82382070, action_draw_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, unit);
    const uint32_t hand = Load8(data + 602);
    // Not if the hand is meant for a weapon that isn't there
    if (Signed8(hand) != kNone && (Load32(((Signed8(hand) + 152) << 2) + data)) == 0)
        return 0;
    const uint32_t how = Load32(action);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 at once, +13 which hand}
    Store8(frame.Address(1), 0);
    Store8(frame.Address(13), 0);
    Store32(frame.Address(8), how);
    Store8(frame.Address(12), Load8(action + 4));
    Store32(frame.Address(4), motor_tasks::kWeaponDraw);
    Store8(frame.Address(0), 1);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// A creature flies now: the movement changes to flying, with its animation.
//   In:  r3 unit: the creature
//   Out: r3 = always 1
H3_REPLACE_INT(823823A0, unit_begin_flying, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, unit);
    const uint32_t value = SignedShort(data + 358);
    Call(ctx, base, unit_begin_moving_animation, unit, 476u, 226u, 226u, 12u);
    Call(ctx, base, unit_state_change, value + data, unit, 4u);
    return 1;
})

// A creature leaves the ground and begins to fly, with an animation, or at once.
//   In:  r3 unit: the creature
//        r4 the task: +12 at once
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(82382420, motor_task_biped_ground_takeoff_submit_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // At once: only change the state. 4 is flying
    if (Load8(task + 12) != 0)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t wasChanged = Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, 4u);
        if (!True(wasChanged))
            return 0;
        return 1;
    }
    Call(ctx, base, object_get_origin, unit, frame.Address(56));
    Call(ctx, base, object_get_orientation, unit, frame.Address(40), 0u);
    const uint32_t isSmooth = Load8(task + 1);
    const uint32_t priority = Load32(task + 8);
    Store32(frame.Address(20), frame.Address(32));
    Store16(frame.Address(6), 1);
    Store8(frame.Address(15), isSmooth);
    // 477 is "takeoff", 476 "flight"
    const uint32_t hasBegun = Call(ctx, base, unit_begin_body_movement, unit, motor_tasks::kBipedGroundTakeoffSubmit, priority, 477u, 476u, 1u,
        frame.Address(56), frame.Address(40));
    if (hasBegun != 0)
        return 2;
    // It has no such animation: fly without one
    if (Load8(frame.Address(32)) != 0)
        Call(ctx, base, unit_begin_flying, unit);
    return 0;
})

// Goes on with the takeoff until the animation is over.
//   In:  r3 unit: the creature
//   Out: r3 = 0 while it goes on, 1 if it is over
H3_REPLACE_INT(82382530, motor_task_biped_ground_takeoff_submit_update, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    if (((uint32_t(Load16(SignedShort(data + 358) + data + 8))) & 1) == 0)
        return 1;
    return 0;
})

// The takeoff is stopped in the middle: the creature flies at once.
//   In:  r3 unit: the creature
//   Out: r3 = always 1
H3_REPLACE_INT(82382578, motor_task_biped_ground_takeoff_submit_interrupted, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, unit_begin_flying, unit);
    return 1;
})

// Goes on with a posture that a character takes only for some time.
//   In:  r3 unit: the character
//   Out: r3 = 1 if it is over
H3_REPLACE_INT(82382A00, motor_task_biped_ground_transient_posture_update, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    // Only while it is on the ground (state 0)
    if ((Load32(SignedShort(data + 358) + data)) == 0)
    {
        // Bit 0 is gone: the posture is over
        if (((uint32_t(Load16(SignedShort(data + 358) + data + 8))) & 1) == 0)
            return 1;
        const uint32_t recordOffset = SignedShort(data + 362);
        const uint32_t record = recordOffset + data;
        // It leans on something: the actor must not forget that thing meanwhile
        if (Load32(record + 92) != 0xFFFF)
        {
            const uint32_t actor = Load32(data + 364);
            if (actor != kNone)
                Call(ctx, base, actor_remember_obstacle_longer, actor, record + 92);
        }
    }
    return 0;
})

// A body begins to be taken: it turns to the small creature and plays the animation. It gets its full health back.
//   In:  r3 unit: the body
//        r4 the task: +4 and +8 how, +12 the creature
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(82382D38, motor_task_biped_ground_get_infected_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, object_get_origin, unit, frame.Address(48));
    Call(ctx, base, object_get_origin, Load32(task + 12), frame.Address(64));
    // The direction from the body to the creature, along the ground
    StoreFloat(frame.Address(32), Single(Real(frame.Address(64)) - Real(frame.Address(48))));
    StoreFloat(frame.Address(36), Single(Real(frame.Address(68)) - Real(frame.Address(52))));
    const double zero = Real(kZero);
    StoreFloat(frame.Address(40), zero);
    Call(ctx, base, vector3d_normalize, frame.Address(32));
    const double distance = ctx.f1.f64;
    // They are at the same place: keep its direction
    if (!(distance > zero))
        Call(ctx, base, object_get_orientation, unit, frame.Address(32), frame.Address(64));
    const uint32_t priority = Load32(task + 8);
    const uint32_t state = Load32(task + 4);
    Store32(frame.Address(20), 0);
    Store8(frame.Address(15), 0);
    Store16(frame.Address(6), 15);
    // 597 is "infection_wrestle"
    const uint32_t hasBegun = Call(ctx, base, unit_begin_body_movement, unit, state, priority, 597u, 226u, 1u, frame.Address(48),
        frame.Address(32));
    if (hasBegun != 0)
    {
        const uint32_t data = Data(ctx, unit);
        // The weapon goes away, and the health is full again
        Call(ctx, base, unit_holster_weapon, unit, 1u);
        StoreFloat(data + 248, Real(kOne));
        return 2;
    }
    return 0;
})

// A character begins to jump at an enemy for a hit.
//   In:  r3 unit: the character
//        r4 the task: +12 the target, +16 and +20 how
//   Out: r3 = always 1
H3_REPLACE_INT(82385610, motor_task_biped_lunge_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, biped_begin_lunge, unit, Load32(task + 12), Load32(task + 16), uint32_t(Load8(task + 20)));
    return 1;
})

// A dead body was moved to another place by the network: it is put out of walls, if it is stuck in one.
//   In:  r3 unit: the body
//   Out: r3 = always 1
H3_REPLACE_INT(823865B0, motor_task_biped_handle_simulation_warp_begin, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    enum DeadState : uint32_t { kIsLimp = 1, kLiesStill = 2 };
    constexpr uint32_t kPlaceSearch = 13;  // 13 for one that died just now, 14 for the others
    const uint32_t data = Data(ctx, unit);
    // Not if it sits in a vehicle or lies on something that carries it
    if (Load32(data + 16) != kNone)
        return 1;
    // If it lies still, it becomes limp first
    const uint32_t deadState = Load8(data + 24 + SignedShort(data + 358));
    if (deadState != kIsLimp
        && (deadState != kLiesStill || !True(Call(ctx, base, game_has_room_for_more, 1u)) || !True(Call(ctx, base, motor_dead_become_limp, unit,
            0u))))
        return 1;
    // Its body, which must be in the world of the physics
    const uint32_t bodyNumber = Load32(data + 160);
    if (bodyNumber == kNone)
        return 1;
    const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + (bodyNumber & 0xFFFF) * 144;
    if ((Load32(body + 4) >> 8 & 1) == 0 || Load32(body + 36) == 0)
        return 1;
    const uint32_t center = frame.Address(16), freePlace = frame.Address(32), place = frame.Address(48), transform = frame.Address(112);
    // The part that counts as the middle, if there is one
    const int32_t mainPart = Byte(body + 12);
    Call(ctx, base, body_get_center, body, mainPart < 0 || mainPart >= int32_t(Load32(body + 36)) ? kNone : uint32_t(mainPart), center);
    // Look for room next to it, 10 times, in steps of a tenth. One that died just now needs less
    const uint32_t isYoung = Call(ctx, base, object_timer_running_under_two_seconds, unit);
    Store32(frame.Address(4), freePlace);
    Store8(frame.Address(15), 0);
    ctx.f1.f64 = Real(kSmallRadius);
    ctx.f2.f64 = Real(kTenth);
    if (!True(Call(ctx, base, physics_find_free_place, isYoung, 0u, kPlaceSearch + (True(isYoung) ? 0 : 1), 10u, 0u, center, 0u, kNone)))
        return 1;
    const double moveX = Single(Real(freePlace) - Real(center)), moveY = Single(Real(freePlace + 4) - Real(center + 4));
    const double moveZ = Single(Real(freePlace + 8) - Real(center + 8));
    if (!(Single(moveY * moveY + Single(moveZ * moveZ + Single(moveX * moveX))) > Real(kNearlyZeroSquared)))
        return 1;
    // It is far enough: move each part of the body
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(body + 36)); ++i)
    {
        Call(ctx, base, body_part_get_place, body, i, place);
        StoreFloat(place + 40, Single(Real(place + 40) + moveX));
        StoreFloat(place + 44, Single(Real(place + 44) + moveY));
        StoreFloat(place + 48, Single(Real(place + 48) + moveZ));
        Call(ctx, base, placed_thing_get_transform, transform, place);
        Call(ctx, base, group_place_body, body, i, transform);
    }
    // Will it come to rest there?
    Call(ctx, base, unit_test_resting_contact, unit, 0u);
    return 1;
})

// Brings a dead body into a state: 0 lies still, 1 falls, others limp, so that physics move it.
//   In:  r3 unit: the body
//        r4 the task: +12 the state, +16 how
//   Out: r3 = always 1
H3_REPLACE_INT(82386900, motor_task_biped_dead_force_relaxation_state_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t state = Load32(task + 12);
    const uint32_t data = Data(ctx, unit);
    const uint32_t offset = SignedShort(data + 358);
    // 0: it lies still
    if (state < 1)
    {
        Call(ctx, base, motor_dead_begin_rest, unit);
    }
    else if (state != 1)
    {
        const uint32_t movement = offset + data;
        // It is limp already: begin again by falling
        if (Load8(movement + 24) == 2)
            Call(ctx, base, motor_dead_begin_falling, unit, uint32_t(Load8(task + 16)));
        // Only so many limp bodies at a time
        const uint32_t hasRoom = Call(ctx, base, game_has_room_for_more, 1u);
        if (True(hasRoom) && Load8(movement + 24) != 1)
            Call(ctx, base, motor_dead_become_limp, unit, 0u);
    }
    else
    {
        Call(ctx, base, motor_dead_begin_falling, unit, uint32_t(Load8(task + 16)));
    }
    return 1;
})

// A dead body begins to stand up again: it gets its health back and plays an animation from where it lies. There are four ways to do so.
//   In:  r3 unit: the body
//        r4 the task: +1 and +8 how, +12 which of the four ways
//   Out: r3 = 2 if it begins, 1 if it is done at once, 0 if it isn't possible
H3_REPLACE_INT(823869C8, motor_task_biped_dead_resurrect_begin, {
    // Animations and markers, with the numbers that the game has for these names
    enum Name : uint32_t {
        kResurrectFront = names::kResurrectFront,
        kResurrectBack = names::kResurrectBack,
        kUnarmed = names::kUnarmed,
        kCombat = names::kCombat,
        kBody = names::kBody,
        kInfectionFront = names::kInfectionFront,
        kInfectionBack = names::kInfectionBack,
        kThrashFront = names::kThrashFront,
        kThrashBack = names::kThrashBack,
    };
    // The four ways: which animation, which marker of the body must keep its place, and whether it is a creature of the Flood afterwards
    struct Way
    {
        uint32_t animation, marker;
        bool isRisen;
    };
    constexpr Way kWays[] = {
        {kResurrectFront, kBody, true}, {kResurrectBack, kBody, true}, {kThrashFront, kInfectionFront, false}, {kThrashBack, kInfectionBack, false}};
    enum { kNotPossible = 0, kIsDone = 1, kBegins = 2 };
    constexpr uint32_t kIsDead = 4, kFalls = 4, kTaskKind = 20, kMarkerUp = 84;
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    const uint32_t data = Data(ctx, unit), movement = data + SignedShort(data + 358);
    // Not while it is still in the air, or not to be seen
    if (True(Call(ctx, base, motor_dead_is_airborne, unit)) || (Load32(data + 4) & 0x80) != 0)
        return kNotPossible;

    // The body isn't dead any more: give it its health back
    const uint32_t deadState = Load8(movement + 24), limbs = data + SignedShort(data + 1018);
    Store32(data + 276, Load32(data + 276) & ~kIsDead);
    Call(ctx, base, object_refresh_clusters, unit);
    Call(ctx, base, object_recycling_candidate_set, unit, 0u, kNone);  // don't throw it away
    Call(ctx, base, object_repair_damage, unit);
    Store16(limbs, Load16(limbs) & ~kFalls);
    Call(ctx, base, motor_dead_begin_falling, unit, 0u);
    Call(ctx, base, unit_begin_usual_movement, unit);
    if ((Load32(data + 172) & 0x80) == 0)
        Call(ctx, base, object_wake_physics, unit);
    if (deadState != 0)
    {
        // Put it where it isn't in a wall, at most a fifth of a unit away
        const uint32_t from = frame.Address(32), to = frame.Address(16);
        Call(ctx, base, object_get_origin, unit, from);
        Store8(frame.Address(7), 0);
        ctx.f2.f64 = Real(kFifth);
        Call(ctx, base, object_place_near, unit, kNone, 0u, from, to, 0u, 0u, 0u);
    }

    // Begin the animation. Without weapons in its hands the body has to change to the animations for that first
    const uint32_t which = SignedShort(task + 12) - 1;
    const Way way = which < 4 ? kWays[which] : Way{kNone, kNone, false};
    const uint32_t oldPlace = frame.Address(144), marker = frame.Address(208);  // a place: {scale, +4 forward, +16 left, +28 up, +40 where}
    Call(ctx, base, object_get_world_matrix, unit, oldPlace);
    bool isPlaying = false, hasMarker = false;
    if (way.animation != kNone)
    {
        const uint32_t hands = Data(ctx, unit) + 602;
        if (Load8(hands) == 0xFF && Load8(hands + 1) == 0xFF)
            Call(ctx, base, unit_change_seat_animation, unit, uint32_t(kUnarmed), 0u, 1u);
        const uint32_t isSmooth = Load8(task + 1), priority = Load32(task + 8);
        Store32(frame.Address(4), 31);
        Store8(frame.Address(15), isSmooth);
        ctx.f1.f64 = Real(kTenth);
        isPlaying = Call(ctx, base, unit_begin_task_with_animation, unit, kTaskKind, priority, uint32_t(kCombat), way.animation, 0u, 15u,
            0u) != 0;
        if (isPlaying)
            hasMarker = int16_t(Call(ctx, base, object_markers_get, unit, way.marker, marker, 1u, 0u)) > 0;
    }
    // It isn't in the state "dead" any more, and perhaps it is a creature of the Flood now
    Call(ctx, base, unit_state_change, movement, unit, 0u);
    if (way.isRisen || !isPlaying)
        Call(ctx, base, unit_change_into_risen_form, unit);
    if (!isPlaying)
        return kIsDone;
    if (!hasMarker || Load32(data + 16) != kNone)
        return kBegins;

    // Until now the object lay as the body lies. Now it shall stand upright, and look to where the marker's lower side points
    const uint32_t forward = frame.Address(16), up = frame.Address(32);
    const double zero = Real(kZero), minusOne = Real(kMinusOne);
    const double downX = Single(Real(marker + kMarkerUp) * minusOne);
    const double downY = Single(Real(marker + kMarkerUp + 4) * minusOne);
    const double downZ = Single(Real(marker + kMarkerUp + 8) * minusOne);
    Copy(up, kUpX, 12);
    // First what is to its left, square to "up" (0, 0, 1) and "down of the marker" ..
    const double nothing = Single(downZ * zero);
    StoreFloat(forward, Single(nothing - downY));
    StoreFloat(forward + 4, Single(downX - nothing));
    StoreFloat(forward + 8, Single(downY * zero - Single(downX * zero)));
    Call(ctx, base, vector3d_normalize, forward);
    if (!(ctx.f1.f64 > zero))
        Copy(forward, kLeftX, 12);
    // .. and then forward, square to "left" and "up"
    const double leftX = Real(forward), leftY = Real(forward + 4), leftZ = Real(forward + 8);
    const double nothing2 = Single(leftZ * zero);
    StoreFloat(forward, Single(leftY - nothing2));
    StoreFloat(forward + 4, Single(nothing2 - leftX));
    StoreFloat(forward + 8, Single(leftX * zero - Single(leftY * zero)));
    Call(ctx, base, object_move_and_tell, unit, 0u, forward, up, 0u, 0u);
    Call(ctx, base, object_place_with_children, unit);

    // The first bone {turn (4 numbers), +16 where} is described from the object. The object has turned, but the bone must stay where it
    // was, so that nothing jumps: from the old place of the object into the world, and from there into the new place
    const uint32_t bone = data + SignedShort(data + 308), newPlace = frame.Address(80), where = frame.Address(16);
    Call(ctx, base, matrix4x3_from_forward_and_up, newPlace, forward, up);
    Copy(newPlace + 40, oldPlace + 40, 12);
    Call(ctx, base, matrix4x3_transform_point, oldPlace, bone + 16, where);
    Call(ctx, base, matrix4x3_inverse_transform_point, newPlace, where, where);
    // The same for its turn. A turn with its last number negated is the turn back
    const uint32_t oldTurn = frame.Address(64), newTurn = frame.Address(32), turn = frame.Address(48);
    Call(ctx, base, matrix3x3_to_quaternion, oldPlace + 4, oldTurn);
    Call(ctx, base, matrix3x3_to_quaternion, newPlace + 4, newTurn);
    StoreFloat(newTurn + 12, Single(Real(newTurn + 12) * minusOne));
    Call(ctx, base, quaternion_multiply, oldTurn, bone, turn);
    Call(ctx, base, quaternion_multiply, newTurn, turn, turn);
    Copy(bone + 16, where, 12);
    Copy(bone, turn, 16);
    return kBegins;
})

// The first animation for standing up is over. If the body was taken by the Flood, another one may follow.
//   In:  r3 unit: the body
//   Out: r3 = 1 if all is done
H3_REPLACE_INT(82386EB8, motor_task_biped_dead_resurrect_ended, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t isPlaying = Call(ctx, base, object_get_attachment_pair, unit, frame.Address(20), frame.Address(16));
    if (!True(isPlaying))
        return 1;
    const uint32_t animation = Load32(frame.Address(16));
    // 72 is "resurrect_front", 73 "resurrect_back". It was another one: try this
    if (animation == 72 || animation == 73)
        return 1;
    // Another character takes its place, such as one of the Flood
    const uint32_t isDone = Call(ctx, base, unit_change_into_risen_form, unit);
    if (True(isDone))
        return 1;
    Store8(frame.Address(7), 0);
    ctx.f1.f64 = Real(kTenth);
    const uint32_t hasBegun = Call(ctx, base, unit_request_animation, unit, 226u, 226u, 226u, 72u, 0u, 0u, 29u);
    return (uint32_t(uint8_t(hasBegun)) == 0 ? 1u : 0u);
})

// A dead body is deleted: a falling one is not counted any more.
//   In:  r3 unit: the body
//   Out: r3 = a leftover
H3_REPLACE_INT(82387060, motor_dead_delete, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    const uint32_t offset = SignedShort(data + 358);
    const uint32_t movement = offset + data;
    // State 1 is falling
    if (Load8(movement + 24) != 1)
        return movement;
    Call(ctx, base, counted_flag_3_set, movement, 0u);
    return movement;
})

// Does nothing.
H3_REPLACE_INT(8238709C, unused_function_8238709c, {
    return ctx.r3.u32;
})

// A body stops being a dead one: if it falls, it comes to rest first.
//   In:  r3 unit: the body
//   Out: r3 = a leftover
H3_REPLACE_INT(82388628, motor_dead_leave, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    if ((uint32_t(Load8(SignedShort(data + 358) + data + 24))) != 1)
        return unit;
    return Call(ctx, base, motor_dead_begin_rest, unit);
})

// Does nothing.
H3_REPLACE_INT(82388660, unused_function_82388660, {
    return ctx.r3.u32;
})

// A character that hangs on an enemy vehicle begins the animation for throwing out the driver.
//   In:  r3 unit: the character
//        r4 the task: +1 and +8 how
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(8238A028, motor_task_biped_vehicle_board_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t priority = Load32(task + 8);
    const double zero = Real(kZero);
    Store8(frame.Address(7), Load8(task + 1));
    ctx.f1.f64 = zero;
    // 184 is "board"
    const uint32_t hasBegun = Call(ctx, base, unit_begin_action, unit, motor_tasks::kBipedVehicleBoard, priority, 184u, 226u, 0u, 0u);
    if (hasBegun != 0)
        return 2;
    return 0;
})

// A character has boarded a vehicle: the one in the seat is thrown out, and the character sits down there, or jumps off.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
H3_REPLACE_INT(8238A090, unit_finish_boarding, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, unit);
    const uint32_t vehicle = Load32(data + 16);
    // It doesn't sit anywhere any more
    if (vehicle == kNone)
        return unit;
    const uint32_t seat = SignedShort(data + 582);
    if (seat == kNone)
        return unit;
    const uint32_t vehicleTag = Load32(Data(ctx, vehicle));
    const uint32_t seats = Load32(TagData(vehicleTag) + 676);
    const uint32_t offset = seat * 228;
    const uint32_t seatFacts = seats + offset;
    // +66 is the seat that is emptied from here
    if (Load16(seatFacts + 66) == 0xFFFF)
        return unit;
    // Bit 13: it takes over the seat
    if (((Load32(seatFacts) >> 13) & 1) != 0)
    {
        Call(ctx, base, unit_throw_out_rider, unit, 0u, 1u);
        Call(ctx, base, unit_start_and_keep_movement, unit, 1u, 0u, 0u, 0u, 0u);
        const uint32_t isSeated = Call(ctx, base, unit_sit_down, unit, vehicle, uint32_t(Load16(seatFacts + 66)), 1u, 0u, 0u, 0u);
        // That did not work: it is in the air (state 1)
        if (!True(isSeated))
            return Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, 1u);
        return Call(ctx, base, unit_settle_in_seat, unit);
    }
    // It only throws the other one out, and jumps off (state 1 is in the air)
    Call(ctx, base, unit_start_and_keep_movement, unit, 1u, 0u, 0u, 0u, 0u);
    return Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, 1u);
})

// Boarding is over.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(8238A1C8, motor_task_biped_vehicle_board_ended, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Throw out the one in the seat, and sit down there
    Call(ctx, base, unit_finish_boarding, unit);
    return 1;
})

// A character begins to be thrown out of its seat, with an animation, or at once.
//   In:  r3 unit: the character
//        r4 the task: +12 hard, +13 at once
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(8238A1F0, motor_task_biped_vehicle_ejection_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, unit);
    const uint32_t recordOffset = SignedShort(data + 362);
    // At once
    if (Load8(task + 13) != 0)
    {
        Call(ctx, base, motor_task_biped_vehicle_ejection_ended, unit);
        return 1;
    }
    const uint32_t isSmooth = Load8(task + 1);
    const uint32_t priority = Load32(task + 8);
    const double zero = Real(kZero);
    Store32(frame.Address(4), 29);
    Store8(frame.Address(15), isSmooth);
    ctx.f1.f64 = zero;
    // 185 is "ejection"
    const uint32_t hasBegun = Call(ctx, base, unit_begin_task_with_animation, unit, 11u, priority, 226u, 185u, 0u, 15u, 2u);
    if (hasBegun == 0)
        return 0;
    const uint32_t bits = Load32(recordOffset + data);
    // Bit 2 of the action's record: it is thrown out hard
    if (Load8(task + 12) != 0)
    {
        Store32(recordOffset + data, bits | 4);
        return 2;
    }
    Store32(recordOffset + data, bits & 0xFFFFFFFB);
    return 2;
})

// A character has thrown a grenade into the vehicle on which it hangs, and jumps off.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(8238A4D0, motor_task_vehicle_grenade_ended, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, unit);
    // Does it still hang on a vehicle, and in which seat?
    const uint32_t vehicle = Load32(data + 16);
    if (vehicle != kNone)
    {
        const uint32_t seat = Load16(data + 582);
        if (seat != 0xFFFF)
        {
            const uint32_t isBoardingSeat = Call(ctx, base, unit_seat_test_flag, vehicle, seat, 11u);
            // A seat that is only for boarding (bit 11): there is no reason to stay. State 1 is in the air
            if (True(isBoardingSeat))
            {
                Call(ctx, base, unit_start_and_keep_movement, unit, 1u, 0u, 0u, 0u, 0u);
                Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, 1u);
            }
        }
    }
    return 1;
})

// A flying creature lands at a place, with an animation if it has one.
//   In:  r3 unit: the creature
//        r4 the task: +12 whether there is a place, +16 the place, +28 the direction
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(8238A580, motor_task_biped_flying_land_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kLand = 687, kGoesOn = 2;  // (the first is the game's name "land")
    const uint32_t animation = frame.Address(32);
    // On the ground is state 0
    const auto StandOnGround = [&] { Call(ctx, base, unit_state_change, Data(ctx, unit) + SignedShort(Data(ctx, unit) + 358), unit, 0u); };
    // It needs a place
    if (Load8(task + 12) == 0)
        return 0;
    // The arguments 9 to 11 lie on the stack: 1, whether it is smooth, and nothing
    Store32(frame.Address(20), 0);
    Store8(frame.Address(15), Load8(task + 1));
    Store16(frame.Address(6), 1);
    const uint32_t hasBegun = Call(ctx, base, unit_begin_body_movement, unit, motor_tasks::kBipedFlyingLand, Load32(task + 8), kLand, names::kFlight,
        1u, task + 16, task + 28);
    Call(ctx, base, object_get_attachment_pair, unit, frame.Address(36), animation);
    // It lands with the animation
    if (hasBegun != 0 && Load32(animation) == kLand)
    {
        StandOnGround();
        return kGoesOn;
    }
    // Without one it simply stands there
    Store8(frame.Address(7), 0);
    ctx.f1.f64 = Real(kEight);
    if (!True(Call(ctx, base, unit_request_animation, unit, names::kCombat, names::kCurrent, names::kCurrent, names::kIdle, 0u, 0u, 31u)))
        return 0;
    StandOnGround();
    return 1;
})

// A creature has landed and moves on the ground now.
//   In:  r3 unit: the creature
//   Out: r3 = always 1
H3_REPLACE_INT(8238A6A0, motor_task_biped_flying_land_ended, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, unit_begin_moving_animation, unit, 138u, 226u, 226u, 12u);
    Call(ctx, base, character_movement_set_way, Data(ctx, unit) + 1216, 1u);
    return 1;
})

// A creature takes hold of a wall or a ceiling, at a place with a direction.
//   In:  r3 unit: the creature
//        r4 the task: +12 the place, +24 the direction, +32 at once
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(8238AE48, motor_task_biped_perch_attach_begin, {
    enum Answer : uint32_t { kNotPossible = 0, kIsDone = 1, kGoesOn = 2 };
    constexpr uint32_t kAttachMovement = 15, kPerched = 5;     // a movement of the whole body, a state of a character
    // In the task: whether it goes smoothly (byte), how important it is, the place, the direction, and whether to be there at once (byte)
    constexpr uint32_t kIsSmooth = 1, kPriority = 8, kPlace = 12, kDirection = 24, kIsAtOnce = 32;
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Not while it hangs on something, such as a vehicle
    if (Load32(Data(ctx, unit) + 16) != kNone)
        return uint32_t(kNotPossible);
    const double zero = Real(kZero);
    const uint32_t direction = frame.Address(40), wasReplaced = frame.Address(32);
    StoreFloat(direction, Real(task + kDirection));
    StoreFloat(direction + 4, Real(task + kDirection + 4));
    StoreFloat(direction + 8, zero);
    uint32_t answer = kIsDone;
    if (Load8(task + kIsAtOnce) != 0)
    {
        // Turn it there, and put it to the place
        Call(ctx, base, vector3d_normalize, direction);
        if (ctx.f1.f64 > zero)
            Call(ctx, base, object_move_and_tell, unit, 0u, direction, kUpX, 0u, 0u);
        Call(ctx, base, unit_place_at_wall, unit, task + kPlace);
    }
    else
    {
        // Begin the movement. Three more arguments lie on the stack: bits (2 bytes), don't ask whether it may (1 byte), and where to put
        // 1 if only the usual animation could begin
        Store16(frame.Address(6), kAttachMovement);
        Store8(frame.Address(15), Load8(task + kIsSmooth));
        Store32(frame.Address(20), wasReplaced);
        if (Call(ctx, base, unit_begin_body_movement, unit, kAttachMovement, Load32(task + kPriority), names::kAttach, names::kClimb, 1u,
            task + kPlace, direction) != 0)
            answer = kGoesOn;
        else if (Load8(wasReplaced) == 0)
            return uint32_t(kNotPossible);
    }
    const uint32_t data = Data(ctx, unit);
    Call(ctx, base, unit_state_change, data + SignedShort(data + 358), unit, kPerched);
    return answer;
})

// A creature holds a wall now: the object is moved to where the animation has ended, and its first bone back, so that nothing is seen to
// jump.
//   In:  r3 unit: the creature
//   Out: r3 = always 1
H3_REPLACE_INT(8238AFA8, motor_task_biped_perch_attach_ended, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kMatrixBytes = 52, kHoldsWall = 4;
    GuestFrame frame(ctx, base, 304);
    const uint32_t wanted = frame.Address(0), matrix = frame.Address(80), boneInWorld = frame.Address(144), fromWorld = frame.Address(208),
        turn = frame.Address(64);
    // Where its first bone is seen now
    const uint32_t data = Data(ctx, unit);
    Call(ctx, base, memory_copy, boneInWorld, data + SignedShort(data + 316), uint32_t(kMatrixBytes));
    Call(ctx, base, unit_begin_moving_animation, unit, names::kClimb, names::kCurrent, names::kCurrent, names::kIdle);
    // How the bone stands at the end of the animation
    if (True(Call(ctx, base, unit_get_animation_end, unit, names::kClimb, names::kIdle, 0u, 3u, wanted)))
    {
        // Where must the object be, so that the bone stays where it is? Move it there
        Call(ctx, base, matrix4x3_inverse, wanted, matrix);
        Call(ctx, base, matrix4x3_multiply, boneInWorld, matrix, wanted);
        Call(ctx, base, unit_place_at_wall, unit, wanted + 40);
        // The bone as seen from the object's new place. The bones are stored as {a turn (a quaternion), +16 the place, ..}
        const uint32_t moved = Data(ctx, unit), firstBone = moved + SignedShort(moved + 308);
        Call(ctx, base, object_get_world_matrix, unit, matrix);
        Call(ctx, base, matrix4x3_inverse, matrix, fromWorld);
        Call(ctx, base, matrix4x3_multiply, fromWorld, boneInWorld, wanted);
        Call(ctx, base, matrix3x3_to_quaternion, wanted + 4, turn);
        Copy(firstBone + 16, wanted + 40, 12);
        Copy(firstBone, turn, 16);
    }
    // {.., +358 where its state is, ..}, and in that: {.., +10 (byte) what it does at the wall, ..}
    const uint32_t now = Data(ctx, unit);
    Store8(now + SignedShort(now + 358) + 10, kHoldsWall);
    return 1;
})

// A creature has let go of a wall and moves on the ground again.
//   In:  r3 unit: the creature
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8238B118, motor_task_biped_perch_detach_ended, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, unit);
    const uint32_t value = SignedShort(data + 358);
    const uint32_t mode = Call(ctx, base, unit_get_combat_or_armored_mode, unit);
    Call(ctx, base, unit_begin_moving_animation, unit, mode, 226u, 226u, 12u);
    return Call(ctx, base, unit_state_change, value + data, unit, 0u);
})
