// The small steps by which objects move: handing their speed to the physics, creatures that fly, tasks and actions that begin and end, the weapon
// that a unit takes in its hand, and functions of one number (curves) that change with time.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820ABE40, body_movement_update);
H3_GAME_FUNCTION(820DC038, motor_state_find_task);  // emitter_find_type
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E1640, character_physics_input_set);
H3_GAME_FUNCTION(820E24A0, flying_character_get_velocity);  // movement_get_velocity
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2C88, object_set_body_velocities);
H3_GAME_FUNCTION(820E2EC0, bodies_refresh_filter);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E66F8, object_rotate_nodes_between);
H3_GAME_FUNCTION(820E6E60, object_motion_state_update);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);
H3_GAME_FUNCTION(820E9398, animation_movement_rate_update);
H3_GAME_FUNCTION(820EA900, animation_function_evaluate);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(821169F0, periodic_function_evaluate);
H3_GAME_FUNCTION(8211A238, animation_state_needs_start);
H3_GAME_FUNCTION(821BBD00, object_reconnect_physics);
H3_GAME_FUNCTION(821BBDA0, object_remove_physics);
H3_GAME_FUNCTION(82254D48, group_follow_object);
H3_GAME_FUNCTION(822A6A28, tone_curve_get);
H3_GAME_FUNCTION(822A6AB8, power_range_get);
H3_GAME_FUNCTION(822A6B48, function_three_ramps_evaluate);
H3_GAME_FUNCTION(822A6C18, function_list_end_get);
H3_GAME_FUNCTION(822B1B38, flying_character_get_axes_upright);  // strip_get_directions
H3_GAME_FUNCTION(822DF170, flying_character_get_axes_on_surface);  // contact_axes_get
H3_GAME_FUNCTION(822FA840, animation_channel_check_last_frame);
H3_GAME_FUNCTION(82300158, flying_character_get_axes_banked);  // swinging_piece_turn
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(8232D1D8, weapon_attach_to_hand);  // unit_take_weapon_into_hand
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8234A6D8, unit_appear);
H3_GAME_FUNCTION(823513E8, weapon_can_be_stowed);
H3_GAME_FUNCTION(82351508, unit_take_into_hand);
H3_GAME_FUNCTION(8235CDA0, item_put_away);  // held_object_let_go
H3_GAME_FUNCTION(8235CE28, item_take_in_hand);  // unit_finish_and_return
H3_GAME_FUNCTION(82361E60, object_has_animation_or_for_fighting);
H3_GAME_FUNCTION(82361F60, unit_change_seat_animation);
H3_GAME_FUNCTION(8236DF68, biped_prepare_movement);
H3_GAME_FUNCTION(8237E5B0, unit_weapon_in_hand_is_overheated);
H3_GAME_FUNCTION(8237E638, unit_play_weapon_effect);
H3_GAME_FUNCTION(8237EAB0, unit_change_seat_animation_for_weapon);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    // How an object moves is described by layers of functions of its kind (object, unit, biped ..), from the most general one on
    constexpr uint32_t kLayers = 172;
    uint32_t FirstLayer(PPCContext& ctx, uint32_t object)
    {
        return Load32(kObjectTypes + uint32_t(int32_t(int8_t(Load8(Data(ctx, object) + 154)))) * 4) + kLayers;
    }

    // Bodies in the physics {.., +4 bits, +8 object, +12 main part, .., +32 parts, 72 bytes each {.., +64 the physics' own, +68 bits}, +36 how many}
    constexpr uint32_t kBodySize = 144, kPartSize = 72;
    uint32_t BodyAt(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, kBodySize); }
    uint32_t PartAt(uint32_t body, uint32_t part) { return Load32(body + 32) + part * kPartSize; }
    int32_t MainPart(uint32_t body)
    {
        const int32_t part = int8_t(Load8(body + 12));
        return part >= 0 && part < int32_t(Load32(body + 36)) ? part : -1;
    }

    // Turns a flying creature the way that belongs to its kind of flying: upright, leaning in curves, or along a surface
    void TurnFlyer(PPCContext& ctx, uint8_t* base, uint32_t motion, uint32_t forward, uint32_t up, uint32_t state)
    {
        switch (Load8(motion + 2))
        {
        case 1:
            Call(ctx, base, flying_character_get_axes_upright, motion + 8, forward, up, state);
            break;
        case 2:
            Call(ctx, base, flying_character_get_axes_banked, motion + 8, forward, up, state);
            break;
        case 3:
            Call(ctx, base, flying_character_get_axes_on_surface, motion + 8, forward, up, state);
            break;
        default:
            break;
        }
    }

    // One of the channels in which an object's animations are played {graph, .., +10 animation, .., +17 (bool) used, ..}
    bool ChannelPlays(uint32_t channel) { return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000; }

    // For each state and each action of the motor system where its functions are
    constexpr uint32_t kActions = 0x8273CC38;
}

