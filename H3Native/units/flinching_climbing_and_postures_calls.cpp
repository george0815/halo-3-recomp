// What characters do with their bodies in some of their ways to move: flinching when they are hit, dropping weapons, jumping, landing,
// climbing along walls, and choosing how they hold themselves.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820D84B0, unit_drop_weapon);
H3_GAME_FUNCTION(820D8608, vector3d_signed_angle);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820DBAD8, animation_state_record_clear_stopped);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820E6440, biped_update_walk_side);
H3_GAME_FUNCTION(820E6C18, biped_plan_and_move);
H3_GAME_FUNCTION(820E8418, object_has_mode_animation);
H3_GAME_FUNCTION(820E8BF0, object_animation_graph_has_mode);
H3_GAME_FUNCTION(820E8C70, biped_move);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820E8FE8, object_aim_animations_update);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820EE150, unit_draw_wanted_weapon);
H3_GAME_FUNCTION(820EFCB8, weapon_is_support_or_must_be_readied);
H3_GAME_FUNCTION(82102AC0, animation_state_seconds_get);
H3_GAME_FUNCTION(8210B210, biped_update_on_ground);
H3_GAME_FUNCTION(8228EB20, animation_get_marker);
H3_GAME_FUNCTION(822FB898, animation_channel_get_primary_keyframe_time);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(82324F70, unit_get_parent_seat_definition);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8234B1B8, weapon_take_ammunition_from_weapon);
H3_GAME_FUNCTION(82352E30, unit_cry_if_silent);
H3_GAME_FUNCTION(82354FD8, object_animation_get_times);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(823561F8, unit_begin_moving_animation);
H3_GAME_FUNCTION(82356738, unit_begin_body_movement);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(8237E8B0, unit_put_weapon_down);
H3_GAME_FUNCTION(82385110, biped_fall_update);
H3_GAME_FUNCTION(82385230, biped_begin_landing);
H3_GAME_FUNCTION(82385420, object_hold_timer_elapsed);
H3_GAME_FUNCTION(823895A0, unit_update_muscles);
H3_GAME_FUNCTION(82389770, unit_begin_after_physics);
H3_GAME_FUNCTION(8238C1F8, biped_update_climbing_turn);
H3_GAME_FUNCTION(8238C5D0, biped_choose_climbing_animation);
H3_GAME_FUNCTION(823AC280, network_ask_weapon_drop);
H3_GAME_FUNCTION(82528780, actor_remember_obstacle_longer);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kBodySize = 144;
    constexpr uint32_t kThirtieth = 0x8202AED4;                // the length of a picture of an animation: 1/30 s
    constexpr uint32_t kProtectedName = 140, kCrouchName = 141, kClimbName = 188;    // names of ways to stand
    constexpr uint32_t kDying = 4;                             // a way of moving (+1218): the character is dead

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }
    uint32_t Definition(uint32_t object) { return TagData(Load32(object)); }
    // Where the numbers begin that belong to what the character does now {+0 which state, ..}
    uint32_t StateNumbers(uint32_t data) { return data + uint32_t(Short(data + 358)); }

    // One of the weapons that a unit carries, or none
    uint32_t Weapon(uint32_t data, int32_t slot) { return slot == -1 ? kNone : Load32(data + uint32_t(152 + slot) * 4); }

    // A request to a unit's current state: {+0 1, +1 0, +4 task, +8 action, ..}
    void BeginRequest(uint32_t request, uint32_t task, uint32_t action)
    {
        Store8(request, 1);
        Store8(request + 1, 0);
        Store32(request + 4, task);
        Store32(request + 8, action);
    }
    uint32_t Ask(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t request)
    {
        return Call(ctx, base, motor_submit_task, unit, request) != 0 ? 1 : 0;
    }

    // Is a motor slot in use for a "ping"?
    bool IsFlinching(uint32_t slot)
    {
        return Load32(slot) != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0 && Load32(slot) == motor_tasks::kPing;
    }

    // Is a character moved by the physics, and not carried by something that has a body itself?
    bool MovesByItself(PPCContext& ctx, uint32_t data)
    {
        if (Load32(data + 160) == kNone)
            return false;
        uint32_t parent = Load32(data + 16);
        while (parent != kNone)
        {
            const uint32_t carrier = Data(ctx, parent);
            if (!Bit(Load32(carrier + 4), 26))
                return false;
            parent = Load32(carrier + 16);
        }
        return true;
    }
}

