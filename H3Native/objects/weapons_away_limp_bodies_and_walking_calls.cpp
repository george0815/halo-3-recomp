// Units that put a weapon away or throw equipment, limp bodies that are pushed and come to rest, the names of the animations that fit how a
// unit moves, walking and turning, and three small parts of the network and of sessions.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/network_names.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82093F18, life_cycle_sessions_are_ready);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820DBED0, smooth_number_set_goal);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E8BF0, object_animation_graph_has_mode);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);  // sets the velocity of a part of a physics body
H3_GAME_FUNCTION(820F1B10, physics_body_get_mass);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82102AC0, animation_state_seconds_get);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(8211A238, animation_state_needs_start);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(8225D0D8, physics_find_free_place);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(8228EFF0, object_has_animation);
H3_GAME_FUNCTION(8228FF10, animation_start_by_name);
H3_GAME_FUNCTION(822B1B38, flying_character_get_axes_upright);
H3_GAME_FUNCTION(822DF170, flying_character_get_axes_on_surface);
H3_GAME_FUNCTION(822FBE70, animation_channel_get_length_seconds);
H3_GAME_FUNCTION(822FD460, animation_cursor_set_fraction);
H3_GAME_FUNCTION(82300158, flying_character_get_axes_banked);
H3_GAME_FUNCTION(82320230, object_set_display_part);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(8232F468, object_inherit_root_slot_flags);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(8233C760, object_repair_damage);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8234A880, weapon_begin_put_away);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(8235A450, unit_find_drop_place);
H3_GAME_FUNCTION(8237E638, unit_play_weapon_effect);
H3_GAME_FUNCTION(8237E8B0, unit_put_weapon_down);
H3_GAME_FUNCTION(8237F460, unit_create_equipment_in_hand);
H3_GAME_FUNCTION(8237F7B0, unit_throw_away_grenade);
H3_GAME_FUNCTION(8237FAE0, unit_get_throw_velocity);
H3_GAME_FUNCTION(82383B50, biped_get_stance);
H3_GAME_FUNCTION(82389EA0, motor_dead_is_airborne);
H3_GAME_FUNCTION(82393460, unit_choose_walk_animations);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(823B38D8, session_update_own_players);
H3_GAME_FUNCTION(823BF538, simulation_find_console);
H3_GAME_FUNCTION(823CCA70, session_create);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823DDC90, matchmaking_describe_search);
H3_GAME_FUNCTION(823DDEC0, matchmaking_describe_found_match);
H3_GAME_FUNCTION(823E3870, matchmaking_describe_preparing);
H3_GAME_FUNCTION(823E6198, matchmaking_describe_gathering);
H3_GAME_FUNCTION(823E9000, matchmaking_describe_ready_match);
H3_GAME_FUNCTION(823EB490, results_describe_state);
H3_GAME_FUNCTION(824F9C80, vehicle_begin_as_thrown_turret);
H3_GAME_FUNCTION(8251E0F8, actor_aim_equipment);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8263B708, havok_body_wake);  // wakes a body of the physics

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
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

    // Names of animations and of ways to stand, as the tags know them; "current" is whatever it is now
    constexpr uint32_t kIdle = names::kIdle, kTurnLeft = names::kTurnLeft, kTurnRight = names::kTurnRight, kMoveFront = names::kMoveFront,
        kMoveBack = names::kMoveBack, kMoveLeft = names::kMoveLeft, kMoveRight = names::kMoveRight;
    constexpr uint32_t kClimbUp = names::kClimbUp, kClimbDown = names::kClimbDown, kStunnedFront = names::kStunnedFront,
        kStunnedBack = names::kStunnedBack, kStunnedLeft = names::kStunnedLeft, kStunnedRight = names::kStunnedRight;
    constexpr uint32_t kAirborneDead = names::kAirborneDead, kLandingDead = names::kLandingDead, kCombat = names::kCombat, kCrouch = names::kCrouch,
        kCurrent = names::kCurrent, kFlight = names::kFlight;
    constexpr uint32_t kNoMotion = 0x8203AA90, kUp = 0x8203AAE4;  // (0, 0, 0) and (0, 0, 1)
    constexpr uint32_t kMinusOne = 0x82032938;
    constexpr uint32_t kMatrixBytes = 52;                   // {how large, +4 forward, +16 left, +28 up, +40 where}
    constexpr uint32_t kWalkingPart = 0x8273DDF4;           // which part of an animation state is the one for walking
    constexpr uint32_t kLeapBits = 13756, kLeapWhich = 13808, kLeapBusy = 13810;  // in a biped's data

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    double TickSeconds(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }
    uint32_t Animations(uint32_t data) { return data + uint32_t(Short(data + 336)); }
    uint32_t MotorTask(uint32_t data) { return data + uint32_t(Short(data + 358)); }
    uint32_t Body(uint32_t data) { return Element(Load32(kPhysicsBodies), Load32(data + 160), 144); }
    double Larger(double value, double least) { return value > least ? value : least; }
    // What the kind of an object's animations can do, or 0
    uint32_t AnimationKind(uint32_t animations)
    {
        const uint32_t kind = Load32(animations + 116);
        return kind <= 2 ? kMixingBoards + kind * 300 : 0;
    }
    // One of the walking parts of an animation state, each with a weight that goes up and down
    uint32_t WalkingPart(uint32_t animations, uint32_t bytes)
    {
        return Load32(kWalkingPart) * bytes + Load32(AnimationKind(animations) + 20) + animations + 176;
    }
    // The animation for the way that a unit moves: 1 not at all, 2 to 5 where it goes, 6 to 9 from where it was hit, 10 and 11 on a ladder
    uint32_t NameOfMovement(uint32_t way)
    {
        constexpr uint32_t kNames[] = {kIdle, kMoveRight, kMoveLeft, kMoveFront, kMoveBack, kStunnedRight,
                                       kStunnedLeft, kStunnedFront, kStunnedBack, kClimbUp, kClimbDown};
        return way - 1 <= 10 ? kNames[way - 1] : kNone;
    }
}

