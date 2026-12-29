// What characters do in more of their ways to move: leaping from one surface to another, walking around on walls, flying in a swarm, being
// carried by an animation, and flinching when they are asked to.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/motor_names.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DBB28, matrix4x3_from_orientation);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820E0ED0, biped_turn_on_ground);
H3_GAME_FUNCTION(820E12A8, small_flyer_move);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E6C18, biped_plan_and_move);
H3_GAME_FUNCTION(820E8C70, biped_move);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(82108098, creature_move_by_physics);
H3_GAME_FUNCTION(8210B210, biped_update_on_ground);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);
H3_GAME_FUNCTION(822B1B38, flying_character_get_axes_upright);
H3_GAME_FUNCTION(822DF170, flying_character_get_axes_on_surface);
H3_GAME_FUNCTION(82300158, flying_character_get_axes_banked);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(82354A18, object_set_forward);
H3_GAME_FUNCTION(823561F8, unit_begin_moving_animation);
H3_GAME_FUNCTION(82357CA0, unit_start_ping_animation);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(823607B0, unit_update_moving_animation);
H3_GAME_FUNCTION(8238D7F8, biped_update_turn_in_leap);
H3_GAME_FUNCTION(8238DAF8, biped_choose_leap_animation);
H3_GAME_FUNCTION(8238E088, biped_leap_put_on_ground);
H3_GAME_FUNCTION(82396BB8, ping_get_animation_names);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kZeroSpeed = 0x8203AA90, kDown = 0x8203AAE4;  // the vectors (0, 0, 0) and (0, 0, -1)
    constexpr uint32_t kTurnSlowly = 0x8202AEE0, kTurnFast = 0x82058684;  // 0.267 and 0.133 seconds

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }
    uint32_t Definition(uint32_t object) { return TagData(Load32(object)); }
    // Where the numbers begin that belong to what the character does now
    uint32_t StateNumbers(uint32_t data) { return data + uint32_t(Short(data + 358)); }
    double Dot(uint32_t a, uint32_t b)
    {
        return Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8) + Single(Real(a + 4) * Real(b + 4))));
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

    // Prepares the notes about an animation: two pictures of it are mixed, and nothing moves yet
    //   result: 112 bytes; offset: a vector that becomes 0
    void ClearAnimation(PPCContext& ctx, uint8_t* base, uint32_t result, uint32_t offset)
    {
        Call(ctx, base, record44_reset, result + 16);
        Call(ctx, base, record44_reset, result + 60);
        Store16(result + 104, 0);
        for (uint32_t i = 0; i < 3; ++i)
            Store32(offset + i * 4, 0);
    }
}

// One tick of a character that leaps from one surface to another, such as from the floor to a wall: turns it, moves it, and plays the
// animation for it.
//   In:  r3 character
//   Out: r3 = not 0 if it moved or its animation changed
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(8238DF10, motor_leap_move, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kLongestChange = 0x8279DF98;  // seconds
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 576);
    const uint32_t offset = frame.Address(0), does = frame.Address(16), result = frame.Address(64), wish = frame.Address(176);
    Call(ctx, base, record36_initialize, does);
    const bool movesByItself = MovesByItself(ctx, Data(ctx, unit));
    if (movesByItself)
    {
        Store16(wish + 80, 0xFFFF);
        Store16(wish + 82, 0xFFFF);
        Call(ctx, base, biped_update_turn_in_leap, unit);
        ctx.f1.f64 = 0.0;
        if (True(Call(ctx, base, biped_plan_and_move, unit, wish, result, 0u, 1u, 0u, 0u, 1u)))
        {
            Call(ctx, base, biped_choose_leap_animation, unit, does);
            Call(ctx, base, biped_move, unit, wish, result, does + 9);
        }
    }
    ClearAnimation(ctx, base, result, offset);
    Call(ctx, base, object_write_down_animation, unit, does, offset, result);
    // The animations change into each other quickly
    if (Real(result + 108) > Real(kLongestChange))
        StoreFloat(result + 108, Real(kLongestChange));
    const uint32_t slot = Call(ctx, base, unit_begin_task, unit, 0u, kNone, result, 1u, Load8(does + 8));
    return slot != 0 || movesByItself ? 1 : 0;
})

