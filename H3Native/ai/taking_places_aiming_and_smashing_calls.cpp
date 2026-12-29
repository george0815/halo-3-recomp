// AI characters go to where the action is, aim with weapons that need time, and hit obstacles out of their way.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C0898, weapon_plan_shot);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(823550D8, unit_get_animation_movement);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);  // speech_slot_release
H3_GAME_FUNCTION(82510E20, scenario_path_get_direction);
H3_GAME_FUNCTION(82567F30, actor_remember_obstacle);
H3_GAME_FUNCTION(8256FEA8, actor_test_firing_line);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;

    using namespace h3::native::cseries::vectors;

    constexpr uint32_t kActorSize = 2700;
}

// Sends an AI character to a place from which it can fight, near where its squad's task is, before anybody has decided that it fights.
//   In:  r3 the character {.., +48 its squad or -1, .., +60 (bool) allowed, .., +822 and +916 (bools) not now}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "engage_sync")
H3_REPLACE_INT(820BF7E0, behavior_engage_sync_decide, {
    constexpr uint32_t kSquadSize = 176, kNoPlace = 0x8272D274;
    constexpr uint32_t kWishSize = 5924, kPurpose = 4;
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, kActors, actor, kActorSize);
    // Not now, or it may not go anywhere
    if (Load8(data + 822) != 0 || Load8(data + 60) == 0 || Load8(data + 916) != 0)
        return 1;
    GuestFrame frame(ctx, base, 6144);
    const uint32_t hadToDoWithout = frame.Address(0), previous = frame.Address(4), memoryAt = frame.Address(8), direction = frame.Address(16);
    const uint32_t aim = frame.Address(32), wish = frame.Address(176);
    const uint32_t memory = Call(ctx, base, shared_buffer_take);
    Store8(hadToDoWithout, 0);
    Store32(memoryAt, memory);
    Store32(previous, kNone);

    // What it wants from the place
    Call(ctx, base, memory_fill, wish, 0u, kWishSize);
    Store8(wish + 21, 1);
    Store16(wish, kPurpose);
    Store8(wish + 2269, 1);
    if (const uint32_t squad = Load32(data + 48); squad != kNone)
    {
        const uint32_t squadData = TlsElement(ctx, tls::kSquads, squad, kSquadSize);
        if (True(Call(ctx, base, objective_task_reference_valid, squadData))
            && True(Call(ctx, base, scenario_path_get_direction, uint32_t(Load16(squadData + 96)), uint32_t(Load16(squadData + 98)),
                direction)))
        {
            // On the side to which the task's area looks
            Store8(wish + 1984, 1);
            Store8(wish + 1986, 1);
            Copy(wish + 1988, direction, 12);
        }
    }
    const uint32_t place = Call(ctx, base, actor_choose_position, actor, wish, aim, previous, memory, hadToDoWithout);
    // Go there, if there is one
    if (place != Load32(kNoPlace))
        Call(ctx, base, actor_set_firing_position, actor, place, aim, Load32(previous), Load8(hadToDoWithout) != 0 ? memory : 0, 1u);
    Call(ctx, base, shared_buffer_release, memoryAt);
    return 1;
})