// Puts the weapon in one of a unit's hands away, or lets go of it at once.
//   In:  r3 the unit; r4 what to say with the request; r5 1: at once, without an animation; r6 1: and end the motions of that hand;
//        r7 1: quietly; r8 1 for the first hand, 0 for the second
//   Out: r3 = 1 if the hand is free now
// (name unconfirmed)
H3_REPLACE_INT(8237E6A8, unit_put_away_weapon, {
    constexpr uint32_t kPutsAway = 27;                                         // a kind of request
    constexpr uint32_t kBlendSeconds = 0x8202AEE0;                             // 0.2667
    constexpr uint32_t kFirstHand = 4, kSecondHand = 8, kNobodyElse = 0xFF;    // the motions of the hands
    const uint32_t unit = ctx.r3.u32, reason = ctx.r4.u32, atOnce = ctx.r5.u32, endsMotions = ctx.r6.u32, quietly = ctx.r7.u32;
    const uint32_t handGiven = ctx.r8.u32, hand = (handGiven & 0xFF) == 0 ? 1 : 0, data = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t request = frame.Address(0);
    const int32_t slot = Byte(data + 602 + hand);
    const uint32_t weapon = slot != -1 ? Load32(data + 608 + uint32_t(slot) * 4) : kNone;
    if (weapon == kNone)
        return 1;
    const uint32_t name = hand == 0 ? names::kPutAway : names::kPutAwayLeft;
    const uint32_t channel = Call(ctx, base, object_get_animation_channel, unit, hand + 2);
    if (Load32(channel + 4) == name && !True(atOnce))
        return 0;  // it is doing that already
    uint32_t isFree = 1;
    if (!(True(quietly) && True(atOnce)) && True(Call(ctx, base, weapon_begin_put_away, weapon, quietly, atOnce)))
    {
        Call(ctx, base, unit_stop_zoom, unit, 0u);
        if (!True(quietly))
            Call(ctx, base, unit_play_weapon_effect, unit, hand + 18);
        if (!True(atOnce))
        {
            // With an animation: the unit is asked for it {1, 1, .., +4 what, +8 why, +12 the name, +16 which hand, +20 how quickly}
            Store32(request + 8, reason);
            Store32(request + 12, name);
            Store8(request, 1);
            Store8(request + 1, 1);
            StoreFloat(request + 20, Real(kBlendSeconds));
            Store32(request + 4, kPutsAway);
            Store32(request + 16, hand == 0 ? 0 : 3);
            isFree = Call(ctx, base, motor_submit_task, unit, request) == 0 ? 1 : 0;
        }
        else if (True(endsMotions))
        {
            uint32_t motions = kSecondHand;
            if (hand == 0)
                motions = Load8(Data(ctx, unit) + 607) == kNobodyElse ? kFirstHand | kSecondHand : kFirstHand;
            Call(ctx, base, motor_stop_slots, unit, motions, motions);
        }
    }
    if (isFree != 0)
        Call(ctx, base, unit_put_weapon_down, unit, handGiven);
    return isFree;
})

// Lets a unit throw the equipment that it holds: makes the thing that flies, with its motion, effect and sound.
//   In:  r3 the unit; r5 where from, or 0; r6 to pass on
// (name unconfirmed)
H3_REPLACE_INT(82380DA8, unit_throw_equipment, {
    constexpr uint32_t kAnyType = kNone, kIsEquipment = 3;                        // a type of object
    constexpr uint32_t kUsualBlend = 29;          // names, and how to go over into it
    const uint32_t unit = ctx.r3.u32, from = ctx.r5.u32, data = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t look = frame.Address(24), motion = frame.Address(40), level = frame.Address(56), own = frame.Address(72);
    const uint32_t place = frame.Address(88), hand = data + uint32_t(Short(data + 362));  // {.., +12 what is held, +16 its tag}
    if (Load32(hand + 12) != kNone && Call(ctx, base, object_try_and_get_and_verify_type, Load32(hand + 12), kAnyType) == 0)
        Store32(hand + 12, kNone);
    const uint32_t held = Load32(hand + 12);
    if (held == kNone)
        return ctx.r3.u32;

    // Where the unit looks, and the same but level
    const uint32_t looksAt = Data(ctx, unit) + 424;
    Copy(look, looksAt, 12);
    Copy(motion, looksAt, 12);
    Copy(level, looksAt, 8);
    StoreFloat(level + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize, level);
    if (ctx.f1.f64 == Real(kMinusOne))
        return ctx.r3.u32;

    // What the tag says about throwing it {.., +12 what is held next, +28 effect, +32 from where, +44 how fast, +48 a marker}
    uint32_t tag = 0, throwing = 0;
    if (const uint32_t handle = Load32(hand + 16); handle != kNone)
    {
        tag = TagData(handle);
        if (int32_t(Load32(tag + 476)) > 0)
            throwing = Load32(tag + 480);
    }
    if (throwing != 0)
    {
        ctx.f1.f64 = Real(throwing + 32);
        ctx.f2.f64 = Real(throwing + 36);
        ctx.f3.f64 = Real(throwing + 40);
        Call(ctx, base, unit_find_drop_place, unit, 0u, 0u, 0u, Load16(throwing + 48), place);
        if (!True(Call(ctx, base, object_player_is_here_on_client, unit, 1u)) && Load8(hand + 7) == 0)
        {
            // The next one comes into the hand, and the old one goes
            const uint32_t before = Load32(hand + 12);
            if (True(Call(ctx, base, unit_create_equipment_in_hand, unit, Load32(throwing + 12), 0u)) && before != Load32(hand + 12))
                Call(ctx, base, object_delete, before);
        }
    }
    else
        Call(ctx, base, object_get_origin, held, place);

    // How fast it flies: as an actor plans it, or as the tag says
    const uint32_t actor = Load32(data + 364);
    if (actor != kNone && True(Call(ctx, base, actor_aim_equipment, actor, Load32(hand + 12), motion)))
    {
        Copy(own, motion, 8);
        StoreFloat(own + 8, Real(kZero));
        Call(ctx, base, vector3d_normalize, own);
        if (ctx.f1.f64 > Real(kZero))
        {
            Copy(look, motion, 12);
            Copy(level, own, 12);
            Call(ctx, base, vector3d_normalize, look);
        }
    }
    else if (throwing != 0)
    {
        const uint32_t begin = from != 0 ? from : Call(ctx, base, object_get_origin, unit, frame.Address(104));
        Call(ctx, base, unit_get_throw_velocity, unit, 1u, begin, look, own);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(motion + i, Single(Real(look + i) * Real(throwing + 44) + Real(own + i)));
    }

    // The thing that flies
    Store8(frame.Address(7), 0);
    const uint32_t thrown = Call(ctx, base, unit_throw_away_grenade, unit, from, 0u, place, level, kUp, motion, 0u);
    if (thrown != kNone)
    {
        Call(ctx, base, object_inherit_root_slot_flags, unit, thrown);
        Call(ctx, base, unit_get_damage_owner, unit, own);  // who did it
        Call(ctx, base, object_set_vector_192, thrown, own, 1u);
        const uint32_t entry = ObjectEntry(ctx, thrown);
        if ((ShiftBit(Load8(entry + 3)) & 1u << kIsEquipment) != 0)
        {
            Copy(Load32(entry + 12) + 384, own, 12);
            const uint32_t thrownData = Data(ctx, thrown);
            if (Load16(thrownData + 336) != 0xFFFF)
                Call(ctx, base, animation_start_by_name, Animations(thrownData), kCurrent, kCurrent, kCurrent, names::kDeploy, names::kOccupied,
                    kUsualBlend);
        }
        Call(ctx, base, vehicle_begin_as_thrown_turret, thrown, unit);
    }

    // The effect, and a sound for the player who did it
    if (throwing != 0)
    {
        if (const uint32_t effect = Load32(throwing + 28); effect != kNone)
            Call(ctx, base, effect_start_at_hit, effect, place, look, kUp, 1u, 1u, 0u, 0u);
        const uint32_t sound = Load32(tag + 604), player = Load32(data + 380);
        if (sound != kNone && player != kNone && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((player & 0xFFFF) + 29) * 4) != kNone)
        {
            ctx.f1.f64 = Real(kOne);
            Call(ctx, base, sound_play_without_place, sound);
        }
    }
    return ctx.r3.u32;
})

