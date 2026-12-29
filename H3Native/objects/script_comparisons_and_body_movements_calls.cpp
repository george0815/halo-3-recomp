// Comparing two numbers in a mission's script, and working out how something that moves by itself goes on in a step of the game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820E2808, held_object_sway_update);
H3_GAME_FUNCTION(820E29B8, movement_choose_direction);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E7118, walking_step);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(821BE1E0, physics_shape_touches_anything);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);  // player_command_place
H3_GAME_FUNCTION(822DEA38, body_step_on_ground);
H3_GAME_FUNCTION(822DF9E0, motion_record_extrapolate);
H3_GAME_FUNCTION(822F4C48, body_find_smooth_way);
H3_GAME_FUNCTION(82318860, object_set_place);
H3_GAME_FUNCTION(82622BE8, physics_capsule_construct);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Compares two numbers in a mission's script: more than, less than, at least, at most.
//   In:  r3 (short) the script function's number: 15 more than, 16 less than, 17 at least, 18 at most; r4 the script's thread; r5 (bool) it is called
//        for the first time
//   Out: r3 is a leftover, which nobody uses; the answer goes to the expression around this one
// (name unconfirmed)
H3_REPLACE_INT(820ABBB8, hs_compare_numbers, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kThreadSize = 1316, kExpressionSize = 24;
    constexpr uint32_t kNextExpression = 8, kValue = 16;
    enum : int32_t  // kinds of values
    {
        kRealValue = 6,
        kLongValue = 8
    };
    enum : int32_t  // the functions
    {
        kMoreThan = 15,
        kLessThan = 16,
        kAtLeast = 17,
        kAtMost = 18
    };
    const int32_t function = int16_t(ctx.r3.u32);
    const uint32_t thread = ctx.r4.u32, isFirstTime = ctx.r5.u32;

    // The expression that the thread works on now: (function, first number, second number). The kind of the first number says how to compare
    const uint32_t expressions = Load32(Load32(kScriptNodes) + 68);
    const auto Expression = [&](uint32_t handle) { return expressions + (handle & 0xFFFF) * kExpressionSize; };
    const uint32_t data = TlsElement(ctx, tls::kScriptThreads, thread, kThreadSize), stackTop = data + uint32_t(Short(data + 16));
    const uint32_t name = Expression(Load32(Expression(Load32(stackTop + 36)) + kValue));
    const uint32_t kind = Load16(Expression(Load32(name + kNextExpression)) + 4);

    GuestFrame frame(ctx, base, 64);
    const uint32_t kinds = frame.Address(0);
    Store16(kinds, kind);
    Store16(kinds + 2, kind);
    const uint32_t numbers = Call(ctx, base, script_arguments_evaluate, thread, 2u, kinds, isFirstTime);
    if (numbers == 0)
        return 0;  // they aren't ready yet
    const auto Number = [&](uint32_t at) {
        if (int16_t(kind) == kRealValue)
            return Real(at);
        return double(float(int16_t(kind) == kLongValue ? int32_t(Load32(at)) : Short(at)));
    };
    const double first = Number(numbers), second = Number(numbers + 4);
    bool answer = false;
    if (function == kMoreThan)
        answer = first > second;
    else if (function == kLessThan)
        answer = first < second;
    else if (function == kAtLeast)
        answer = !(first < second);
    else if (function == kAtMost)
        answer = !(first > second);
    Call(ctx, base, hs_thread_return, thread, (answer ? 1u : 0u) << 24);  // (one byte, at the left)
    return ctx.r3.u32;
})