// A character was hit: works out how it flinches, by how hard the hit was and where it came from, and begins that ("ping").
//   In:  r3 the character, r4 the hit {.., +4 how hard (a byte: 1 soft, 2 usual, 3 and more hard, 6 and 7 dead), +5 which part of the body,
//        +8 which way it pushes, +20 whether that is known}
//   Out: r3 = not 0 if it flinches
// (name unconfirmed)
H3_REPLACE_INT(8237AF48, unit_flinch, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kFront = 0, kLeft = 1, kRight = 2, kBack = 3 };  // where the hit came from (front and back are unconfirmed)
    constexpr uint32_t kQuarterTurn = 0x82029244, kMuchTurn = 0x82058AE8;  // 0.785 and 2.16
    constexpr uint32_t kHeardFlinch = 0x8273E70C, kLeastPart = 0x82033BC0, kMostPart = 0x82022B14;  // .., 0.25, ..
    constexpr uint32_t kActorSize = 2700;
    const uint32_t unit = ctx.r3.u32, hit = ctx.r4.u32;
    uint32_t strength = Load8(hit + 4), region = Load8(hit + 5);
    const uint32_t data = Data(ctx, unit), definition = Definition(data), state = data + uint32_t(Short(data + 336));
    GuestFrame frame(ctx, base, 320);
    const uint32_t push = frame.Address(0), way = frame.Address(16), marker = frame.Address(32), request = frame.Address(96);

    // The angle between where it looks and where the hit pushes it
    double angle = 0.0;
    bool sendsWay = false;
    if (Load8(hit + 20) != 0)
    {
        Copy(push, hit + 8, 12);
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, push);
        if (ctx.f1.f64 > 0.0)
        {
            Call(ctx, base, vector3d_signed_angle, push, data + 96, data + 108);
            angle = ctx.f1.f64;
            const bool canTurn = !Bit(Load32(definition + 248), 9) && Load8(data + 154) == 0 && Load32(data + 16) == kNone;
            if (canTurn && int8_t(strength) >= 2 && Load8(data + 1218) != kDying)
            {
                sendsWay = true;
                Copy(way, push, 12);
            }
        }
    }
    uint32_t from = kRight;
    if (std::fabs(angle) < Real(kQuarterTurn))
        from = kBack;
    else if (std::fabs(angle) > Real(kMuchTurn))
        from = kFront;
    else if (angle > 0.0)
        from = kLeft;
    // One case has its own rule in multiplayer: this part of the body, and this kind of death
    constexpr uint32_t kMultiplayer = 2;
    if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer && int8_t(region) == 2 && int8_t(strength) == 7)
        from = kLeft;
    if (int8_t(region) == -1)
        region = 0;

    uint32_t may = 1;
    if (int8_t(strength) == 2)
    {
        // It doesn't flinch again before the last time is over far enough
        if (IsFlinching(data + uint32_t(Short(data + 354))))
        {
            double least = Real(definition + 384);
            if (const uint32_t actor = Load32(data + 364); actor != kNone)
            {
                const uint32_t character = Load32(TlsElement(ctx, kActors, actor, kActorSize) + 92);
                const uint32_t numbers = Call(ctx, base, character_get_vitality_properties, character);
                if (Real(numbers + 44) > 0.0)
                    least = Real(numbers + 44);
            }
            Call(ctx, base, animation_state_seconds_get, state);
            may = !(ctx.f1.f64 < least) ? 1 : 0;
        }
        if (may != 0)
        {
            // Is there an animation for it? If not, a soft one
            const bool free = True(Call(ctx, base, motor_action_may_begin, unit, actions::kHardPing, 15u)) &&
                Call(ctx, base, unit_get_parent_seat_definition, unit) == 0 && !True(Call(ctx, base, unit_state_ask_at_28, unit));
            if (!free)
                may = 0;
            else if (const uint32_t animation = Load32(kHeardFlinch); animation != kNone)
            {
                Call(ctx, base, animation_state_record_initialize, marker);
                uint32_t mode = names::kCurrent;
                namespace motor_states = h3::native::motor_states;
                // One that stays behind cover flinches as in a fight
                if (const uint32_t now = Load32(StateNumbers(Data(ctx, unit))); now == motor_states::kExternal || now == motor_states::kBunker)
                {
                    mode = names::kCombat;
                    if (True(Call(ctx, base, object_animation_graph_has_mode, unit, names::kArmored)) && Real(data + 252) > 0.0)
                        mode = names::kArmored;
                }
                may = Call(ctx, base, animation_get_marker, state, marker, mode, animation, from, uint32_t(int32_t(int8_t(region))), 0u,
                    0u);
                Call(ctx, base, animation_state_record_clear_stopped, marker);
            }
            if (!True(may))
            {
                strength = 1;
                may = 1;
            }
        }
    }
    if (True(may) && int8_t(strength) == 1)
    {
        // Soft: only if no other soft one has just begun
        may = Call(ctx, base, motor_action_may_begin, unit, actions::kSoftPing, 2u);
        if (True(may) && IsFlinching(Data(ctx, unit) + uint32_t(Short(Data(ctx, unit) + 354)) + 28))
        {
            const uint32_t channel = Call(ctx, base, object_get_animation_channel, unit, 1u);
            const bool plays = Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000;
            may = plays && !(Single(Real(channel + 24) * Real(kThirtieth)) < Real(definition + 376)) ? 1 : 0;
        }
    }
    if (True(may) && int8_t(strength) > 0 && int8_t(strength) <= 7)
    {
        const uint32_t action = strength == 1 ? actions::kSoftPing : strength == 2 ? actions::kHardPing : actions::kDeathPing;
        BeginRequest(request, motor_tasks::kPing, action);
        Store8(request + 12, strength);
        Store8(request + 13, region);
        Store16(request + 14, from);
        Store8(request + 16, sendsWay ? 1u : 0u);
        if (sendsWay)
            Copy(request + 20, way, 12);
        may = Ask(ctx, base, unit, request);
    }
    if (True(may) && int8_t(strength) >= 3)
    {
        // A dead one can hold its weapon a while longer, and shoots without wanting to
        const uint32_t now = Data(ctx, unit);
        const uint32_t right = Weapon(now, Byte(now + 602)), left = Weapon(now, Byte(now + 603));
        const auto MustBeReadied = [&](uint32_t weapon) { return weapon != kNone
            && True(Call(ctx, base, weapon_is_support_or_must_be_readied, weapon)); };
        if (int8_t(strength) == 6 || MustBeReadied(right) || MustBeReadied(left))
        {
            Store8(data + 576, 0);
            return may;
        }
        Call(ctx, base, animation_channel_get_primary_keyframe_time, now + uint32_t(Short(now + 336)));
        double seconds = ctx.f1.f64;
        if (seconds < 0.0)
        {
            // Some time between a quarter and most of the animation
            const uint32_t lengthAt = push;
            Call(ctx, base, object_animation_get_times, unit, lengthAt);
            const double length = Real(lengthAt), least = Single(length * Real(kLeastPart));
            const double more = Single(length * Real(kMostPart) - least);
            const double random = Single(double(NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16) * Real(kRandomToUnit));
            seconds = Single(more * random + least);
        }
        const double rate = double(Short(TlsSlot(ctx, kGameTime) + 4));
        const int32_t ticks = int8_t(ppc::Fctiwz(Single(rate * seconds + Real(kHalf))));
        Store8(data + 576, uint32_t(ticks > 1 ? ticks : 1));
    }
    return may;
})