// Limits by how much a biped may turn in this tick, so that a point in front of it stays as far away as it is while the biped moves on.
//   In:  r3 the biped; f1 the angle
//   Out: f1 = the angle, limited
// (name unconfirmed)
H3_REPLACE_FLOAT(82382FB0, biped_limit_turn, {
    constexpr uint32_t kIsLimited = 6, kTurnsFreely = 3;  // bits at +1096, and in the tag
    const uint32_t biped = ctx.r3.u32, data = Data(ctx, biped);
    ppc::FlushModeOff flushModeOff(ctx);
    const double angle = ctx.f1.f64;
    GuestFrame frame(ctx, base, 256);
    const uint32_t wayA = frame.Address(0), wayB = frame.Address(8), point = frame.Address(24), own = frame.Address(48);
    const uint32_t moved = frame.Address(112);
    if (!Bit(Load16(data + 1096), kIsLimited) || Bit(Load32(TagData(Load32(data)) + 908), kTurnsFreely))
        return float(angle);
    // Where the biped's own place is, seen from that point
    Call(ctx, base, object_get_world_matrix, biped, own);
    Call(ctx, base, memory_copy, moved, own, kMatrixBytes);
    Call(ctx, base, matrix4x3_transform_point, own, data + 1380, moved + 40);
    Call(ctx, base, matrix4x3_inverse_transform_point, moved, own + 40, point);
    const double least = Real(kAlmostNothing), y = Real(point + 4), x = Real(point);
    const double far = Single(x * x + Single(y * y));
    if (!(far > least))
        return float(angle);

    // Where it was before this tick
    Call(ctx, base, object_get_velocities, biped, wayB, 0u);
    const double speedX = Real(wayB), speedY = Real(wayB + 4), seconds = TickSeconds(ctx);
    const double beforeX = Single(-(seconds * speedX - Real(own + 40))), beforeY = Single(-(seconds * speedY - Real(own + 44)));
    if (Single(speedY * speedY + Single(speedX * speedX)) < least)
        return float(Real(kZero));
    StoreFloat(wayA, speedX);
    StoreFloat(wayA + 4, speedY);
    Call(ctx, base, vector2d_normalize, wayA);

    // Where the line of its motion meets the circle around the point: two places, or none
    const double wayY = Real(wayA + 4), minusX = -Real(wayA), one = Real(kOne);
    const double across = Single(Single(minusX + beforeY) * beforeX - Single(Single(wayY + beforeX) * beforeY));
    const double length = Single(minusX * minusX + Single(wayY * wayY));
    const double inside = Single(Single(length * far) - Single(across * across));
    if (!(inside > Real(kZero)))
        return float(angle);
    const double scale = Single(one / length), root = Single(std::sqrt(inside));
    const double middleX = Single(across * minusX), middleY = -Single(across * wayY);
    const double awayX = Single(Single(root * (minusX < Real(kZero) ? Real(kMinusOne) : one)) * wayY);
    const double awayY = Single(root * std::fabs(minusX));
    StoreFloat(wayA + 4, Single(Single(middleY + awayY) * scale));
    StoreFloat(wayA, Single(Single(awayX + middleX) * scale));
    Call(ctx, base, vector2d_normalize, wayA);
    StoreFloat(wayB, Single(Single(middleX - awayX) * scale));
    StoreFloat(wayB + 4, Single(Single(middleY - awayY) * scale));
    Call(ctx, base, vector2d_normalize, wayB);

    // The angles to both are the limits
    Call(ctx, base, vector2d_angle_between, point, wayA);
    const double a = ctx.f1.f64;
    Call(ctx, base, vector2d_angle_between, point, wayB);
    const double b = ctx.f1.f64, low = a > b ? b : a, high = a > b ? a : b;
    const double atLeast = angle > low ? angle : low;
    return float(atLeast < high ? atLeast : high);
})

// Chooses how a unit stands and which animation of its legs fits how it moves.
//   In:  r3 the unit; r4 the way that it moves; r5 a byte to pass on; r6 where to put how it stands; r7 the animation, "idle" at first;
//        r8 where to put that byte
// (name unconfirmed)
H3_REPLACE_INT(82383EB8, unit_choose_leg_animation, {
    constexpr uint32_t kIsBusy = 1, kKeepsTurning = 2;
    const uint32_t unit = ctx.r3.u32, way = ctx.r4.u32, passedOn = ctx.r5.u32, stand = ctx.r6.u32, animation = ctx.r7.u32;
    const uint32_t passedOnTo = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load16(MotorTask(Data(ctx, unit)) + 32) == kIsBusy)
        return ctx.r3.u32;
    const uint32_t wanted = Call(ctx, base, biped_get_stance, unit);
    Store32(stand, wanted);
    if (!True(Call(ctx, base, object_animation_graph_has_mode, unit, wanted)))
        Store32(stand, kCombat);  // it has no animations for that
    if (Load32(animation) != kIdle)
        return ctx.r3.u32;
    if (const uint32_t name = NameOfMovement(way); name != kNone)
        Store32(animation, name);
    if (way != 0)
        Store8(passedOnTo, passedOn);
    if (Load32(animation) == kIdle && Load8(passedOnTo) == 0)
    {
        // It turned on the spot until now: it goes on with that
        const uint32_t channel = Call(ctx, base, object_get_animation_channel, unit, 0u);
        const int32_t name = int32_t(Load32(channel + 4));
        if ((Load8(channel + 50) & kKeepsTurning) == 0 && name >= int32_t(kTurnLeft) && name <= int32_t(kTurnRight))
            Store32(animation, uint32_t(name));
    }
    return ctx.r3.u32;
})