// Moves a small creature that flies or hovers by one tick: collects all that is known about its movement, lets its way of moving choose a speed, and
// gives that to the object and to the physics.
//   In:  r3 creature; r4 where to put what it wants to do, 364 bytes; r5 where to put the result {.., +12 speed, .., +24 forward, +36 up, ..}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820E12A8, small_flyer_move, {
    constexpr uint32_t kSettings = 272, kMotion = 440, kUp = 0x8203AAE4;
    constexpr uint32_t kWasMoving = 0x10, kIsTold = 0x20;  // bits at +364
    enum : uint32_t { kWalks = 1, kFlies = 2, kIsStuck = 3 };
    const uint32_t creature = ctx.r3.u32, state = ctx.r4.u32, result = ctx.r5.u32;
    GuestFrame frame(ctx, base, 352);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, creature), tag = TagData(Load32(data)), motion = data + kMotion;
    const uint32_t animation = data + uint32_t(Short(data + 336)), forward = data + 96, up = data + 108;
    const uint32_t speed = frame.Address(176), place = frame.Address(192);
    const double zero = Real(kZero), one = Real(kOne);
    Call(ctx, base, object_get_origin, creature, place);
    // How fast is it? Some kinds go by what the game thinks, all others by what the physics say
    if ((Load32(tag + kSettings) >> 5 & 1) != 0)
        Copy(speed, data + 120, 12);
    else
        Call(ctx, base, object_get_velocities, creature, speed, 0u);

    // The values after the eighth go on the stack: thirteen switches, and then where to read directions and places
    const uint32_t bits = Load16(data + 364), objectBits = Load32(data + 172);
    const uint32_t switches[] = {objectBits >> 7 & 1, 0, 1, 0, objectBits >> 9 & 1, bits >> 5 & 1, bits >> 10 & 1, bits >> 8 & 1, 0,
                                 Load32(tag + kSettings) >> 3 & 1, 0, 0};
    uint32_t at = frame.Address(7);
    for (const uint32_t value : switches)
    {
        Store8(at, value);
        at += 8;
    }
    const uint32_t places[] = {data + 388, place, forward, up, forward, forward, speed, 0};
    at = frame.Address(116);
    for (const uint32_t value : places)
    {
        Store32(at, value);
        at += 8;
    }
    ctx.f1.f64 = one;
    ctx.f2.f64 = Real(TlsSlot(ctx, tls::kPhysicsConstants));
    ctx.f3.f64 = one;
    Call(ctx, base, character_physics_input_set, creature, state, motion, tag + kSettings, Load32(data + 160), animation, 0u, 21u);

    // Each way of moving chooses the speed in its own way
    switch (Load8(motion + 2))
    {
    case kWalks:
        ctx.f1.f64 = zero;
        ctx.f2.f64 = zero;
        Call(ctx, base, object_motion_state_update, state, motion, 0u, 0u, uint32_t(Load16(data + 364) >> 6 & 1));
        break;
    case kFlies:
        ctx.f1.f64 = Real(data + 436);
        ctx.f2.f64 = zero;
        Call(ctx, base, flying_character_get_velocity, creature, state);
        TurnFlyer(ctx, base, motion, forward, up, state);
        break;
    case kIsStuck:
        // Stays on a surface: which way is up there?
        Copy(state + 180, Load8(motion + 21) != 0 ? motion + 8 : kUp, 12);
        Store8(state + 192, 0);
        Store8(state + 193, 0);
        Store8(state + 4, 1);
        break;
    default:
        break;
    }
    // Now try to go there
    Call(ctx, base, body_movement_update, motion, result, state);

    // Remember whether it wants to move, because one that does so must not fall asleep
    const Vector wanted = ReadVector(state + 340);
    const bool isMoving = Single(wanted.z * wanted.z + Single(wanted.x * wanted.x + Single(wanted.y * wanted.y))) > zero;
    Store16(data + 364, isMoving ? Load16(data + 364) | kWasMoving : Load16(data + 364) & ~kWasMoving);
    const uint32_t dataNow = Data(ctx, creature), bitsNow = Load16(dataNow + 364);
    const bool isDead = (Load32(dataNow + 276) >> 2 & 1) != 0, wakes = !isDead && (bitsNow & (kIsTold | kWasMoving)) != 0;
    const uint32_t newSpeed = result + 12;
    // (That is always so)
    if (newSpeed != 0)
        Copy(dataNow + 120, newSpeed, 12);
    Call(ctx, base, object_set_body_velocities, creature, newSpeed, 0u, wakes ? 1u : 0u);
    return 1;
})