// Works out where an AI character has to aim with a weapon so that the shot hits. For a weapon that can be charged, how far away the target
// is decides how long it is charged.
//   In:  r3: the character
//        r4 the weapon
//        r5 barrel: which of the weapon's barrels (2 bytes)
//        r6 start: where the shot begins
//        r7 the target
//        r8 isHighArc: , r9 ninth and three values on the stack: handed on
//   Out: r3 = 0 if the character can't use the weapon, or what the last function gives
// (name unconfirmed)
H3_REPLACE_INT(820C05E8, actor_aim_weapon, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBarrelSize = 308;
    const uint32_t weapon = ctx.r4.u32, barrel = ctx.r5.u32, start = ctx.r6.u32, target = ctx.r7.u32, isHighArc = ctx.r8.u32, directionAt = ctx.r9.u32;
    const uint32_t data = TlsElement(ctx, kActors, ctx.r3.u32, kActorSize);
    const uint32_t more[] = {Load32(ctx.r1.u32 + 84), Load32(ctx.r1.u32 + 92), Load32(ctx.r1.u32 + 100)};
    GuestFrame frame(ctx, base, 128);
    const uint32_t kind = Load32(Data(ctx, weapon));
    // how this kind of character uses this kind of weapon
    const uint32_t use = Call(ctx, base, character_get_weapon_properties, Load32(data + 92), kind);
    if (use == 0)
        return 0;
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t chargeAt = frame.Address(32), ownPlace = frame.Address(40);
    Store32(chargeAt, Load32(kZero));
    const uint32_t kindData = TagData(kind);
    const int32_t which = int16_t(barrel);
    // The weapon has no such barrel
    if (which < 0 || which >= int32_t(Load32(kindData + 1116)))
        return 0;

    // Between the nearest and the furthest distance (+64, +68) the charge goes from one value (+72) to the other (+76)
    const auto CanCharge = [&] {
        const uint32_t projectile = Load32(Load32(kindData + 1120) + uint32_t(which) * kBarrelSize + 164);
        if (projectile == kNone)
            return false;
        const uint32_t shot = TagData(projectile);
        return (Load32(shot + 248) >> 1 & 1) != 0 && Real(shot + 548) > zero && Real(use + 64) > zero && Real(use + 68) > Real(use + 64)
            && Real(use + 72) > zero && Real(use + 76) > zero;
    };
    const bool canCharge = CanCharge();
    double charge = zero;
    if (canCharge)
    {
        // How far is it?
        const double nearest = Real(use + 64), furthest = Real(use + 68), whenNear = Real(use + 72), whenFar = Real(use + 76);
        const double y = Single(Real(target + 4) - Real(start + 4)), x = Single(Real(target) - Real(start));
        const double z = Single(Real(target + 8) - Real(start + 8));
        const double distance = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
        const double farCharge = Single(one - (whenFar < one ? whenFar : one));
        charge = Single(one - (whenNear < one ? whenNear : one));
        // Near targets need less than far ones; in between it is a mixture
        if (distance < furthest)
        {
            if (distance > nearest)
            {
                const double part = Single(Single(distance - nearest) * Single(farCharge - charge));
                charge = Single(Single(part / Single(furthest - nearest)) + charge);
            }
        }
        else
            charge = farCharge;
        StoreFloat(chargeAt, charge);
    }
    const auto Aim = [&](uint32_t from, uint32_t chargeOrNothing) {
        Store32(frame.Address(4), more[0]);
        Store32(frame.Address(12), more[1]);
        Store32(frame.Address(20), more[2]);
        Call(ctx, base, weapon_plan_shot, weapon, barrel, from, target, chargeOrNothing, isHighArc, directionAt);
        return ctx.r3.u32;
    };
    if (canCharge)
        return Aim(start, charge > zero ? chargeAt : 0);
    // From a vehicle, or as a small creature: from where the weapon is
    if (Load32(data + 904) != kNone || True(Call(ctx, base, record_object_is_creature, data)))
        return Aim(start, 0);
    // On foot: from the middle of the body, but as high as the weapon
    Store32(ownPlace, Load32(data + 856));
    Store32(ownPlace + 4, Load32(data + 860));
    Store32(ownPlace + 8, Load32(start + 8));
    return Aim(ownPlace, 0);
})