// Pushes a limp body when something hits it, so that it turns over: the parts on the one side get more of it than those on the other.
//   In:  r3 the object; r4 which part was hit; r5 the direction
// (name unconfirmed)
H3_REPLACE_INT(82387F50, limp_body_turn_over, {
    constexpr uint32_t kSlowest = 0x8203AA78;                                       // 0.001
    constexpr uint32_t kPushFrom = 0x82026484, kPushMore = 0x82058A54;              // 1.5 and 1.75
    constexpr uint32_t kUpScale = 0x82022B14, kBySpeed = 0x82058A50;                // 0.75 and 0.4167
    constexpr uint32_t kStrongest = 0x820226CC, kOtherSide = 0x820008C8;            // 0.7 and 0.65
    constexpr uint32_t kHitPart = 0x820242D8;  // 2.0: how much more the part that was hit gets
    constexpr uint32_t kCannotMove = 7, kPartBytes = 72;
    const uint32_t object = ctx.r3.u32, hitPart = ctx.r4.u32, direction = ctx.r5.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t speed = frame.Address(0), sideways = frame.Address(32), place = frame.Address(48), pushed = frame.Address(64);
    if (Load32(data + 160) == kNone)
        return ctx.r3.u32;
    const uint32_t tag = TagData(Load32(data)), body = Body(data);
    const double one = Real(kOne), zero = Real(kZero), half = Real(kHalf);
    const auto Parts = [&] { return int32_t(Load32(body + 36)); };

    // Two random numbers: how strong, and how much of it goes up
    const uint32_t seed = TlsSlot(ctx, kRandomSeed);
    const double strength = Single(NextRandomUnit(seed) * Real(kPushMore) + Real(kPushFrom));
    const double upRandom = Single(Single(double(NextRandom(seed) >> 16)) * Real(kRandomToUnit) + one);
    const double upward = Single(upRandom * Real(kUpScale));

    // More if it is fast already, but less against its motion
    Call(ctx, base, object_get_relative_velocities, object, speed, 0u, 0u, 0u);
    const double speedX = Real(speed), speedY = Real(speed + 4), speedZ = Real(speed + 8);
    const double fast = Single(std::sqrt(Single(speedX * speedX + Single(speedY * speedY + Single(speedZ * speedZ)))));
    double bySpeed = Single(ClampToUnit(Single(fast * Real(kBySpeed))) * half);
    Call(ctx, base, vector3d_normalize, speed);
    if (ctx.f1.f64 != zero)
    {
        Copy(sideways, direction, 12);
        Call(ctx, base, vector3d_normalize, sideways);
        if (ctx.f1.f64 != zero)
        {
            const double same = Single(Real(sideways) * Real(speed) +
                                       Single(Real(sideways + 4) * Real(speed + 4) + Single(Real(speed + 8) * Real(sideways + 8))));
            if (same < zero)
                bySpeed = Single(-(same * half - bySpeed));
        }
    }
    const double much = Single(Single(bySpeed + one) * half);
    const double push = Single(much * strength), up = Single(much * upward);

    // The middle of all parts, by their weight
    Call(ctx, base, body_get_center, body, hitPart, place);
    double middleX = Real(kNoMotion), middleY = Real(kNoMotion + 4), middleZ = Real(kNoMotion + 8), total = zero;
    for (int32_t i = 0; i < Parts(); ++i)
    {
        Call(ctx, base, physics_body_get_mass, body, uint32_t(i));
        const double weight = Single(double(ppc::Fctiwz(ctx.f1.f64)));
        Call(ctx, base, body_get_center, body, uint32_t(i), sideways);
        total = Single(weight + total);
        middleX = Single(Real(sideways) * weight + middleX);
        middleY = Single(Real(sideways + 4) * weight + middleY);
        middleZ = Single(Real(sideways + 8) * weight + middleZ);
    }
    const double share = Single(one / total);
    middleZ = Single(middleZ * share);
    middleY = Single(middleY * share);
    middleX = Single(middleX * share);

    // The way from there to the part that was hit
    double axisZ = Single(Real(place + 8) - middleZ), axisY = Single(Real(place + 4) - middleY), axisX = Single(Real(place) - middleX);
    double length = Single(std::sqrt(Single(axisX * axisX + Single(axisZ * axisZ + Single(axisY * axisY)))));
    if (std::fabs(length) < Real(kAlmostNothing))
        length = zero;
    else
    {
        const double scale = Single(one / length);
        axisX = Single(scale * axisX);
        axisY = Single(axisY * scale);
        axisZ = Single(axisZ * scale);
    }
    if (!(length > Real(kSlowest)))
        return ctx.r3.u32;
    // What of the direction goes across that way
    const double toX = Real(direction), toY = Real(direction + 4), toZ = Real(direction + 8);
    const double along = Single(toX * axisX + Single(toZ * axisZ + Single(toY * axisY)));
    StoreFloat(sideways, Single(toX - Single(axisX * along)));
    StoreFloat(sideways + 4, Single(toY - Single(axisY * along)));
    StoreFloat(sideways + 8, Single(toZ - Single(axisZ * along)));
    Call(ctx, base, vector3d_normalize, sideways);
    if (ctx.f1.f64 == zero)
        return ctx.r3.u32;
    const double own = Real(tag + 888), limited = Single((own < Real(kStrongest) ? own : Real(kStrongest)) * push);
    const double pushX = Single(Real(sideways) * limited), pushY = Single(Real(sideways + 4) * limited);
    const double pushZ = Single(Real(sideways + 8) * limited);

    // How far a part is out on that way; the farthest one gets all of it
    const auto Out = [&](int32_t i) {
        Call(ctx, base, body_get_center, body, uint32_t(i), place);
        const double y = Single(Real(place + 4) - middleY), z = Single(Real(place + 8) - middleZ), x = Single(Real(place) - middleX);
        return Single(x * axisX + Single(z * axisZ + Single(y * axisY)));
    };
    double farthest = zero;
    for (int32_t i = 0; i < Parts(); ++i)
        if (const double out = Out(i); !(farthest > out))
            farthest = out;
    if (Parts() <= 0)
        return ctx.r3.u32;
    const double byFarthest = Single(one / farthest), hitMore = Real(kHitPart), otherSide = Real(kOtherSide);
    for (int32_t i = 0; i < Parts(); ++i)
    {
        const double out = Out(i);
        double part = Single(Single((out < zero ? otherSide : one) * byFarthest) * out);
        if (uint32_t(i) == hitPart)
            part = Single(part * hitMore);
        const double addX = Single(pushX * part), addY = Single(pushY * part), addZ = Single(pushZ * part + up);
        const uint32_t shape = Load32(Load32(body + 32) + uint32_t(i) * kPartBytes + 64);
        if (Load8(shape + 168) == kCannotMove)
            continue;
        StoreFloat(pushed, Single(Real(shape + 384) + addX));
        StoreFloat(pushed + 4, Single(Real(shape + 388) + addY));
        StoreFloat(pushed + 8, Single(Real(shape + 392) + addZ));
        StoreFloat(pushed + 12, zero);
        Call(ctx, base, havok_body_wake, shape);
        CallMethod(ctx, base, shape + 160, 60, pushed);
    }
    return ctx.r3.u32;
})

// Lets all parts of a limp body move at least as fast as a push says, in the direction of the push.
//   In:  r3 the object; r5 the push
// (name unconfirmed)
H3_REPLACE_INT(823884D0, limp_body_push, {
    const uint32_t object = ctx.r3.u32, push = ctx.r5.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t way = frame.Address(0), own = frame.Address(16), added = frame.Address(32);
    // Without a body in the physics nothing can be pushed
    if (Load32(data + 160) == kNone)
        return ctx.r3.u32;
    const uint32_t body = Body(data);
    Call(ctx, base, object_get_relative_velocities, object, own, 0u, added, 0u);
    Copy(way, push, 12);
    Call(ctx, base, vector3d_normalize, way);
    const double wanted = ctx.f1.f64, zero = Real(kZero);
    if (wanted == zero)
        return ctx.r3.u32;
    // How fast it goes that way already
    const double x = Real(way), y = Real(way + 4), z = Real(way + 8), ownX = Real(own), ownY = Real(own + 4), ownZ = Real(own + 8);
    const double already = Single(ownZ * z + Single(ownY * y + Single(x * ownX)));
    // Only what is missing up to the push is added. If it goes the other way that doesn't count
    const double more = Single(wanted - (already > zero ? already : zero));
    if (!(more > zero))
        return ctx.r3.u32;
    StoreFloat(added, Single(x * more + Single(Real(added) + ownX)));
    StoreFloat(added + 4, Single(y * more + Single(Real(added + 4) + ownY)));
    StoreFloat(added + 8, Single(z * more + Single(Real(added + 8) + ownZ)));
    // All parts get the same speed, so the body isn't torn apart
    for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
        Call(ctx, base, body_part_set_speed, body, uint32_t(i), added);
    return ctx.r3.u32;
})