// The action "leap" begins: asks the character's present state whether it can leap to that place.
//   In:  r3 character; r4 the request {.., +4 where to, +16 which way}
//   Out: r3 = 1 if it does
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(8237D968, action_leap_begin, {
    const uint32_t unit = ctx.r3.u32, leap = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t request = frame.Address(0);
    BeginRequest(request, motor_tasks::kBipedLeap, actions::kLeap);
    Copy(request + 16, leap + 4, 24);
    return Ask(ctx, base, unit, request);
})

// Asks a character's current state to move with its weapon: when it shoots, takes the next round, is charged or too hot.
//   In:  r3 character, r4 {+0 the action, one of the 18 from the first weapon's recoil to the end of the second one's heat}
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(8237EE20, unit_ask_for_weapon_movement, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFifteenth = 0x8203AA44;  // 1/15 s to go over into the animation
    constexpr uint32_t kSecondWeapon = 3;        // the channel in which the left hand is moved; the right one has 0
    // Names: fire_1, fire_2, chamber_1, chamber_2, charged_1, charged_2, the same with _left, then overheating, overheated, o_h_exit
    // and those
    static const uint32_t kNames[18] = { 6, 7, 4, 5, 8, 9, 472, 473, 470, 471, 474, 475, 113, 106, 117, 665, 666, 667 };
    const uint32_t unit = ctx.r3.u32, action = Load32(ctx.r4.u32), which = action - actions::kPrimaryWeaponPrimaryRecoil;
    const bool isSecond = action >= actions::kSecondaryWeaponOverheatEnter ||
        (action >= actions::kSecondaryWeaponPrimaryRecoil && action <= actions::kSecondaryWeaponSecondaryCharged);
    // Shooting begins at once
    const bool atOnce = which < 2 || action == actions::kSecondaryWeaponPrimaryRecoil || action == actions::kSecondaryWeaponSecondaryRecoil;
    GuestFrame frame(ctx, base, 80);
    const uint32_t request = frame.Address(0);
    BeginRequest(request, motor_tasks::kWeaponAnimation, action);
    Store32(request + 12, which < 18 ? kNames[which] : 0);
    Store32(request + 16, isSecond ? kSecondWeapon : 0u);
    StoreFloat(request + 20, atOnce ? 0.0 : Real(kFifteenth));
    return Ask(ctx, base, unit, request);
})