// Gives an object's speed to its body in the physics. A body that is at rest stays so if the speed is nearly nothing.
//   In:  r3 object; r4 speed, or 0; r5 how it turns, or 0; r6 (bool) also when the body isn't active
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E2C88, object_set_body_velocities, {
    constexpr uint32_t kAtRest = 9, kNearlyNothing = 0x82000A6C, kVehicle = 0x2;  // a bit; ..; a kind
    constexpr uint32_t kFixed = 6, kMovedByKeys = 7;                             // bodies whose speed can't be set
    const uint32_t object = ctx.r3.u32, speed = ctx.r4.u32, turn = ctx.r5.u32, forces = ctx.r6.u32;
    const uint32_t data = Data(ctx, object), handle = Load32(data + 160);
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    if (handle == kNone)
        return ctx.r3.u32;
    const auto IsSomething = [](uint32_t vector) {
        if (vector == 0)
            return false;
        const double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        return Single(z * z + Single(x * x + Single(y * y))) > Real(kNearlyNothing);
    };
    if ((Load32(data + 172) >> kAtRest & 1) != 0 && !IsSomething(speed) && !IsSomething(turn))
        return ctx.r3.u32;
    const uint32_t body = BodyAt(handle);
    if (!True(forces) && !True(Call(ctx, base, physics_any_body_is_active, body)))
        return ctx.r3.u32;
    const auto SetPart = [&](uint32_t part) {
        if (const uint32_t moves = Load8(Load32(PartAt(body, part) + 64) + 168); moves == kMovedByKeys || moves == kFixed)
            return;
        if (speed != 0)
            Call(ctx, base, body_part_set_speed, body, part, speed);
        if (turn != 0)
            Call(ctx, base, body_part_push, body, part, turn);
    };
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kVehicle) != 0)
    {
        // The wheels of a vehicle follow its main part
        if (const int32_t part = MainPart(body); part != -1)
            SetPart(uint32_t(part));
    }
    else
        for (int32_t part = 0; part < int32_t(Load32(body + 36)); ++part)
            SetPart(uint32_t(part));
    if (True(forces) && (Load32(body + 4) >> 3 & 1) != 0)
        Call(ctx, base, bodies_refresh_filter, body, 0u);
    return ctx.r3.u32;
})

// Stops an object fully and makes its body in the physics new, for example when it is put somewhere else.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E32F8, object_restart_physics, {
    constexpr uint32_t kOnRestart = 160;  // a function of a layer
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, object_set_velocities_and_wake, object, kZeroVector, kZeroVector);
    Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    Call(ctx, base, object_remove_physics, object, 0u);
    for (uint32_t layer = FirstLayer(ctx, object); Load32(layer) != 0; layer += 4)
        if (const uint32_t function = Load32(Load32(layer) + kOnRestart); function != 0)
            CallIndirect(ctx, base, function, object);
    return Call(ctx, base, object_reconnect_physics, object, 0u, 0u);
})