// Works out how a creature or a similar body goes on in this step: each kind of movement (on foot, flying, dead, ..) has a function of its own. Then
// notes whether it stands in something solid.
//   In:  r3 the movement's memory {(short) bits, +2 (byte) kind, 1 to 6, +3 (byte) counts down, +4 the object, +8 depends on the kind}; r4 result
//        {bits: 1 on the ground, 2 the way is free, .., +12 how fast, +24 and +36 directions, +84 (byte), +88 and +100 more speeds}; r5 how it is now
//        {.., +8 its values, .., +24 the physics body, .., +36 what counts, .., +248 place, +260 and +272 directions, .., +360 its shape or 0}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820ABE40, body_movement_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBodySize = 144, kSkin = 0x8275DD10, kTwo = 0x820242D8, kWaitSeconds = 0x82022518;  // 0.3
    enum : uint32_t  // the kinds of the physics library's shapes that matter here
    {
        kSphere = 3,
        kCapsule = 7,
        kMovedShape = 12
    };
    constexpr uint32_t kOnGround = 1, kIsFree = 2;
    const uint32_t memory = ctx.r3.u32, result = ctx.r4.u32, now = ctx.r5.u32, speed = result + 12, own = memory + 8;
    GuestFrame frame(ctx, base, 240);

    // Begin with: it looks as before and doesn't move
    Store32(result, 0);
    Copy(result + 36, now + 272, 12);
    Copy(result + 24, now + 260, 12);
    Copy(speed, kZeroVector, 12);
    Store32(result + 4, 0);
    Store8(result + 8, 0);
    Store8(result + 84, 0);
    Copy(result + 88, kZeroVector, 12);
    Copy(result + 100, kZeroVector, 12);
    if (const uint32_t left = Load8(memory + 3); left != 0)
        Store8(memory + 3, left - 1);

    switch (Load8(memory + 2))
    {
    case 1:
        Call(ctx, base, walking_step, own, result, now);
        break;
    case 2:
        Call(ctx, base, held_object_sway_update, own, result, now);
        break;
    case 3:
        Call(ctx, base, body_step_on_ground, own, result, now);
        break;
    case 4:
    case 5:
        Call(ctx, base, motion_record_extrapolate, own, result, now);
        break;
    case 6:
    {
        const double ticks = double(float(Short(TlsSlot(ctx, kGameTime) + 4)));
        Store8(memory + 3, uint32_t(objects::TruncateToInt32(Single(ticks * Real(kWaitSeconds) + Real(kHalf)))));
        Call(ctx, base, body_find_smooth_way, own, result, now);
        break;
    }
    default:
        break;
    }
    Call(ctx, base, movement_choose_direction, memory, result, now);

    // Its shape is about to change (for example it stands up): is there room for the new one?
    if (const uint32_t shape = Load32(now + 360); shape != 0)
    {
        const uint32_t body = Element(Load32(kPhysicsBodies), Load32(now + 24), kBodySize), kind = Load32(shape + 12);
        const auto IsFree = [&] {
            if (Load32(Load32(Load32(body + 32) + 64) + 16) == shape)
                return true;  // it has it already
            if (kind != kCapsule)
                return kind == kSphere || (kind == kMovedShape && Load32(Load32(shape + 24) + 12) == kSphere);
            // Test with one that is a bit thinner, so that touching a wall doesn't count
            const uint32_t place = frame.Address(32), thinner = frame.Address(96);
            const double least = Real(kSkin), less = Single(least * Real(kTwo)), width = Single(Real(shape + 16) - less);
            ctx.f1.f64 = width > least ? width : least;
            Call(ctx, base, physics_capsule_construct, thinner, shape + 32, shape + 48);
            Call(ctx, base, body_part_get_place, body, 0u, place);
            StoreFloat(place + 48, Single(less * Real(kHalf) + Real(place + 48)));
            return !True(Call(ctx, base, physics_shape_touches_anything, thinner, Load32(now + 24), place, Load32(now + 36)));
        };
        const bool isFree = IsFree();
        Store32(result, isFree ? Load32(result) | kIsFree : Load32(result) & ~kIsFree);
    }

    // Some kinds are moved here, not by the physics library
    if ((Load32(Load32(now + 8)) >> 5 & 1) != 0)
    {
        const uint32_t place = frame.Address(16);
        Call(ctx, base, object_set_velocities_and_wake, Load32(memory + 4), speed, 0u);
        const uint32_t object = Load32(memory + 4);
        const double tick = Real(TlsSlot(ctx, kGameTime) + 8);
        Store8(frame.Address(7), 0);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(speed + i) * tick + Real(now + 248 + i)));
        Call(ctx, base, object_set_place, object, place, 0u, 0u, 0u, 0u, 1u, 0u);
        Call(ctx, base, object_family_wake, object);
    }
    const uint32_t bits = Load16(memory);
    Store16(memory, (Load32(result) & kOnGround) != 0 ? bits | 1 : bits & ~1u);
    return ctx.r3.u32;
})