// A character drops one of its weapons. If it held two of the same kind, the one that stays gets what the other one had.
//   In:  r3 character, r4 {+0 the action: drop the first or the second weapon, +4 (byte) 0: take another one instead, +5 (byte) 1: no
//        sound}
//   Out: r3 = 1, or 0 if there was no such weapon
// (name unconfirmed)
H3_REPLACE_INT(82381990, unit_do_weapon_drop, {
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    const uint32_t isFirst = Load32(wish) == actions::kPrimaryWeaponDrop ? 1 : 0, hand = isFirst ^ 1;  // 0 the right hand, 1 the left one
    const uint32_t data = Data(ctx, unit);
    GuestFrame frame(ctx, base, 64);
    const int32_t slot = Byte(data + 602 + hand);
    const uint32_t weapon = Weapon(data, slot);
    // No weapon in that hand
    if (weapon == kNone)
        return 0;
    // How it falls, and whether another weapon is taken
    uint32_t how = 3;
    uint32_t takesNext = 0;
    if (isFirst != 0)
    {
        const bool hasTwo = Load8(data + 602) != 0xFF && Load8(data + 603) != 0xFF;
        takesNext = Load8(wish + 4) == 0 ? 1 : 0;
        how = hasTwo ? 2 : 0;
    }
    // The one in the other hand is of the same kind: it gets the ammunition
    if (const uint32_t other = Weapon(data, Byte(data + 602 + isFirst)); other != kNone)
        if (Load32(Data(ctx, weapon)) == Load32(Data(ctx, other)))
            Call(ctx, base, weapon_take_ammunition_from_weapon, other, weapon);
    // Tell the other consoles, let it fall, and take the next one
    if (Load8(wish + 5) == 0)
        Call(ctx, base, network_ask_weapon_drop, unit, hand);
    Call(ctx, base, unit_put_weapon_down, unit, isFirst);
    Call(ctx, base, unit_drop_weapon, unit, uint32_t(slot), how, takesNext);
    Call(ctx, base, unit_draw_wanted_weapon, unit, names::kCurrent, 0u, 0u, isFirst);
    Call(ctx, base, unit_stop_zoom, unit, 0u);
    return 1;
})