// Makes the bones of an object's body in the physics follow the object, unless the body moves the object.
//   In:  r3 object; r4 (bool) not for creatures whose body moves by itself; r5 (bool) also for a body that is moved by others; r6 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E34F0, object_place_body, {
    constexpr uint32_t kMovesItself = 2, kBiped = 0x1;  // a bit of a part; a kind
    const uint32_t object = ctx.r3.u32, notItself = ctx.r4.u32, always = ctx.r5.u32, entry = ObjectEntry(ctx, object);
    const uint32_t handle = Load32(Load32(entry + 12) + 160);
    // Without a body there is nothing to do
    if (handle == kNone)
        return object;
    const uint32_t body = BodyAt(handle);
    const int32_t part = MainPart(body);
    if (part == -1 && !True(always))
        return body;
    if (part != -1 && (Load8(PartAt(body, uint32_t(part)) + 68) & kMovesItself) != 0 && (ShiftBit(Load8(entry + 3)) & kBiped) != 0 &&
        True(notItself))
        return body;
    const uint32_t bits = Load32(body + 4);
    // A body that others move stays where those want it
    const bool isFixed = (bits >> 5 & 1) != 0, isMovedByOthers = isFixed || (bits >> 4 & 1) != 0;
    if (isMovedByOthers && (!True(always) || isFixed))
        return body;
    return Call(ctx, base, group_follow_object, body, handle, always, ctx.r6.u32);
})

// Gives a value of an object by its name, for effects and moving parts. Every layer of the object's kind is asked, until one knows it.
//   In:  r3 object; r4 and r5 which value; r6 where to put it; r7 where to put a (bool) with it; r8 passed on
//   Out: r3 (bool) it is known. If not, both are 0
// (name unconfirmed)
H3_REPLACE_INT(820E4380, object_find_function_value, {
    constexpr uint32_t kGetValue = 92;  // a function of a layer
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, more = ctx.r5.u32, out = ctx.r6.u32, switchOut = ctx.r7.u32, passedOn = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    const auto Clear = [&] {
        StoreFloat(out, Real(kZero));
        Store8(switchOut, 0);
    };
    // The layers are the kinds that a kind is made of: object, unit, vehicle and so on, each with its own list of functions
    uint32_t layer = FirstLayer(ctx, object), isKnown = 0;
    Clear();
    while (!True(isKnown) && Load32(layer) != 0)
    {
        if (const uint32_t function = Load32(Load32(layer) + kGetValue); function != 0)
            isKnown = CallIndirect(ctx, base, function, object, name, more, out, switchOut, passedOn);
        layer += 4;
    }
    // One that said no may have written something nevertheless
    if (!True(isKnown))
        Clear();
    return isKnown;
})

// Moves a creature that walks or flies (a biped) by one tick, with what it wants to do.
//   In:  r3 creature; r4 where to put what it wants; r5 where to put the result {.., +24 forward, +36 up, ..}; r6, r7, r9, r10 and f1 passed on
//   Out: r3 (bool) it moved. A dead one that lies still doesn't
// (name unconfirmed)
H3_REPLACE_INT(820E6C18, biped_plan_and_move, {
    constexpr uint32_t kMotion = 1216, kPush = 1392, kHasPush = 6;
    const uint32_t creature = ctx.r3.u32, state = ctx.r4.u32, result = ctx.r5.u32;
    const uint32_t data = Data(ctx, creature), animation = data + uint32_t(Short(data + 336)), landing = data + uint32_t(Short(data + 358));
    const uint32_t extra = data + uint32_t(Short(data + 1018));
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    // First find out what it wants
    Call(ctx, base, biped_prepare_movement, creature, state, ctx.r6.u32, ctx.r7.u32, 0u, ctx.r9.u32, ctx.r10.u32);
    // (Bit 1 is set anew each tick when it lands)
    Store16(landing + 4, Load16(landing + 4) & ~2u);
    // A dead one that lies still and whose animation is over
    if ((Load32(data + 172) >> 9 & 1) != 0 && (Load32(data + 276) >> 2 & 1) != 0)
        if ((Load16(animation + 128) & 1) != 0 || True(Call(ctx, base, animation_state_needs_start, animation))
            || (Load16(extra) >> 2 & 1) != 0) return 0;
    if ((Load16(data + 1096) >> kHasPush & 1) != 0)
    {
        // Something has pushed it
        StoreFloat(state + 340, Single(Real(state + 340) + Real(data + kPush)));
        StoreFloat(state + 344, Single(Real(state + 344) + Real(data + kPush + 4)));
        Copy(data + kPush, kZeroVector, 8);
    }
    const uint32_t motion = data + kMotion, forward = data + 96, up = data + 108, forwardBefore = frame.Address(0);
    // Try to go there, and turn it as it was turned by that
    Call(ctx, base, body_movement_update, motion, result, state);
    Copy(forwardBefore, forward, 12);
    Copy(forward, result + 24, 12);
    Copy(state + 260, forward, 12);
    const bool keepsUp = (Load32(data + 172) >> 4 & 1) != 0;
    Copy(up, result + 36, 12);
    // One that flies leans to the side in curves
    if (!keepsUp)
        TurnFlyer(ctx, base, motion, forward, up, state);
    Call(ctx, base, object_rotate_nodes_between, creature, forwardBefore, forward);
    return 1;
})

