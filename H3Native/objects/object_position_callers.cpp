// How fast an object moves and turns, and whether an animal or vehicle is stuck.
//
// While the physics engine (Havok) moves an object, it knows its velocity best; the game's own numbers are only put right
// at the end of the tick. So ask it, if nobody else is working with it just now.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(82320948, main_thread_heap3_mapped_unlocked);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    using h3::native::Call;
    using h3::native::GuestFrame;
}

// Gives how fast an object moves and turns.
//   In:  r3 object; r4 where to put the velocity, or 0; r5 where to put how it turns, or 0
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8209CB80, object_get_velocities, {
    const uint32_t object = ctx.r3.u32, velocity = ctx.r4.u32, turning = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // An object that is on another moves with that one: go up to the outermost
    uint32_t outermost = kNone;
    for (uint32_t at = object; at != kNone; at = Load32(Data(ctx, at) + 16))
        outermost = at;
    const uint32_t data = Data(ctx, outermost);
    const auto Give = [&](uint32_t itsVelocity, uint32_t itsTurning) {
        if (velocity != 0)
            Copy(velocity, itsVelocity, 12);
        if (turning != 0)
            Copy(turning, itsTurning, 12);
    };
    constexpr uint32_t kIsHeld = 0x200;
    if ((Load32(data + 172) & kIsHeld) != 0)
    {
        // It is held in its place
        Give(kZeroVector, kZeroVector);
        return ctx.r3.u32;
    }
    // May we ask the physics engine now, and does the object have a body there?
    if (const uint32_t handle = Load32(data + 160); True(Call(ctx, base, main_thread_heap3_mapped_unlocked)) && handle != kNone)
    {
        // Which part of the body is the main one? {+12 its number, +36 how many}
        const uint32_t body = Load32(Load32(kPhysicsBodies) + objects::kDataArrayElements) + (handle & 0xFFFF) * 144;
        const int32_t part = int32_t(Signed8(Load8(body + 12)));
        ctx.r3.u64 = body;
        if (part >= 0 && part < int32_t(Load32(body + 36)))
        {
            if (velocity != 0)
                Call(ctx, base, physics_body_part_get_velocity, body, uint32_t(part), velocity);
            if (turning != 0)
                Call(ctx, base, physics_body_part_get_angular_velocity, body, uint32_t(part), turning);
            return ctx.r3.u32;
        }
    }
    // Else the object's own data has both. (This is easy to forget for a body without a main part: a film once went wrong because of it)
    Give(data + 120, data + 132);
    return ctx.r3.u32;
})

// Counts for how many ticks a vehicle has gone the other way than its driver wants (or has some other trouble); 254 at most.
//   In:  r3 where the counter is; r4 vehicle {+96 forward, +392 flags, +496 how much gas, below 0 backwards}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82366A98, object_visible_turn_counter_update, {
    const uint32_t counter = ctx.r3.u32, vehicle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kHasTrouble = 2;
    const uint32_t data = Data(ctx, vehicle);
    const double zero = Real(kZero);
    bool counts = (Load32(data + 392) & kHasTrouble) != 0;
    ctx.r3.u64 = vehicle;
    if (!counts && Real(data + 496) != zero)
    {
        // The driver wants to go somewhere: how fast does it move, and in which direction?
        Call(ctx, base, object_get_velocities, vehicle, frame.Address(0), 0);
        Call(ctx, base, vector3d_normalize, frame.Address(0));
        if (ctx.f1.f64 > Real(kOne))
        {
            // How much of it goes forward? Below 0 is backwards
            double along = Single(Real(data + 104) * Real(frame.Address(8)));
            along = Single(Real(data + 100) * Real(frame.Address(4)) + along);
            along = Single(Real(data + 96) * Real(frame.Address(0)) + along);
            // Backwards, but it goes forward; or forward, but it goes backwards
            const double gas = Real(data + 496);
            counts = (gas < zero && along > zero) || (gas > zero && along < zero);
        }
    }
    Store8(counter, counts ? std::min(Load8(counter) + 1, 254) : 0);
    return ctx.r3.u32;
})