// Looks, in every fourth tick, whether a limp body touches the ground now, and notes it.
//   In:  r3 the object
// (name unconfirmed)
H3_REPLACE_INT(82388820, limp_body_note_ground, {
    constexpr uint32_t kIsAtRest = 9, kTouched = 5;      // bits at +172 and +1096
    constexpr uint32_t kNear = 0x8275DD10;               // 0.0328
    constexpr uint32_t kSolid = 14;                      // what to look for
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t place = frame.Address(16), found = frame.Address(32);
    if (Bit(Load32(data + 172), kIsAtRest) || Bit(Load16(data + 1096), kTouched) || Load32(data + 160) == kNone)
        return ctx.r3.u32;
    if ((Load32(TlsSlot(ctx, kGameTime) + 12) + object & 3) != 0)
        return ctx.r3.u32;  // not all bodies in the same tick
    // The main part of the body
    const uint32_t body = Body(data);
    const int32_t part = Byte(body + 12);
    if (part < 0 || part >= int32_t(Load32(body + 36)))
        return ctx.r3.u32;
    const double high = Real(kNear);
    Call(ctx, base, body_get_center, body, uint32_t(part), place);
    ctx.f1.f64 = Real(kNear);
    ctx.f2.f64 = high;
    Store32(frame.Address(4), found);
    Store8(frame.Address(15), 0);
    if (!True(Call(ctx, base, physics_find_free_place, 0u, 0u, kSolid, 1u, object, place, 0u, kNone)))
    {
        Store16(data + 1096, Load16(data + 1096) | 32);
        Store16(data + 1096, Load16(data + 1096) | 16);
    }
    return ctx.r3.u32;
})

// Chooses the animation of a dead unit: in the air, landing, or none any more because it became limp.
//   In:  r3 the unit; r4 the request {how to stand, +4 the animation, +8 and +9 two bytes, .., +28 how it goes over}; r5 {.., +40 speed}
//   Out: r3 = 1 if it goes on with something else now
// (name unconfirmed)
H3_REPLACE_INT(82388960, motor_dead_choose_animation, {
    enum { kOnSurface = 1, kFalls = 2, kFlies = 3, kLast = 6 };             // the ways to move, at +1218
    constexpr uint32_t kIsAtRest = 9, kIsShown = 29;                        // bits at +172 and +4
    constexpr uint32_t kBreaks = 1, kMayCrouch = 10, kCannotCrouch = 2;     // bits of the tag, and at +276
    constexpr uint32_t kBlendDead = 528;
    constexpr uint32_t kBlendSeconds = 0x8202AEE0;                          // 0.2667
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32, axes = ctx.r5.u32, data = Data(ctx, unit), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t animations = Animations(data), task = MotorTask(data), motor = data + uint32_t(Short(data + 1018));
    const auto IsShown = [&] { return Bit(Load32(Data(ctx, unit) + 4), kIsShown); };
    const auto IsInAir = [&] { return True(Call(ctx, base, motor_dead_is_airborne, unit)); };
    const auto IsOver = [&] { return True(Call(ctx, base, animation_state_needs_start, animations)); };
    Store32(request, kCurrent);
    Store32(request + 4, kLandingDead);
    Store8(request + 8, 0);
    Store8(request + 9, 0);

    // It is thrown into the air again
    if (IsInAir() && !Bit(Load32(data + 172), kIsAtRest) && IsShown())
    {
        Call(ctx, base, object_set_display_part, unit, 0u);
        ctx.f1.f64 = Real(kBlendSeconds);
        Call(ctx, base, object_update_node_functions, unit);
        Store32(request, kCurrent);
        Store32(request + 4, kAirborneDead);
        Store32(request + 28, kBlendDead);
        return 1;
    }
    // The animation of its death is over: it breaks, or lies still
    if (True(Call(ctx, base, animation_state_keyframes_enabled, animations)) && IsOver() && !IsShown()
        && Load32(animations + 144) != kAirborneDead)
    {
        if (Bit(Load32(tag + 248), kBreaks) && !True(Call(ctx, base, object_is_map_variant_placed, unit)))
        {
            Call(ctx, base, object_break_completely, unit, kNone, kNone, 0u, 0u);
            return 1;
        }
        Store16(motor, Load16(motor) | 4);
        Store16(animations + 128, Load16(animations + 128) | 1);
        Call(ctx, base, object_set_display_part, unit, 1u);
        return 1;
    }
    if (Load8(task + 24) != 0)
    {
        const bool isOver = IsOver();
        Store32(request, kCurrent);
        Store8(request + 8, 0);
        Store8(request + 9, 0);
        Store32(request + 4, isOver ? names::kPause : kLandingDead);
        return Load8(task + 24) == 1 ? 1 : 0;
    }

    uint32_t goesOn = 0;
    if (IsInAir() && True(Call(ctx, base, object_has_animation, animations, kCurrent, kCurrent, kCurrent, kAirborneDead)))
    {
        if (const uint32_t bits = Load16(animations + 128); (bits & 1) != 0)
            Store16(animations + 128, bits & 0xFFFE);
        // What it did before ends
        if (True(Call(ctx, base, unit_does_action, unit, 0u)))
            if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, actions::kDeathPing); slot != 0)
                Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
        goesOn = 1;
        Store32(request + 4, kAirborneDead);
    }
    else
    {
        if (Load32(animations + 144) == kAirborneDead)
        {
            // It lands: how it lies there depends on how it moved
            const uint32_t movement = data + 1224, way = Load8(data + 1218);
            StoreFloat(axes + 40, Real(kZero));
            if (way == kOnSurface)
                Call(ctx, base, flying_character_get_axes_upright, movement, data + 96, data + 108, axes);
            else if (way == kFalls)
                Call(ctx, base, flying_character_get_axes_banked, movement, data + 96, data + 108, axes);
            else if (way == kFlies)
                Call(ctx, base, flying_character_get_axes_on_surface, movement, data + 96, data + 108, axes);
            else if (way < kOnSurface || way > kLast)
                return std::nullopt;
        }
        Store32(request + 4, kLandingDead);
    }
    if (!Bit(Load32(data + 276), kCannotCrouch) && Bit(Load32(tag + 784), kMayCrouch))
    {
        const uint32_t now = Data(ctx, unit);
        if (Load8(now + 154) == 0 && Load8(now + 1170) != 0)
        {
            Store8(request + 8, 1);
            Store8(request + 9, 1);
            Store32(request, kCrouch);
            Store32(request + 4, kIdle);
            return 1;
        }
    }
    Store8(request + 9, 0);
    return goesOn;
})