// Plays the animation of walking as fast as the creature really moves, so that its feet don't slide.
//   In:  r3 the object's animations {the first channel, .., +52 the second one, .., +144 and +160 what each of them plays}; r5 the speed; r7 and f1
//        passed on; r4 and r6 aren't used
//   Out: r3 (bool) it is a movement of that kind
// (name unconfirmed)
H3_REPLACE_INT(820E9298, animation_update_walking_rate, {
    const uint32_t animations = ctx.r3.u32, speed = ctx.r5.u32, way = ctx.r7.u32;
    const auto IsWalking = [](uint32_t what) { return what >= 21 && what <= 24; };  // into four directions
    const bool firstWalks = IsWalking(Load32(animations + 144)), secondWalks = IsWalking(Load32(animations + 160));
    const uint32_t second = animations + 52;
    GuestFrame frame(ctx, base, 16);
    uint32_t channel;
    // While two animations go over into each other, the second one is the newer one
    if (ChannelPlays(second))
    {
        if (!firstWalks && !secondWalks)
            return 0;
        channel = second;
    }
    else
    {
        if (!firstWalks)
            return 0;
        channel = animations;
    }
    return Call(ctx, base, animation_movement_rate_update, channel, speed, 0u, way);
})

// Works out the value of one of the functions that are made in the tags: effects, lights and moving parts use them to change with the time or with
// another value. Many have two curves, and a second value chooses a point between both.
//   In:  r3 {how many bytes, .., +12 the function {kind, +1 bits, .., +20 and +24 where it jumps, .., +32 its numbers}}; f1 where on the curve, 0 to
//        1 f2 between which curves, 0 to 1
//   Out: f1 = the value
// (name unconfirmed)
H3_REPLACE_FLOAT(820EA558, tag_function_evaluate, {
    enum : uint32_t
    {
        kIdentity = 0,
        kConstant = 1,
        kTransition = 2,
        kPeriodic = 3,
        kLinear = 4,
        kKeys = 5,
        kCubic = 7,
        kParts = 8,
        kPower = 9,
        kTone = 10
    };
    enum : uint32_t { kHasTwo = 1, kIsClamped = 4, kJumps = 8 };
    const uint32_t function = ctx.r3.u32, numbers = Load32(function + 12) + 32;
    uint32_t content = Load32(function + 12);
    const double x = ctx.f1.f64, between = ctx.f2.f64;
    GuestFrame frame(ctx, base, 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    const auto CallWith = [&](auto& callee, uint32_t first, double value) {
        ctx.f1.f64 = value;
        Call(ctx, base, callee, first);
        return ctx.f1.f64;
    };
    // One of both curves
    const auto Curve = [&](uint32_t kind, uint32_t which) -> double {
        switch (kind)
        {
        case kTransition:
        {
            const uint32_t at = numbers + which * 12;  // {shape, .., +4 smallest, +8 largest}
            const double least = Real(at + 4);
            return Single(CallWith(transition_function_evaluate, Load8(at), x) * Single(Real(at + 8) - least) + least);
        }
        case kPeriodic:
        {
            const uint32_t at = numbers + which * 20;  // {shape, .., +4 how often, +8 where it begins, +12 smallest, +16 largest}
            const double least = Real(at + 12);
            return Single(CallWith(periodic_function_evaluate, Load8(at), Single(Real(at + 4) * x + Real(at + 8)))
                * Single(Real(at + 16) - least) + least);
        }
        case kLinear:
        {
            const uint32_t at = numbers + which * 8;
            return Single(Real(at) * x + Real(at + 4));
        }
        case kKeys:
            return CallWith(function_three_ramps_evaluate, numbers + which * 80, x);
        case kCubic:
        {
            const uint32_t at = numbers + which * 16;
            const double square = Single(x * x), cube = Single(square * x);
            return Single(Single(Real(at) * cube + Single(Real(at + 4) * square + Single(Real(at + 8) * x))) + Real(at + 12));
        }
        case kParts:
            // The second one is behind the first one, which has no fixed length
            return CallWith(animation_function_evaluate, which == 0 ? numbers : Call(ctx, base, function_list_end_get, numbers), x);
        case kPower:
            return CallWith(power_range_get, numbers + which * 12, x);
        default:
            return CallWith(tone_curve_get, numbers + which * 28, x);
        }
    };
    double value = zero;
    if (content != 0 && int32_t(Load32(function)) > 0)
    {
        const uint32_t kind = Load8(content);
        // Two kinds have no curve at all
        if (kind == kIdentity)
            value = x;
        else if (kind == kConstant)
            value = (Load8(content + 1) & kHasTwo) != 0 ? between : zero;
        else if (kind <= kTone && kind != 6)
        {
            value = Curve(kind, 0);
            if (kind >= kParts)
                content = Load32(function + 12);
            if ((Load8(content + 1) & kHasTwo) != 0)
                value = Single(Single(Curve(kind, 1) - value) * between + value);
        }
        content = Load32(function + 12);
        // Above a limit it jumps up by a certain distance
        if ((Load8(content + 1) & kJumps) != 0)
            if (const double limit = Real(content + 20); value > limit)
                value = Single(Single(Real(content + 24) - limit) + value);
    }
    // Keep it between 0 and 1, if that is wanted
    if ((Load8(content + 1) & kIsClamped) == 0)
        return value;
    const double least = value < zero ? zero : value;
    return Single(least - one) < zero ? least : one;
})

// Ends the task that an object does in one of its slots, if the task agrees: the slot is empty then, and the action is told that it is over.
//   In:  r3 object; r4 the slot {task, +4 action, +8 state, +12 (bool), .., +24 bits, +26 (bool) in use}; r5 the channel of its animation, or 0
//   Out: r3 (bool) it has ended
// (name unconfirmed)
H3_REPLACE_INT(820ECF88, motor_slot_end, {
    const uint32_t object = ctx.r3.u32, slot = ctx.r4.u32, channel = ctx.r5.u32, state = Load32(slot + 8), which = Load32(slot);
    GuestFrame frame(ctx, base, 48);
    const uint32_t task = Call(ctx, base, motor_state_find_task, Load32(kMotorStates + state * 4), which);
    // Task 0 (standing) goes on for ever
    const bool isUsed = which != kNone && state != kNone && Load8(slot + 26) != 0;
    uint32_t mayEnd = isUsed && which == 0 ? 0 : 1;
    // The task may say no
    if (task != 0)
        if (const uint32_t onEnd = Load32(task + 28); onEnd != 0)
            mayEnd = CallIndirect(ctx, base, onEnd, object, slot, channel, state);
    if (!True(mayEnd))
        return mayEnd;
    // Its animation counts as over
    if (channel != 0 && ChannelPlays(channel))
    {
        Store16(channel + 12, Load16(channel + 12) & ~1u);
        Call(ctx, base, animation_channel_check_last_frame, channel);
        Store8(channel + 50, Load8(channel + 50) | 5);
    }
    const uint32_t action = Load32(slot + 4);
    // Empty the slot
    Store16(slot + 24, 0);
    Store8(slot + 12, 0);
    Store32(slot, kNone);
    Store32(slot + 4, kNone);
    Store32(slot + 8, kNone);
    // Tell the action that it is over
    if (action != kNone)
        if (const uint32_t onEnd = Load32(Load32(kActions + action * 4) + 12); onEnd != 0)
            CallIndirect(ctx, base, onEnd, object, action);
    return mayEnd;
})

// Asks an object to do something: fire, reload, throw, jump .. For the players at this console it is also noted, for the menus and for the help
// texts.
//   In:  r3 object; r4 what {which action, ..}; r5 passed on
//   Out: r3 (bool) it does so, or there is no such action
// (name unconfirmed)
H3_REPLACE_INT(820EDFF8, object_submit_action, {
    constexpr uint32_t kCreatures = 0x1003, kUserSize = 532, kLastActions = 412, kNoteCount = 4;
    const uint32_t object = ctx.r3.u32, request = ctx.r4.u32;
    const uint32_t action = Load32(kActions + Load32(request) * 4);
    GuestFrame frame(ctx, base, 32);
    // (That counts as done)
    if (action == 0 || Load32(action) == 0)
        return 1;
    Call(ctx, base, object_wake, object);
    const uint32_t answer = CallIndirect(ctx, base, Load32(action), object, request);
    const uint32_t entry = ObjectEntry(ctx, object);
    // Is it the character of a player at this console? Only then it is noted
    if ((ShiftBit(Load8(entry + 3)) & kCreatures) == 0)
        return answer;
    const uint32_t player = Load32(Load32(entry + 12) + 380);
    if (player == kNone)
        return answer;
    const uint32_t user = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((player & 0xFFFF) + 29) * 4);
    if (user > 3)
        return answer;
    // Takes the place of the oldest of four notes {when, +4 action, +6 (bool) it was done}
    const uint32_t notes = TlsSlot(ctx, tls::kPlayerTraining) + user * kUserSize + kLastActions;
    uint32_t oldest = 0;
    for (uint32_t i = 1; i < kNoteCount; ++i)
        if (int32_t(Load32(notes + i * 8)) < int32_t(Load32(notes + oldest * 8)))
            oldest = i;
    const uint32_t note = notes + oldest * 8;
    Store16(note + 4, Load32(request));
    Store16(note + 6, answer & 0xFF);
    Store32(note, Load32(TlsSlot(ctx, kGameTime) + 12));
    return answer;
})