// One tick of a character that leaps to another surface: moves it, and finds out whether it arrived there, bumped into something else, or
// missed.
//   In:  r3 character. In the numbers of what it does: +72 where it wants to go, a turned place; +104 how fast it was, +208 that place,
//        +237 whether it has one
//   Out: r3 = -1 to go on, or the next state: 0 on the ground, 1 in the air, 7 on a wall
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(8238E2E0, motor_leap_choose_next, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kOnGround = 1, kFalls = 1, kOnWall = 7, kStands = 0;
    constexpr uint32_t kFlatEnough = 0x82058C50, kLeastAim = 0x82058C54, kMostAim = 0x8279DF90;  // 0.71, 0.26 and how exactly it must fly
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = StateNumbers(data);
    GuestFrame frame(ctx, base, 400);
    if (Load8(state + 237) == 0)
    {
        ctx.f1.f64 = Real(kTurnSlowly);
        Call(ctx, base, biped_leap_put_on_ground, unit, kDown);
        return kFalls;
    }
    const uint32_t toGoal = frame.Address(0), touches = frame.Address(16), speed = frame.Address(32), landing = frame.Address(48);
    const uint32_t there = frame.Address(112), turn = frame.Address(176), now = frame.Address(240);
    Call(ctx, base, object_get_velocities, unit, speed, 0u);
    const bool touchesSomething = True(Call(ctx, base, biped_update_on_ground, unit, 1u, 0u, 0u, 1u, touches));
    Call(ctx, base, object_get_world_matrix, unit, now);
    bool arrived = false;
    bool goesOn = true;
    if (touchesSomething)
    {
        // How far is it to the place where it wanted to land?
        const double near = Single(Real(Definition(data) + 920) * 2.0);
        Call(ctx, base, matrix4x3_from_orientation, turn, state + 72);
        Call(ctx, base, matrix4x3_multiply, now, turn, there);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(toGoal + i, Single(Real(state + 208 + i) - Real(there + 40 + i)));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, toGoal);
        const double distance = ctx.f1.f64;
        if (!Bit(Load32(touches + 4), 0))
        {
            // It stands on something: is it the right one, and not from behind?
            goesOn = false;
            if (distance < near)
            {
                const double upward = Single(Real(data + 1328) * Real(there + 32) + Single(Real(data + 1332) * Real(there + 36)));
                arrived = goesOn = Single(Real(data + 1324) * Real(there + 28) + upward) > 0.0;
            }
        }
        if (!arrived && goesOn)
        {
            // Still in the air: it must fly to its goal, the more exactly the farther it is away
            const uint32_t way = touches;
            Copy(way, state + 104, 12);
            Call(ctx, base, vector3d_normalize, way);
            double least = Real(kMostAim);
            if (distance < near)
                least = Single(Single(distance / near) * Single(least - Real(kLeastAim)) + Real(kLeastAim));
            if (Dot(way, toGoal) < least)
                goesOn = false;
        }
    }
    uint32_t next = kNone;
    if (!goesOn || !touchesSomething)
    {
        ctx.f1.f64 = Real(kTurnSlowly);
        Call(ctx, base, biped_leap_put_on_ground, unit, kDown);
        next = kFalls;
    }
    else if (arrived && Load32(data + 160) != kNone && Load8(data + 1218) == kOnGround)
    {
        // It stops there, and tells everyone that it landed
        const uint32_t ground = data + 1324;
        Call(ctx, base, object_set_velocities_and_wake, unit, kZeroSpeed, 0u);
        next = Real(ground + 8) > Real(kFlatEnough) ? kStands : kOnWall;
        ctx.f1.f64 = Real(kTurnFast);
        Call(ctx, base, biped_leap_put_on_ground, unit, ground);
        for (uint32_t i = 0; i < 76; i += 4)
            Store32(landing + i, 0);
        Store32(landing, actions::kLeapRecovery);
        Copy(landing + 4, state + 104, 12);
        Copy(landing + 16, ground, 12);
        Call(ctx, base, object_submit_action, unit, landing);
    }
    Copy(state + 104, speed, 12);
    return next;
})

// One tick of a character in the state "external", in which something else decides how its body lies: moves it, and lets it fall down when
// it was let go.
//   In:  r3 character
//   Out: r3 = 1 (the state "in the air") if it was let go, or -1 to go on
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(8238ECA8, motor_external_choose_next, {
    constexpr uint32_t kFallsDown = 31;
    const uint32_t unit = ctx.r3.u32, state = StateNumbers(Data(ctx, unit));
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, biped_update_on_ground, unit, 0u, 0u, 0u, 0u, frame.Address(0));
    // The time to jump hasn't come yet
    if (Load8(state + 8) == 0)
        return kNone;
    Call(ctx, base, unit_begin_moving_animation, unit, names::kCombat, names::kCurrent, names::kCurrent, kFallsDown);
    return 1;
})