// Chooses how a flying unit holds itself and which animation fits how it moves.
//   In:  r3 the unit; r4 the way that it moves; r5 a byte to pass on; r6 where to put how it stands; r7 the animation, "idle" at first;
//        r8 where to put that byte
// (name unconfirmed)
H3_REPLACE_INT(8238A860, flyer_choose_animation, {
    const uint32_t unit = ctx.r3.u32, way = ctx.r4.u32, passedOn = ctx.r5.u32, stand = ctx.r6.u32, animation = ctx.r7.u32;
    const uint32_t passedOnTo = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    // Some have a way of holding themselves for flying
    if (True(Call(ctx, base, object_animation_graph_has_mode, unit, kFlight)))
        Store32(stand, kFlight);
    // Somebody has chosen an animation already
    if (Load32(animation) != kIdle)
        return ctx.r3.u32;
    if (const uint32_t name = NameOfMovement(way); name != kNone)
        Store32(animation, name);
    if (way != 0)
        Store8(passedOnTo, passedOn);
    return ctx.r3.u32;
})

// Chooses how a unit that hangs on a wall holds itself, and which animation fits how it climbs.
//   In:  r3 the unit; r4 the way that it moves; r5 a byte to pass on; r6 where to put how it stands; r7 the animation, "idle" at first;
//        r8 where to put that byte
// (name unconfirmed)
H3_REPLACE_INT(8238B4E8, perched_unit_choose_animation, {
    constexpr uint32_t kStands[] = {493, 479, 480, 481, 188};  // "perch_wall_center", _left, _right, _ceiling and "climb"
    const uint32_t way = ctx.r4.u32, passedOn = ctx.r5.u32, stand = ctx.r6.u32, animation = ctx.r7.u32, passedOnTo = ctx.r8.u32;
    const uint32_t side = uint32_t(Byte(MotorTask(Data(ctx, ctx.r3.u32)) + 10));
    // On which side of its place it hangs decides how it holds itself
    if (side <= 4)
        Store32(stand, kStands[side]);
    // Somebody has chosen an animation already
    if (Load32(animation) != kIdle)
        return ctx.r3.u32;
    if (way == 1)
        Store32(animation, kIdle);
    else if (way == 10)
        Store32(animation, kClimbUp);
    else if (way == 11)
        Store32(animation, kClimbDown);
    if (way != 0)
        Store8(passedOnTo, passedOn);
    return ctx.r3.u32;
})

// How far along the line between two places of a bent part is the point that lies some way out from its middle?
//   In:  r3 the part {.., +156 from, .., +208 to, .., +237 1 if it is there}; r4 a matrix {.., +28 up, +40 where}; f1 how far up
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(8238D6B0, bent_part_get_fraction, {
    constexpr uint32_t kShortest = 0x82000AAC;  // 0.0002
    const uint32_t part = ctx.r3.u32, matrix = ctx.r4.u32, from = part + 156, to = part + 208;
    ppc::FlushModeOff flushModeOff(ctx);
    const double up = ctx.f1.f64;
    GuestFrame frame(ctx, base, 128);
    const uint32_t way = frame.Address(0);
    // It isn't there
    if (Load8(part + 237) == 0)
        return float(Real(kZero));
    const double fromX = Real(from), fromY = Real(from + 4), fromZ = Real(from + 8);
    StoreFloat(way, Single(Real(to) - fromX));
    StoreFloat(way + 4, Single(Real(to + 4) - fromY));
    StoreFloat(way + 8, Single(Real(to + 8) - fromZ));
    // The point
    const double x = Single(Real(matrix + 28) * up + Real(matrix + 40)), y = Single(Real(matrix + 32) * up + Real(matrix + 44));
    const double z = Single(Real(matrix + 36) * up + Real(matrix + 48));
    Call(ctx, base, vector3d_normalize, way);
    // How long the line is; never 0, because it is divided by that
    const double length = ctx.f1.f64 < Real(kShortest) ? Real(kShortest) : ctx.f1.f64;
    const double alongY = Single(Single(y - fromY) * Real(way + 4));
    const double along = Single(Single(x - fromX) * Real(way) + Single(Single(z - fromZ) * Real(way + 8) + alongY));
    return float(ClampToUnit(Single(along / length)));
})

// Counts for how many ticks a vehicle was in the air, touched the ground, and lay still.
//   In:  r3 the vehicle; r4 what its wheels and friction points touch, or 0
// (name unconfirmed)
H3_REPLACE_INT(82390358, vehicle_count_contact_ticks, {
    constexpr uint32_t kInAir = 1099, kOnGround = 1102, kStill = 1098;    // the counters, at most 255 each
    constexpr uint32_t kWheels = 276, kWheelBytes = 172, kPoints = 3028, kPointBytes = 236;
    constexpr uint32_t kAlmostStill = 0x8200217C;                         // 0.075
    enum { kHoversA = 4, kHoversB = 6, kNeverStill = 9 };                 // kinds of vehicles
    const uint32_t vehicle = ctx.r3.u32, contacts = ctx.r4.u32, data = Data(ctx, vehicle), tag = TagData(Load32(data));
    GuestFrame frame(ctx, base, 64);
    const uint32_t iterator = frame.Address(0);
    const auto Count = [&](uint32_t counter) {
        if (const uint32_t ticks = Load8(data + counter); ticks < 255)
            Store8(data + counter, ticks + 1);
    };
    // One tick more; each counter is set back to 0 below if that isn't true
    Count(kInAir);
    bool touches = true;
    // Without facts about its contacts it counts as on the ground
    if (contacts != 0)
    {
        const auto AnyTouches = [&](uint32_t countAt, uint32_t first, uint32_t bytes) {
            const int32_t count = int32_t(Load32(tag + countAt));
            for (int32_t i = 0; i < count; ++i)
                if (Load8(contacts + first + uint32_t(i) * bytes) != 0)
                    return true;
            return false;
        };
        if (AnyTouches(964, kWheels, kWheelBytes))
            Store8(data + kInAir, 0);
        const bool pointTouches = AnyTouches(976, kPoints, kPointBytes);
        // Or something else of it touches something {a byte, +4 whose, +8 and +10 where the search is}
        Store16(iterator + 8, 0);
        Store32(iterator + 4, vehicle);
        Store8(iterator, 0);
        Store16(iterator + 10, 0xFFFF);
        Call(ctx, base, object_contact_iterator_next, iterator);
        touches = True(Call(ctx, base, object_contact_iterator_is_valid, iterator)) || pointTouches;
    }
    // It is in the air
    if (!touches)
    {
        Store8(data + kOnGround, 0);
        Store8(data + kStill, 0);
        return ctx.r3.u32;
    }
    Count(kOnGround);
    Store8(data + kInAir, 0);
    const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    // Other kinds don't exist
    if (kind > kNeverStill)
        return std::nullopt;
    if (kind != kNeverStill && Real(data + 116) < Real(kind == kHoversA || kind == kHoversB ? kAlmostStill : kZero))
        Count(kStill);
    else
        Store8(data + kStill, 0);
    return ctx.r3.u32;
})