// Lets a unit take the weapon that it wants to have into one of its hands. It draws it with an animation; the others are put away. Afterwards the
// unit also shows the weapon that it had last on its back.
//   In:  r3 unit; r4 passed on; r5 (bool) at once, without animation; r6 (bool) without sound; r7 (bool) the left hand
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820EE150, unit_draw_wanted_weapon, {
    constexpr uint32_t kWanted = 606, kInHand = 602, kWeapons = 608, kUsedAt = 624;  // {places of the weapons for both hands}, .., 4 weapons, ..
    constexpr uint32_t kIsDrawing = 0x10, kNoAnimation = 486, kNeedsBothHands = 1u << 3 | 1u << 13;
    constexpr uint32_t kDrawTask = 27, kDrawSeconds = 0x8202AEE0, kWeaponPlaces = 4;
    enum : uint32_t { kIsHeld = 1, kIsOnBack = 3 };  // where an item is, at +353 of its data
    const uint32_t unit = ctx.r3.u32, stance = ctx.r4.u32, atOnce = ctx.r5.u32, isSilent = ctx.r6.u32, whichHand = ctx.r7.u32 & 0xFF;
    GuestFrame frame(ctx, base, 304);
    const uint32_t data = Data(ctx, unit), stateAt = data + uint32_t(Short(data + 362));
    // It is just doing that. (It would call itself again and again otherwise)
    if ((Load32(stateAt) & kIsDrawing) != 0)
        return ctx.r3.u32;
    const bool isLeft = whichHand != 0, isVehicleLike = (ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154))))) >> 1 & 1) != 0;
    const uint32_t hand = isLeft ? 0 : 1, otherHand = isLeft ? 1 : 0;
    const auto WeaponAt = [&](int32_t place) { return Load32(data + kWeapons + uint32_t(place) * 4); };
    const int32_t otherPlace = int8_t(Load8(data + kWanted + otherHand)), place = int8_t(Load8(data + kWanted + hand));
    const bool hasOther = otherPlace != -1 && WeaponAt(otherPlace) != kNone;
    bool isDone = false;

    // Does nothing if there is no such weapon, or if it is in a hand already
    const auto Draw = [&] {
        if (place == -1 || int8_t(Load8(data + kInHand)) == place || int8_t(Load8(data + kInHand + 1)) == place)
            return;
        const uint32_t weapon = WeaponAt(place);
        if (weapon == kNone)
            return;
        const uint32_t tag = TagData(Load32(Data(ctx, weapon)));
        const bool isHeavy = (Load32(tag + 428) & kNeedsBothHands) != 0 && !isVehicleLike && Load32(data + 16) == kNone;
        const uint32_t movement = hasOther ? kNoAnimation : Load32(tag + 1020);
        if (True(Call(ctx, base, object_has_animation_or_for_fighting, unit, stance, movement, Load32(tag + 1024), isHeavy ? 1u : 0u))
            || isVehicleLike)
        {
            Store32(stateAt, Load32(stateAt) | kIsDrawing);
            Call(ctx, base, unit_change_seat_animation, unit, movement, Load32(tag + 1024), whichHand);
            Store32(stateAt, Load32(stateAt) & ~kIsDrawing);
            if (Load8(data + kInHand + hand) != 0xFF)
            {
                isDone = true;  // the present one has to be put away first
                return;
            }
        }
        else if (Load16(data + 582) == 0xFFFF)
            return;

        // Into the hand with it, and note when that was
        Call(ctx, base, weapon_attach_to_hand, weapon, unit, hand);
        Store8(data + kInHand + hand, uint32_t(place));
        Store32(data + kUsedAt + uint32_t(place) * 4, Load32(TlsSlot(ctx, kGameTime) + 12));
        const bool isOverheated = True(Call(ctx, base, unit_weapon_in_hand_is_overheated, unit, hand));
        Call(ctx, base, unit_appear, weapon, isSilent, atOnce);
        if (!True(isSilent))
            Call(ctx, base, unit_play_weapon_effect, unit, isLeft ? (isOverheated ? 22u : 20u) : (isOverheated ? 23u : 21u));
        Call(ctx, base, unit_stop_zoom, unit, 0u);
        for (uint32_t i = 0; i < 36; i += 4)
            Store32(data + 532 + i, i < 12 ? kNone : 0);  // it aims at nothing
        isDone = true;
        if (True(atOnce) || (hasOther && isLeft))
            return;

        // The animation: a special one for a weapon that is used for the first time
        const auto Submit = [&](uint32_t request, uint32_t animation) {
            // An animation is asked for as a task of the unit
            Store32(request + 8, kNone);
            Store32(request + 4, kDrawTask);
            Store8(request, 1);
            Store8(request + 1, 0);
            StoreFloat(request + 20, Real(kDrawSeconds));
            Store32(request + 12, animation);
            Store32(request + 16, isLeft ? 0 : 3);
            constexpr uint32_t kIsAccepted = 2;
            return Call(ctx, base, motor_submit_task, unit, request) == kIsAccepted;
        };
        if (!isOverheated || !Submit(frame.Address(16), isLeft ? 114 : 466))
            Submit(frame.Address(80), isLeft ? 38 : 465);
    };
    Draw();

    // Of those that it doesn't hold the one that was used last is on its back; the others can't be seen
    const uint32_t dataNow = Data(ctx, unit);
    const auto WhereIs = [&](uint32_t item) { return Load8(Data(ctx, item) + 353); };
    int32_t lastTime = INT32_MIN;
    uint32_t last = kNone;
    for (uint32_t i = 0; i < kWeaponPlaces; ++i)
    {
        const uint32_t weapon = Load32(dataNow + kWeapons + i * 4);
        const int32_t usedAt = int32_t(Load32(dataNow + kUsedAt + i * 4));
        if (weapon == kNone || WhereIs(weapon) == kIsHeld || lastTime >= usedAt)
            continue;
        lastTime = usedAt;
        last = weapon;
    }
    if (last != kNone && True(Call(ctx, base, weapon_can_be_stowed, last, unit)) && WhereIs(last) != kIsOnBack)
    {
        Call(ctx, base, item_take_in_hand, last);
        Call(ctx, base, unit_take_into_hand, last, unit);
    }
    for (uint32_t i = 0; i < kWeaponPlaces; ++i)
    {
        const uint32_t weapon = Load32(dataNow + kWeapons + i * 4);
        if (weapon != kNone && weapon != last && WhereIs(weapon) == kIsOnBack)
            Call(ctx, base, item_put_away, weapon);
    }
    // The animation for the seat (or for standing) depends on the weapon
    if (!isDone)
        Call(ctx, base, unit_change_seat_animation_for_weapon, unit, whichHand);
    return ctx.r3.u32;
})