// The task "land" begins: a character comes down on the ground, as fast as the request says.
//   In:  r3 character; r4 the request {.., +40 how fast}
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(82382378, motor_task_biped_ground_land_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    ctx.f1.f64 = Real(wish + 40);
    Call(ctx, base, biped_begin_landing, unit);
    return 1;
})

// The task "transient posture" begins: a character changes how it holds itself for a short time, with an animation for its whole body.
//   In:  r3 character; r4 the request {.., +1 (byte) don't ask if it may, .., +8 action, +12 how it moves, +16 put it at a new place too,
//        +20 that place, +32 its new front}
//   Out: r3 = 2 if it began, 1 if only the usual animation could begin, or 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(82382968, motor_task_biped_ground_transient_posture_begin, {
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t onlyUsualAt = frame.Address(32);
    // The values after the eighth have no register: they go on the stack
    Store16(frame.Address(6), 1);
    Store8(frame.Address(15), Load8(wish + 1));
    Store32(frame.Address(20), onlyUsualAt);
    Store8(onlyUsualAt, 0);
    // 2: the wanted animation plays
    if (Call(ctx, base, unit_begin_body_movement, unit, motor_tasks::kBipedGroundTransientPosture, Load32(wish + 8), Load32(wish + 16),
            Load32(wish + 12), 1u, wish + 20, wish + 32) != 0)
        return 2;
    return Load8(onlyUsualAt) != 0 ? 1 : 0;
})

// Each tick of pulling itself up onto something (the task "hoist"): is it still on the ground, and isn't it pushed away from there? If it
// is, the task ends, and an AI character remembers that place as an obstacle for a while.
//   In:  r3 character
//   Out: r3 = 1 to go on, or 0 if the task is over
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(82382C20, motor_task_biped_ground_hoist_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kLittle = 0x82058714, kNoPlace = 0xFFFF;  // 0.01
    constexpr uint32_t kEverything = kNone, kGesture = h3::native::cries::kBump, kHow = 11;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = StateNumbers(data);
    GuestFrame frame(ctx, base, 32);
    if (Load32(state) != 0)
        return 0;
    if ((Load16(state + 8) & 1) == 0)
        return 1;
    // How strong it is pushed; from above doesn't count
    const double x = Real(state + 40), y = Real(state + 44), z = Real(state + 48) < 0.0 ? 0.0 : Real(state + 48);
    if (!(Single(z * z + Single(x * x + Single(y * y))) > Real(kLittle)))
        return 1;
    const uint32_t place = data + uint32_t(Short(data + 362)) + 92;
    if (Load32(place) == kNoPlace || Load32(data + 364) == kNone)
        return 0;
    Call(ctx, base, actor_remember_obstacle_longer, Load32(data + 364), place);
    Call(ctx, base, unit_cry_if_silent, unit, kGesture, kEverything, kHow, 0u);
    return 0;
})

// Gives how a character holds itself while it is on the ground: crouched, or in one of the few other ways for which it has animations.
//   In:  r3 character
//   Out: r3 = the name of that way ("combat" is the usual one)
// (name unconfirmed)
H3_REPLACE_INT(82383B50, biped_get_stance, {
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), wanted = Load32(data + 396);
    GuestFrame frame(ctx, base, 64);
    const uint32_t state = data + uint32_t(Short(data + 336)), weaponClass = Load32(state + 136), weaponName = Load32(state + 140);
    const auto Has = [&](uint32_t stance) { return True(Call(ctx, base, object_has_mode_animation, unit, stance, weaponClass,
        weaponName)); };
    switch (wanted)
    {
    case names::kPatrol: case names::kCombat: case names::kArmored: case kProtectedName:
        // In these it can crouch
        if (Bit(Load32(data + 372), 22))
        {
            if (Has(kCrouchName))
                return kCrouchName;
            if (Load32(data + 396) == names::kCombat)
                return names::kCombat;
        }
        break;
    case names::kBerserk: case names::kFlaming: case names::kAsleep: case names::kFlee: case names::kStunned:
        break;
    default:
        return names::kCombat;
    }
    // Its own way of standing, if there are animations for it
    const uint32_t stance = Load32(data + 396);
    if (stance == names::kCombat || Has(stance))
        return stance;
    return names::kCombat;
})