// Lets a biped that asked for a leap begin with its animation.
//   In:  r3 the biped; r4 where to put the request
//   Out: r3 = 1 if it begins one
// (name unconfirmed)
H3_REPLACE_INT(82393350, biped_request_leap, {
    constexpr uint32_t kLeaps = 808, kLeapBytes = 92;                  // in the tag
    constexpr uint32_t kIsAsked = 0, kSecondLeap = 2, kThirdLeap = 3;  // bits
    constexpr uint32_t kBlend = 784, kPriority = 80;
    const uint32_t request = ctx.r4.u32, data = Data(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 32);
    if (Load16(data + kLeapBusy) != 0 || !Bit(Load32(data + kLeapBits), kIsAsked))
        return 0;
    Store32(data + kLeapBits, Load32(data + kLeapBits) & ~1u);
    Store16(data + kLeapWhich, 0);
    const uint32_t bits = Load32(data + kLeapBits);
    if (Bit(bits, kThirdLeap))
        Store16(data + kLeapWhich, 2);
    else if (Bit(bits, kSecondLeap))
        Store16(data + kLeapWhich, 1);
    const uint32_t leap = Load32(TagData(Load32(data)) + kLeaps) + uint32_t(Short(data + kLeapWhich)) * kLeapBytes;
    if (leap == 0)
        return 0;
    Call(ctx, base, record36_initialize, request);
    Store32(request + 4, Load32(leap + 72));
    Store32(request + 28, kBlend);
    Store32(request + 32, kPriority);
    return 1;
})

// Lets the animation of walking or turning become stronger, or weaker when it is about to end or the biped does something else.
//   In:  r3 the biped
//   Out: r3 = 1 if it plays such an animation, and that isn't over
// (name unconfirmed)
H3_REPLACE_INT(82393740, biped_fade_walk_animation, {
    constexpr uint32_t kFirstTurn = 835, kLastTurn = 844;           // the names "turn_left_45" to "move_right_turn_right_45"
    constexpr uint32_t kGoesDown = 1, kGoesUp = 3;                  // what the weight does
    constexpr uint32_t kInSeconds = 784, kOutSeconds = 788;         // in the tag
    constexpr uint32_t kShortest = 0x8203AA78;                      // 0.001
    const uint32_t biped = ctx.r3.u32, data = Data(ctx, biped), animations = Animations(data), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t wanted = frame.Address(0), part = WalkingPart(animations, 5);
    const int32_t name = int32_t(Load32(animations + 144));
    const bool walks = name >= int32_t(kMoveFront) && name <= int32_t(kMoveRight);
    const bool turns = name >= int32_t(kFirstTurn) && name <= int32_t(kLastTurn);
    if ((!walks && !turns) || True(Call(ctx, base, animation_state_needs_start, animations)))
        return 0;
    const double least = Real(kAlmostNothing);
    const auto Fade = [&](uint32_t how, double seconds) {
        ctx.f1.f64 = seconds;
        Call(ctx, base, smooth_number_set_goal, part, how, 0u);
    };
    if (True(Call(ctx, base, unit_choose_walk_animations, biped, wanted)) && int32_t(Load32(wanted)) == name
        && !Bit(Load32(data + kLeapBits), 0))
    {
        // It is still the right one
        if (Load8(part + 9) != kGoesUp)
            Fade(kGoesUp, Larger(Real(tag + kInSeconds), least));
        return 1;
    }
    if (Load8(part + 9) == kGoesDown)
        return 1;
    // Only when it doesn't last much longer
    double left = Real(kZero);
    if (AnimationIsPlaying(animations))
    {
        Call(ctx, base, animation_channel_get_length_seconds, animations);
        left = ctx.f1.f64;
    }
    Call(ctx, base, animation_state_seconds_get, animations);
    const double seconds = Larger(Real(tag + kOutSeconds), least);
    left = Single(left - ctx.f1.f64);
    if (!(left > seconds))
        Fade(kGoesDown, Larger(left, Real(kShortest)));
    return 1;
})

// Ends the leap of a biped: it stands again.
//   In:  r3 the biped; r4 where to put the request for its animation
// (name unconfirmed)
H3_REPLACE_INT(82393968, biped_end_leap, {
    constexpr uint32_t kBlend = 784, kPriority = 31;
    const uint32_t biped = ctx.r3.u32, request = ctx.r4.u32, data = Data(ctx, biped);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    ctx.f1.f64 = Real(kOne);
    // The part of the animation for walking counts fully again
    Call(ctx, base, animation_cursor_set_fraction, WalkingPart(Animations(data), 6));
    Store32(data + kLeapBits, Load32(data + kLeapBits) & ~2u);
    Store16(data + kLeapBusy, 0);
    // It asks for "idle"
    Call(ctx, base, record36_initialize, request);
    Store32(request + 4, kIdle);
    Store32(request + 28, kBlend);
    Store32(request + 32, kPriority);
    Call(ctx, base, object_repair_damage, biped);
    return ctx.r3.u32;
})

// Chooses the gait for how fast something goes: none (-1), standing (0), or one of the tag's.
//   In:  r3 the state {.., +4 how fast it goes, +12 the gait now, .., +16 to +18 for how many ticks it is still, fast or slow};
//        r4 the gaits {.., +4 the highest speed, +8 how many, +12 where, 68 bytes each}; f1 how fast it wants to go; r6 1: it wants to
//        stand; r7 1: it may not end; r8 1: it may not change
//   Out: r3 = the gait
// (name unconfirmed)
H3_REPLACE_INT(82394D68, gait_choose, {
    constexpr uint32_t kSlowest = 0x8203AA78, kQuarter = 0x82033BC0;  // 0.001 and 0.25
    constexpr uint32_t kGaitBytes = 68;
    const uint32_t state = ctx.r3.u32, gaits = ctx.r4.u32, mayNotEnd = ctx.r7.u32, mayNotChange = ctx.r8.u32;
    const bool stops = True(ctx.r6.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), highest = Real(gaits + 4);
    const int32_t now = Byte(state + 12);
    int32_t gait = now;
    // Something that can't move at all keeps what it has
    if (highest < Real(kSlowest))
        return uint32_t(gait);
    const double wanted = stops ? zero : ctx.f1.f64, fast = Real(state + 4), part = ClampToUnit(Single(fast / highest));
    const auto Seconds = [&](uint32_t ticksAt) { return Single(Single(double(Load8(state + ticksAt))) * TickSeconds(ctx)); };
    if (wanted == zero)
    {
        // It ends when it is slow, or did this for more than a second
        if (fast < Single(highest * Real(kQuarter)))
            return kNone;
        return !True(mayNotEnd) && Seconds(16) > Real(kOne) ? kNone : uint32_t(gait);
    }
    if (True(mayNotChange))
        return uint32_t(gait);
    // Backwards there are no gaits
    if (wanted < zero)
        return stops ? uint32_t(gait) : 0;
    // It stood until now: begin with the slowest one
    if (now < 1)
        return stops ? uint32_t(gait) : 1;
    const int32_t count = int32_t(Load32(gaits + 8));
    if (now >= count)
        return kNone;
    // A faster one, or a slower one: {.., +48 after how many seconds and +52 above which speed, +60 and +64 the same for slower}
    const uint32_t limits = Load32(gaits + 12) + uint32_t(now) * kGaitBytes;
    // From 1 to the last one
    const auto Limited = [&](int32_t which) {
        const int32_t atLeast = which > 1 ? which : 1;
        return int32_t(int16_t(atLeast >= count - 1 ? count - 1 : atLeast));
    };
    if (Seconds(17) > Real(limits + 48) && !(wanted < part) && part > Real(limits + 52))
        gait = Limited(now + 1);
    if (Seconds(18) > Real(limits + 60) && part < Real(limits + 64))
        gait = int16_t(gait) <= 0 ? 1 : Limited(now - 1);
    return uint32_t(gait);
})