// An AI character comes to something small that is in its way: it hits it to the side, to the left or to the right, wherever there is more
// room.
//   In:  r3 actor: the character: {.., +20 its body, .., +856 place, .., +940 forward, .., +1720 bits: 1 it goes, .., +1892 the obstacle or
//          -1, +1896 bits (2 bytes): 4 it can be hit away, .., +2056 the way to the next point}
//   Out: r3 = -1: no other behavior follows
// (name from the game's own list of behaviors: "smash_obstacle")
H3_REPLACE_INT(820C2938, impulse_smash_obstacle, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMostBeside = 0x82022514, kStraight = 0x8202215C, kMinusOne = 0x82032938;  // 0.6, 0.95
    constexpr uint32_t kReach = 0x820022F0, kUsualReach = 0x82022DB8, kMinusZero = 0x82000AA8;  // 1.33, 0.4
    constexpr uint32_t kSmash = 39, kMessageSize = 52;
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, kActors, actor, kActorSize), obstacle = Load32(data + 1892);
    // Only something small that can be hit away
    if (obstacle == kNone || (Load16(data + 1896) & 4) == 0)
        return kNone;
    GuestFrame frame(ctx, base, 256);
    const uint32_t leftRoom = frame.Address(16), rightRoom = frame.Address(20), groundAt = frame.Address(24), ticksAt = frame.Address(28);
    const uint32_t way = frame.Address(32), other = frame.Address(48), from = frame.Address(64), message = frame.Address(80);
    const uint32_t unit = Load32(data + 20);
    if (True(Call(ctx, base, unit_has_active_stimulus, unit)) || (Load32(data + 1720) & 1) == 0)
        return kNone;
    const double zero = Real(kZero);
    const uint32_t obstacleData = Data(ctx, obstacle);
    const auto Normalize = [&](uint32_t vector) {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    };

    // Is it in front, near enough, and at the same height? All on the ground: up and down don't count for the directions
    Copy(way, data + 2056, 8);
    StoreFloat(way + 8, zero);
    Copy(other, data + 940, 8);
    StoreFloat(other + 8, zero);
    const double wayLength = Normalize(way);
    if (!(wayLength > zero) || !(Normalize(other) > zero))
        return kNone;
    const uint32_t unitData = Data(ctx, unit), movement = Call(ctx, base, character_get_movement_properties, Load32(data + 92));
    const Vector ahead = ReadVector(way), forward = ReadVector(other);
    const double x = Single(Real(obstacleData + 32) - Real(data + 856)), y = Single(Real(obstacleData + 36) - Real(data + 860));
    const double z = Single(Real(obstacleData + 40) - Real(data + 864)), radius = Real(obstacleData + 44);
    double distance = Single(z * ahead.z + Single(x * ahead.x + Single(y * ahead.y)));
    const double width = Single(radius + Real(movement + 4));
    if (!(distance > zero) || !(distance < Single(width + wayLength)))
        return kNone;
    const double higher = std::fabs(Single(Real(unitData + 40) - Real(obstacleData + 40)));
    if (!(higher < Single(radius * Real(kHalf) + Real(unitData + 44))))
        return kNone;
    const double leftX = -ahead.y, leftY = ahead.x;  // a quarter turn to the left
    WriteVector(way, {leftX, leftY, zero});
    const double beside = Single(z * zero + Single(y * leftY + Single(x * leftX)));  // above 0: it lies more to the left
    if (!(std::fabs(beside) < Single(width * Real(kMostBeside))))
        return kNone;
    if (Load8(unitData + 154) == 0)
        distance = Single(distance - Real(TagData(Load32(unitData)) + 920));
    distance = Single(distance - radius);
    if (!(Single(forward.z * ahead.z + Single(forward.y * ahead.y + Single(forward.x * ahead.x))) > Real(kStraight)))
        return kNone;

    // To which side? Rather to the one on which it lies already, if there is room
    enum : uint32_t
    {
        kAhead = 0,
        kLeft = 1,
        kRight = 2
    };
    StoreFloat(leftRoom, zero);
    StoreFloat(rightRoom, zero);
    Call(ctx, base, object_get_ai_place, obstacle, groundAt, from);
    const uint32_t ground = Load32(groundAt);
    WriteVector(other, {Single(leftX * Real(kMinusOne)), Single(leftY * Real(kMinusOne)), Real(kMinusZero)});
    const auto HasRoom = [&](uint32_t direction, uint32_t room) {
        return True(Call(ctx, base, actor_test_firing_line, Load32(data + 1892), from, direction, ground, room));
    };
    const auto ChooseSide = [&]() -> uint32_t {
        if (HasRoom(way, leftRoom) && beside > zero)
            return kLeft;
        if (HasRoom(other, rightRoom) && beside < zero)
            return kRight;
        const double left = Real(leftRoom), right = Real(rightRoom);
        if (!((left > right ? left : right) > Real(kHalf)))
            return kAhead;
        return Single(left + beside) > Single(right - beside) ? kLeft : kRight;
    };
    const uint32_t side = ChooseSide();

    // Only when it is so near that the arm reaches it
    Store32(frame.Address(4), leftRoom);
    const uint32_t name = side == kRight ? names::kSmashRight : names::kSmashLeft;
    const bool hasAnimation = True(Call(ctx, base, unit_get_animation_movement, Load32(data + 20), names::kCurrent, name, 0u, 1u, ticksAt,
        rightRoom, groundAt));
    const double reach = hasAnimation ? Single(Real(groundAt) * Real(kReach)) : Real(kUsualReach);
    if (!(distance < reach))
        return kNone;
    // Hit it, and forget it
    for (uint32_t i = 0; i < kMessageSize; i += 4)
        Store32(message + i, 0);
    Store16(message + 4, side);
    Store32(message, kSmash);
    Store32(message + 8, Load32(data + 1892));
    const uint32_t doesSo = Call(ctx, base, object_submit_action, Load32(data + 20), message);
    Call(ctx, base, actor_remember_obstacle, actor, Load32(data + 1892), kNone, doesSo);
    Store16(data + 1896, 0);
    Store32(data + 1892, kNone);
    return kNone;
})