// One tick of a character on the ground: moves it, and finds out whether it is still there.
//   In:  r3 character
//   Out: r3 = 1 (the state "in the air") if it falls or has had nothing below it for long enough, or -1 to go on
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(82385508, motor_ground_choose_next, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kShort = 0x8202908C, kOnGround = 1;  // 0.16 s
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    const double seconds = Single(double(Byte(StateNumbers(data) + 30)) * Real(TlsSlot(ctx, kGameTime) + 8));
    GuestFrame frame(ctx, base, 48);
    const uint32_t touches = frame.Address(0);
    const uint32_t hasJustBegun = seconds < Real(kShort) ? 1 : 0;
    // In the first moments touching the ground doesn't count: the character has only just left it
    const bool lands = True(Call(ctx, base, biped_update_on_ground, unit, 0u, hasJustBegun, 0u, 0u, touches));
    // It has landed: the animation for that depends on how fast it fell
    if (lands && Load8(data + 1218) == kOnGround && Bit(Load32(touches + 4), 1))
    {
        ctx.f1.f64 = Real(data + 1336);
        Call(ctx, base, biped_begin_landing, unit);
    }
    const bool isOver = True(Call(ctx, base, biped_fall_update, unit)) || True(Call(ctx, base, object_hold_timer_elapsed, unit));
    return isOver ? 1 : kNone;
})

// The task "relaxation pose rebuild" begins: after the physics have moved a dead character, its muscles pull it into a pose.
//   In:  r3 character
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(823893B8, motor_task_biped_relaxation_pose_rebuild_begin, {
    constexpr uint32_t kHasJoints = 8;  // a bit of a body: it has several parts
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    const int32_t muscles = Byte(StateNumbers(data) + 14);
    GuestFrame frame(ctx, base, 16);
    if (muscles != -1 && Load32(data + 160) != kNone)
    {
        const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + uint32_t(Load16(data + 162)) * kBodySize;
        if (Bit(Load32(body + 4), kHasJoints))
        {
            Call(ctx, base, unit_begin_after_physics, unit, uint32_t(muscles));
            Call(ctx, base, unit_update_muscles, unit);
        }
    }
    return 1;
})

// One tick of a character that flies: only moves it, because nothing but an order ends this state.
//   In:  r3 character
//   Out: r3 = -1, to go on in this state
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(8238AC08, motor_flying_choose_next, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, biped_update_on_ground, unit, 1u, 0u, 0u, 0u, frame.Address(0));
    return kNone;
})

// One tick of a character behind cover: moves it, and lets it come out when it was asked for that.
//   In:  r3 character
//   Out: r3 = 0 (the state "on the ground") if it came out, or -1 to go on
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(8238C038, motor_bunker_choose_next, {
    constexpr uint32_t kAllChannels = 15, kTakesOff = 12, kStillInCover = 6;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = StateNumbers(data);
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, biped_update_on_ground, unit, 0u, 0u, 0u, 0u, frame.Address(0));
    // Not time yet
    if (Load8(state + 8) == 0)
        return kNone;
    Call(ctx, base, motor_stop_slots, unit, kAllChannels, 0u);
    // Stop what the arms and the head do, and jump
    if (Load8(data + 1218) == kDying)
        Call(ctx, base, unit_begin_moving_animation, unit, names::kCombat, names::kCurrent, names::kCurrent, kTakesOff);
    return Load32(StateNumbers(Data(ctx, unit))) == kStillInCover ? 0 : kNone;
})