// One tick of an object that an animation moves through the level: a character also moves by its own way of moving, a giant only by its
// animation.
//   In:  r3 object
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(82391E00, motor_custom_animation_move, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBiped = 0, kGiant = 12;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 544);
    const uint32_t moreAt = frame.Address(0), result = frame.Address(16), wish = frame.Address(128);
    // Only a character with a body in the physics that isn't carried moves by itself
    if (Load8(ObjectEntry(ctx, object) + 3) == kBiped && Load32(data + 160) != kNone && Load32(data + 16) == kNone)
    {
        Store16(wish + 80, 0xFFFF);
        Store16(wish + 82, 0xFFFF);
        ctx.f1.f64 = 0.0;
        if (True(Call(ctx, base, biped_plan_and_move, object, wish, result, 0u, 0u, 0u, 0u, 0u)))
        {
            Store8(moreAt, 0);
            Call(ctx, base, biped_move, object, wish, result, moreAt);
        }
    }
    if (Load8(ObjectEntry(ctx, object) + 3) == kGiant)
        Call(ctx, base, unit_update_moving_animation, object, 0u);
    // It has moved, so what touches it must notice that
    Call(ctx, base, object_family_wake, object);
    return 1;
})

// One tick of a small creature that flies or crawls (such as an infection form): turns it, moves it, and plays the animation for it.
//   In:  r3 creature {+276 bits: 2 dead, +364 bits: 1 it had its own animation, +376 stance, +380 animation, +384 bits: 0 plays its own
//        animation, 2 changes at once, +388 way, +400 where it looks, +436 how it turns, +440 how it moves}
//   Out: r3 = not 0 if it moved or its animation changed
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(82393038, motor_creature_airborne_move, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kDead = 2, kDeadMovement = 3, kSteep = 0x820265BC;  // 0.9
    const uint32_t creature = ctx.r3.u32;
    GuestFrame frame(ctx, base, 624);
    const uint32_t offset = frame.Address(0), does = frame.Address(16), result = frame.Address(64), wish = frame.Address(176);
    Call(ctx, base, record36_initialize, does);
    const uint32_t data = Data(ctx, creature), definition = Definition(data), movement = data + 440;
    const bool isDead = Bit(Load32(data + 276), kDead);
    if (isDead && Load8(movement + 2) != kDeadMovement)
        Call(ctx, base, character_movement_set_way, movement, kDeadMovement);
    bool moves = false;
    if (Load32(data + 160) != kNone)
    {
        // Which animation it wants to play
        Store32(does, names::kCurrent);
        Store32(does + 4, names::kCurrent);
        const uint32_t dataNow = Data(ctx, creature);  // changing its way of moving may have moved its data
        if (!Bit(Load32(dataNow + 276), kDead))
        {
            const uint32_t state = dataNow + uint32_t(Short(dataNow + 336)), asks = Load16(dataNow + 384);
            Store32(does, Load32(dataNow + 376));
            Store32(does + 4, Load32(dataNow + 380));
            if (Bit(asks, 0))
                Store16(dataNow + 364, Load16(dataNow + 364) | 2u);
            else if (Bit(Load16(dataNow + 364), 1) && !Bit(asks, 2))
                Store32(does + 4, Load32(state + 144));  // go on with the one that it has
            moves = true;
        }
        if (Load32(data + 16) == kNone && !isDead)
        {
            ctx.f1.f64 = Real(kSteep);
            Call(ctx, base, biped_turn_on_ground, creature, definition + 404, data + 400, data + 388, 0u, data + 436);
        }
        Store16(wish + 80, 0xFFFF);
        Store16(wish + 82, 0xFFFF);
        if (True(Call(ctx, base, small_flyer_move, creature, wish, result)))
        {
            // It is turned as the physics say, and what it stands on may turn it too
            Copy(data + 96, result + 24, 24);
            switch (Load8(movement + 2))
            {
            case 1: Call(ctx, base, flying_character_get_axes_upright, movement + 8, data + 96, data + 108, wish); break;
            case 2: Call(ctx, base, flying_character_get_axes_banked, movement + 8, data + 96, data + 108, wish); break;
            case 3: Call(ctx, base, flying_character_get_axes_on_surface, movement + 8, data + 96, data + 108, wish); break;
            default: break;
            }
        }
    }
    ClearAnimation(ctx, base, result, offset);
    Call(ctx, base, object_write_down_animation, creature, does, offset, result);
    const uint32_t slot = Call(ctx, base, unit_begin_task, creature, 0u, kNone, result, 1u, Load8(does + 8));
    return slot != 0 || moves ? 1 : 0;
})