// Gets the console's keyboard page ready, on which a player writes a name or a text. There is only one such task: makes its record, or
// empties the one of the last time if that is finished. The caller then sets the texts and starts it.
//   In:  r5 the controller of who writes; r9 how many letters can be written, 256 at most for a new one
//   Out: r3 = the record, or 0
// (name unconfirmed)
H3_REPLACE_INT(8239EBC8, keyboard_task_begin, {
    constexpr uint32_t kFunctions = 0x820440E8;  // the table of its functions
    constexpr uint32_t kRecordBytes = 1684, kMostLetters = 256;
    const uint32_t controller = ctx.r5.u32, letters = ctx.r9.u32, record = Load32(kAsyncTaskHelper);
    GuestFrame frame(ctx, base, 64);
    // Three texts, all empty at first
    const auto EmptyTexts = [&](uint32_t to) {
        to = Call(ctx, base, keyboard_task_set_text, to, 0u);
        to = Call(ctx, base, keyboard_task_set_title, to, 0u);
        return Call(ctx, base, keyboard_task_set_description, to, 0u);
    };
    if (record == 0)
    {
        const uint32_t made = Call(ctx, base, shared_heap_allocate, kRecordBytes);
        if (made == 0)
        {
            Store32(kAsyncTaskHelper, 0);
            return 0;
        }
        // {functions, two halves: .. and state, +8 controller, +12, +16 four texts, .., +1680 how many letters}
        Store16(made + 4, 0);
        Store16(made + 6, 0);
        Store32(made + 8, controller);
        Store32(made + 12, 0);
        Store32(made, kFunctions);
        Call(ctx, base, memory_fill, made + 16, 0u, 512u);
        Call(ctx, base, memory_fill, made + 528, 0u, 512u);
        Call(ctx, base, memory_fill, made + 1040, 0u, 128u);
        Call(ctx, base, memory_fill, made + 1168, 0u, 512u);
        Store32(made + 1680, letters > kMostLetters ? kMostLetters : letters);
        Store16(made + 16, 0);
        const uint32_t ready = EmptyTexts(made);
        Store32(kAsyncTaskHelper, ready);
        return ready;
    }
    // Is the last one still at work? These are the three states for that
    if (const int32_t state = Short(record + 6); state >= 1 && state <= 3)
        return 0;
    CallMethod(ctx, base, record, 28);
    const uint32_t again = Load32(kAsyncTaskHelper);
    Store32(again + 8, controller);
    const uint32_t ready = EmptyTexts(again);
    Store32(ready + 1680, letters);
    Store32(ready + 12, 0);
    return ready;
})

// May a console with this address take part? The own one always may.
//   In:  r3 the address, 6 bytes
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823A0038, machine_is_known, {
    constexpr uint32_t kAddressBytes = 6;
    const uint32_t address = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Without a network game everybody may
    if (Load8(kSimulation) == 0)
        return 1;
    const uint32_t own = Load32(kSimulation + 20);
    if (Load32(own + 8) == 0)
        return 0;
    // Is it this console's own address?
    bool isSame = true;
    for (uint32_t i = 0; i < kAddressBytes && isSame; ++i)
        isSame = Load8(address + i) == Load8(own + 13 + i);
    if (isSame)
        return 1;
    // Another console must be known {.., +124 (byte) 1 = it may take part}
    const uint32_t found = Call(ctx, base, simulation_find_console, own, address);
    return found != 0 ? Load8(found + 124) : 0;
})

// Describes the session as it is now, for the lobby: each state of the sessions has a function for that.
//   In:  r3 where to put it (248 bytes; all 0 if there is nothing to say)
// (name unconfirmed)
H3_REPLACE_INT(823A2908, session_describe_state, {
    constexpr uint32_t kDescriptionBytes = 248;
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Which state is it?
    const uint32_t state = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + life_cycle::kState) : 0;
    Call(ctx, base, memory_fill, out, 0u, kDescriptionBytes);
    Store32(out, 0);
    // Without sessions there is nothing to say
    if (!True(Call(ctx, base, life_cycle_sessions_are_ready, kLifeCycle + 8)))
        return ctx.r3.u32;
    // Where the parts of the network game for each of these states are
    const auto At = [](int32_t offset) { return kLifeCycle + 65536 + uint32_t(offset); };
    // Only these states have something to say: 7 to 14 look for a match and prepare it, 17 is after it
    switch (state)
    {
    case 7:
        Call(ctx, base, matchmaking_describe_preparing, At(-25992), out);
        break;
    case 8:
        Call(ctx, base, matchmaking_describe_search, At(-25920), out);
        break;
    case 9:
        Call(ctx, base, matchmaking_describe_search, At(-25872), out);
        break;
    case 10:
        Call(ctx, base, matchmaking_describe_search, At(-7184), out);
        break;
    case 11:
        Call(ctx, base, matchmaking_describe_gathering, At(11752), out);
        break;
    case 12:
        Call(ctx, base, matchmaking_describe_found_match, At(12104), out);
        break;
    case 13:
        Call(ctx, base, matchmaking_describe_found_match, At(12048), out);
        break;
    case 14:
        Call(ctx, base, matchmaking_describe_ready_match, At(12552), out);
        break;
    case 17:
        Call(ctx, base, results_describe_state, At(12720), out);
        break;
    default:
        break;
    }
    return ctx.r3.u32;
})

// Makes the session new: ends the one that there is if this console leads it, and then opens another one.
//   In:  r3 who may join
//   Out: r3 = 1 if it is open now
// (name unconfirmed)
H3_REPLACE_INT(823A2D58, session_open, {
    constexpr uint32_t kState = 0x679F8, kEndsNow = 0x68310;  // in the session
    constexpr uint32_t kForAll = 2;
    const uint32_t whoMayJoin = ctx.r3.u32, session = Load32(kLifeCycle + 88);
    GuestFrame frame(ctx, base, 64);
    const uint32_t settings = frame.Address(0);
    if (True(Call(ctx, base, session_is_leaving, session)) && Load32(session + kState) != 0)
    {
        Store32(session + kEndsNow, 1);
        Call(ctx, base, session_close, session);
    }
    if (Load32(session + kState) != 0)
        return 0;
    // Two settings {which, +4 its value}
    Store32(settings, 0);
    Store32(settings + 8, 1);
    Store32(settings + 4, 22);
    Store32(settings + 12, 3);
    if (!True(Call(ctx, base, session_create, session, whoMayJoin == kForAll ? 3u : 1u, whoMayJoin, 0u, 0u, settings)))
        return 0;
    Call(ctx, base, session_update_own_players, session);
    return 1;
})