// Chooses the animation for a character that climbs along a wall, by the way it moves.
//   In:  r3 character, r4 which way (0: it doesn't move), r5 (byte) begin it at once, r6 where the animation's name is, which is changed if
//        it is the usual one, r7 where to put r5
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8238C5D0, biped_choose_climbing_animation, {
    static const uint32_t kNames[11] = { 12, 24, 23, 21, 22, 66, 65, 63, 64, 29, 30 };  // the animations' names for the ways 1 to 11
    const uint32_t unit = ctx.r3.u32, way = ctx.r4.u32, atOnce = ctx.r5.u32, nameAt = ctx.r6.u32, atOnceAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(nameAt) != names::kIdle)
        return unit;
    if (way - 1 <= 10)
        Store32(nameAt, kNames[way - 1]);
    if (way != 0)
        Store8(atOnceAt, atOnce);
    if (Load32(nameAt) != names::kIdle || Load8(atOnceAt) != 0)
        return unit;
    // It still stands: a turn that has begun goes on
    const uint32_t channel = Call(ctx, base, object_get_animation_channel, unit, 0u);
    if (!Bit(Load8(channel + 50), 1))
        if (const uint32_t now = Load32(channel + 4); now == names::kTurnLeft || now == names::kTurnRight)
            Store32(nameAt, now);
    return channel;
})

// One tick of a character that climbs along a wall or a ceiling: finds out which way it goes, moves it, and plays the animation for it.
//   In:  r3 character
//   Out: r3 = not 0 if it moved or its animation changed
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(8238C6F8, motor_climb_move, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 608);
    const uint32_t offset = frame.Address(0), does = frame.Address(16), result = frame.Address(64), wish = frame.Address(176);
    Call(ctx, base, record36_initialize, does);
    const uint32_t data = Data(ctx, unit), state = StateNumbers(data);
    uint32_t moved = 0;
    if (MovesByItself(ctx, data))
    {
        // How the feet are set depends on the animation that plays now
        uint32_t feet = 2;
        switch (Load32(data + uint32_t(Short(data + 336)) + 144))
        {
        case names::kIdle: case names::kTurnLeft: case names::kTurnRight:
            feet = 0;
            break;
        case names::kMoveFront: case names::kMoveBack: case names::kMoveLeft: case names::kMoveRight:
        case names::kAirborne: case names::kAirborneDead: case names::kAirborneArc:
            feet = 1;
            break;
        default:
            break;
        }
        Store8(state + 12, feet);
        // How many ticks it has been turning around a corner, 127 at most
        if ((Load16(data + 1216) & 2) == 0)
            Store8(state + 13, 0);
        else if (const int32_t ticks = Byte(state + 13); ticks < 127)
            Store8(state + 13, uint32_t(ticks + 1));
        // Which way does it go? Then move it, if there is wall in that direction
        Store16(wish + 80, 0xFFFF);
        Store16(wish + 82, 0xFFFF);
        Call(ctx, base, biped_update_walk_side, unit, 1u, state + 10, state + 16, state + 28);
        moved = Call(ctx, base, biped_update_climbing_turn, unit, does);
        ctx.f1.f64 = 0.0;
        if (True(Call(ctx, base, biped_plan_and_move, unit, wish, result, 0u, 0u, 0u, 0u, 1u)))
        {
            Call(ctx, base, biped_choose_climbing_animation, unit, Load32(result + 4), Load8(result + 8), does + 4, does + 8);
            Store32(does, Bit(Load32(Data(ctx, unit) + 372), 22) ? kCrouchName : kClimbName);
            Call(ctx, base, biped_move, unit, wish, result, does + 9);
            moved = 1;
        }
    }
    // Play the animation that was chosen
    // Two sets of numbers and an offset for the animation, all empty
    Call(ctx, base, record44_reset, result + 16);
    Call(ctx, base, record44_reset, result + 60);
    Store16(result + 104, 0);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(offset + i * 4, 0);
    Call(ctx, base, object_write_down_animation, unit, does, offset, result);
    const uint32_t slot = Call(ctx, base, unit_begin_task, unit, 0u, kNone, result, 1u, Load8(does + 8));
    Call(ctx, base, object_aim_animations_update, unit);
    return slot != 0 ? moved | 1 : moved;
})