// One tick of a small creature in the air: only moves it.
//   In:  r3 creature
//   Out: r3 = -1, to go on in this state
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(823932C8, motor_creature_airborne_choose_next, {
    const uint32_t creature = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, creature_move_by_physics, creature, frame.Address(0));
    return kNone;
})

// The task "ping" begins: a character flinches. A dead one also falls, breaks if it is such a kind, and is turned along the push that
// killed it.
//   In:  r3 character; r4 the request {.., +8 action, +12 how hard (a byte), +13 which part of the body, +14 where the hit came from, +16
//        whether the way of the push is known, +20 that way}
//   Out: r3 = 2 if the animation began, else 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(82396C40, motor_task_ping_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kFront = 0, kLeft = 1, kRight = 2, kBack = 3 };
    constexpr uint32_t kInAir = 0xFFFF, kBegan = 2;
    constexpr int32_t kDeadly = 3;
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    const uint32_t data = Data(ctx, unit), state = data + uint32_t(Short(data + 336));
    const uint32_t flags = data + uint32_t(Short(data + 1018));  // half a word: 1 flinches, 4 dies, 8 falls to that side
    GuestFrame frame(ctx, base, 144);
    const uint32_t sideAt = frame.Address(32), bodyAt = frame.Address(36), airAt = frame.Address(40), landAt = frame.Address(44);
    const uint32_t front = frame.Address(48);
    // Names of the animations for it: for the whole body, in the air, and after landing. No side is known yet
    uint32_t turns = Load8(wish + 16);
    Store16(sideAt, 0xFFFF);
    Call(ctx, base, ping_get_animation_names, uint32_t(Byte(wish + 12)), bodyAt, airAt, landAt);

    // For the whole body or only a part of it
    const uint32_t body = Load32(bodyAt), onlyPart = body == kNone ? 1 : 0;
    uint32_t mode = kNone;
    if (onlyPart == 0)
    {
        mode = names::kCurrent;
        if ((Load32(data + 16) == kNone || Load16(data + 582) == kInAir) && Load32(airAt) != kNone)
            mode = Load32(airAt);
    }
    Store32(frame.Address(20), bodyAt);
    Store32(frame.Address(12), sideAt);
    Store16(frame.Address(6), uint32_t(int32_t(Byte(wish + 13))));
    const uint32_t slot = Call(ctx, base, unit_start_ping_animation, unit, motor_tasks::kPing, Load32(wish + 8), onlyPart, body, mode,
        Load32(landAt), uint32_t(Load16(wish + 14)));
    const int32_t side = Short(sideAt);
    uint32_t result = 0;
    if (slot != 0)
    {
        if (onlyPart == 0)
        {
            ctx.f1.f64 = Real(kTurnFast);
            Call(ctx, base, object_update_node_functions, unit);
            Store16(flags, Load16(flags) | 1u);
        }
        result = kBegan;
        // It is only turned if the animation is for the side from which the hit came
        turns &= Short(wish + 14) == side ? 1 : 0;
    }
    if (Byte(wish + 12) >= kDeadly)
    {
        Store16(flags, side == int32_t(kBack) ? Load16(flags) | 8u : Load16(flags) & ~8u);
        if (result == 0)
        {
            // No animation for it: it falls as the physics want, or breaks
            Store16(state + 128, Load16(state + 128) | 1u);
            const uint32_t kind = Load32(Definition(data) + 248);
            Store16(flags, Load16(flags) | 4u);
            if (Bit(kind, 1) && !True(Call(ctx, base, object_is_map_variant_placed, unit)))
                Call(ctx, base, object_break_completely, unit, kNone, kNone, 0u, 0u);
            return 0;
        }
    }
    // Not dead, and no animation: nothing happens
    else if (result == 0)
        return 0;
    if (!True(turns))
        return result;

    // Turn it, so that the animation falls along the push
    const auto TurnAcross = [&](uint32_t a, uint32_t b) {
        const double ax = Real(a), ay = Real(a + 4), az = Real(a + 8), bx = Real(b), by = Real(b + 4), bz = Real(b + 8);
        StoreFloat(front, Single(ay * bz - Single(az * by)));
        StoreFloat(front + 4, Single(az * bx - Single(ax * bz)));
        StoreFloat(front + 8, Single(ax * by - Single(ay * bx)));
    };
    const uint32_t push = wish + 20, up = data + 108;
    switch (side)
    {
    case int32_t(kFront):
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(front + i, -Real(push + i));
        break;
    case int32_t(kLeft): TurnAcross(up, push); break;
    case int32_t(kRight): TurnAcross(push, up); break;
    case int32_t(kBack): Copy(front, push, 12); break;
    default: return result;
    }
    Call(ctx, base, object_set_forward, unit, front);
    return result;
})
