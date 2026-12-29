// Vehicles: the state in which the physics finds a vehicle, its kinds, and the forces that move it. Also pushing a stuck creature out of the
// ground, how much further each difficulty reaches, and telling other consoles about damage.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DC560, animation_get_wanted_place);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820F1968, schedule_work_set);
H3_GAME_FUNCTION(820F1B10, physics_body_get_mass);
H3_GAME_FUNCTION(820F1CC8, vehicle_fly_update);  // plane_step
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(820F2FC0, real_matrix3x3_transpose);
H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);
H3_GAME_FUNCTION(820F30F8, object_update_shared_reference_flag);
H3_GAME_FUNCTION(820F3368, vehicle_make_dust_below_jets);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(821084B8, object_get_scaled_timer_seconds);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(82250C48, group_set_bounds);
H3_GAME_FUNCTION(822554F8, body_push_up_step_by_step);
H3_GAME_FUNCTION(8236FB80, tank_update_tracks);  // walk_animation_update
H3_GAME_FUNCTION(82370690, car_update);  // jeep_step
H3_GAME_FUNCTION(823714E8, scout_step);
H3_GAME_FUNCTION(82372498, object_make_jet_ground_effects);
H3_GAME_FUNCTION(82372B80, fighter_update);  // fighter_step
H3_GAME_FUNCTION(82374528, walker_step);  // mantis_step
H3_GAME_FUNCTION(82375370, guardian_step);
H3_GAME_FUNCTION(82375B18, vtol_step);
H3_GAME_FUNCTION(82377030, byte_quads_average);
H3_GAME_FUNCTION(82377818, chopper_update);  // chopper_step
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);
H3_GAME_FUNCTION(8240AAC0, object_get_own_shared_thing);
H3_GAME_FUNCTION(82577FE8, vehicle_get_friction_point_update_period);
H3_GAME_FUNCTION(82578140, vehicle_apply_points);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8263B708, havok_body_wake);
H3_GAME_FUNCTION(8264B350, havok_shape_phantom_set_transform);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    // What the physics of a vehicle works with: {object, +4 its tag's part, +8 matrix, +60 inertia, +96 middle, +108 mass, +116 up, +132 (bool)
    // engine runs, +136 and +140 how many points touch something, +144 points that hover, 172 bytes each, +2896 points of wheels, 236 bytes each}
    constexpr uint32_t kHoverPoints = 144, kHoverPointSize = 172, kWheelPoints = 2896, kWheelPointSize = 236;
    constexpr uint32_t kHoverCount = 60, kWheelCount = 72, kPointTagSize = 76;  // in the tag's part, at +904 of the tag

    constexpr uint32_t kBodySize = 144, kPartSize = 72;
    uint32_t BodyAt(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, kBodySize); }
    uint32_t PartAt(uint32_t body, uint32_t part) { return Load32(body + 32) + part * kPartSize; }
    int32_t MainPart(uint32_t body)
    {
        const int32_t part = int8_t(Load8(body + 12));
        return part >= 0 && part < int32_t(Load32(body + 36)) ? part : -1;
    }

    // Calls a function whose answer is a fraction
    template <typename Function, typename... Arguments>
    double CallFloat(PPCContext& ctx, uint8_t* base, Function& function, Arguments... arguments)
    {
        Call(ctx, base, function, arguments...);
        return ctx.f1.f64;
    }
}

// Moves a creature that is stuck in something up, step by step, until it is free. Up to eleven steps.
//   In:  r3 creature
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820EE690, biped_push_out_of_ground, {
    constexpr uint32_t kMotion = 1216, kStuck = 6, kStepsSoFar = 108, kPushSpeed = 0x8202B10C, kMostSteps = 11;
    const uint32_t creature = ctx.r3.u32, data = Data(ctx, creature), tag = TagData(Load32(data)), motion = data + kMotion + 8;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t steps = frame.Address(0);
    const auto TryToFree = [&] {
        // Only while it is in that state, and only once in a while
        if (Load8(data + kMotion + 2) != kStuck || !True(Call(ctx, base, object_get_scaled_timer_seconds, creature, steps)))
            return false;
        const uint32_t handle = Load32(data + 160);
        if (handle == kNone)
            return false;
        const uint32_t body = BodyAt(handle);
        ctx.r3.u64 = body;
        const int32_t part = MainPart(body);
        if (part == -1)
            return false;
        // So far in one tick, 0.15 in a second
        ctx.f1.f64 = Single(Real(TlsSlot(ctx, kGameTime) + 8) * Real(kPushSpeed));
        if (!True(Call(ctx, base, body_push_up_step_by_step, body, uint32_t(part), kMostSteps, Load32(tag + 956) + 32, 0u,
            Load32(motion + kStepsSoFar), steps))) return false;
        // It is free, or nearer to it: the body begins anew there
        Store32(motion + kStepsSoFar, Load32(steps));
        Store32(motion, Load32(motion) & ~0x30u);
        Call(ctx, base, object_restart_body, creature, 0u);
        StoreFloat(data + 880, Real(kZero));
        return true;
    };
    // Note that it didn't work
    if (!TryToFree())
        Store32(data + 372, Load32(data + 372) | 0x400000);
    return ctx.r3.u32;
})

// Gives the number that belongs to one of ten steps, from a quarter to three times as much. Settings of a player, such as their speed, are such
// steps.
//   In:  r3 where the step is, a byte
//   Out: f1 = how many times as much; 1 for steps that don't exist
// (name unconfirmed)
H3_REPLACE_FLOAT(820F0660, multiplier_step_get_value, {
    constexpr uint32_t kValues[] = {0x82033BC0, 0x82022DC0, 0x82022B14, 0x820265BC, kOne,        // 0.25, 0.5, 0.75, 0.9, 1
                                    0x820224F4, 0x8202B210, 0x82026484, 0x820242D8, 0x820242D4};  // 1.1, 1.25, 1.5, 2, 3
    const uint32_t step = Load8(ctx.r3.u32) - 1u;
    return Real(step < 10 ? kValues[step] : kOne);
})

// Collects what the physics has to know of a vehicle for this tick: its place, its mass, and where the points are at which it hovers or touches the
// ground with its wheels.
//   In:  r3 where to put it; r4 vehicle; r5 (bool) its engine runs
//   Out: r3 (bool) it can move
// (name unconfirmed)
H3_REPLACE_INT(820F1308, vehicle_physics_begin, {
    constexpr uint32_t kLastChecked = 1276, kMovedByOthers = 2, kNeedsEngine = 4, kBreaks = 5;  // .., bits of a wheel
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, engineRuns = ctx.r5.u32;
    const uint32_t data = Data(ctx, vehicle), physics = TagData(Load32(data)) + 904, clock = TlsSlot(ctx, kGameTime);
    GuestFrame frame(ctx, base, 400);
    ppc::FlushModeOff flushModeOff(ctx);

    // The ground under the wheels isn't looked at in every tick. The work is spread over the ticks between
    const double seconds = CallFloat(ctx, base, vehicle_get_friction_point_update_period, vehicle);
    const uint32_t period = uint32_t(objects::TruncateToInt32(Single(seconds * double(float(Short(clock + 4))) + Real(kHalf))));
    ctx.f1.f64 = double(float(int32_t(Load32(physics + kWheelCount))));
    const uint32_t turn = Call(ctx, base, schedule_work_set, vehicle, period);
    const uint32_t lastChecked = Load32(data + kLastChecked), now = Load32(clock + 12);
    const bool isLate = lastChecked == kNone || int32_t(now - lastChecked) >= int32_t(period);
    const bool isItsTurn = turn != kNone && (period == 0 ? now + turn == 0 : int32_t(now + turn) % int32_t(period) == 0);
    Store8(state + 134, isLate || isItsTurn ? 1 : 0);

    const uint32_t handle = Load32(data + 160);
    if (handle == kNone)
        return 0;
    const uint32_t body = BodyAt(handle);
    if ((Load32(physics) & 1) != 0 || int32_t(Load32(body + 36)) <= 0)
        return 0;
    const uint32_t part = PartAt(body, 0);
    if ((Load8(part + 68) & kMovedByOthers) != 0)
        return 0;

    // Three rows of the inertia; in the physics each has a fourth number
    const uint32_t movement = Load32(part + 64) + 160, rows = frame.Address(16);
    CallMethod(ctx, base, movement, 16, rows);
    for (uint32_t row = 0; row < 3; ++row)
        Copy(state + 60 + row * 12, rows + row * 16, 12);
    Call(ctx, base, body_get_center, body, 0u, state + 96);
    Store32(state, vehicle);
    Store32(state + 4, physics);
    const double mass = CallFloat(ctx, base, physics_body_get_mass, body, 0u);
    const uint32_t matrix = state + 8;
    StoreFloat(state + 108, mass);
    StoreFloat(state + 112, Real(kZero));
    Store8(state + 132, engineRuns);
    Store8(state + 133, 0);
    Store32(state + 136, 0);
    Store32(state + 140, 0);
    Call(ctx, base, object_get_world_matrix, vehicle, matrix);
    StoreFloat(state + 128, Real(kZero));
    Copy(state + 116, data + 496, 12);
    Call(ctx, base, memory_fill, state + kHoverPoints, 0u, Load32(physics + kHoverCount) * kHoverPointSize);
    Call(ctx, base, memory_fill, state + kWheelPoints, 0u, Load32(physics + kWheelCount) * kWheelPointSize);
    const uint32_t regions = Data(ctx, vehicle) + uint32_t(Short(Data(ctx, vehicle) + 320));

    // Each point has a marker of the model: {bone, .., +44 place at the bone, .., +96 place in the world, ..}
    const uint32_t marker = frame.Address(64);
    const auto BeginPoint = [&](uint32_t point, uint32_t pointTag) {
        Call(ctx, base, object_markers_get, vehicle, Load32(pointTag), marker, 1u, 0u);
        Store32(point + 128, kNone);  // it touches nothing yet
        Call(ctx, base, memory_copy, point, matrix, 52u);
        Copy(point + 52, marker + 96, 12);
    };
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(physics + kHoverCount)); ++i)
    {
        const uint32_t point = state + kHoverPoints + i * kHoverPointSize;
        BeginPoint(point, Load32(physics + 64) + i * kPointTagSize);
        Copy(point + 136, marker + 44, 12);
        Store8(point + 133, Load16(marker) == 0 ? 1 : 0);
    }
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(physics + kWheelCount)); ++i)
    {
        const uint32_t point = state + kWheelPoints + i * kWheelPointSize, pointTag = Load32(physics + 76) + i * kPointTagSize;
        BeginPoint(point, pointTag);
        Store8(point + 134, (Load32(pointTag + 4) >> kNeedsEngine & 1) != 0 && Load8(state + 132) != 0 ? 1 : 0);
        StoreFloat(point + 140, Real(pointTag + 12));
        if ((Load32(pointTag + 4) >> kBreaks & 1) == 0)
            continue;
        // A wheel can be damaged so much that it doesn't work any more
        const uint32_t region = Load32(pointTag + 72);
        if (region != kNone && int8_t(Load8(regions + region * 8 + 1)) >= Short(pointTag + 66))
            Store8(point + 199, 1);
    }

    // The physics keeps two helpers for a vehicle, which have to follow it
    if (Load32(body + 132) != 0)
    {
        const uint32_t physicsMatrix = frame.Address(208);
        Call(ctx, base, placed_thing_get_transform, physicsMatrix, matrix);
        Call(ctx, base, havok_shape_phantom_set_transform, Load32(body + 132), physicsMatrix);
    }
    const uint32_t box = frame.Address(176);
    if (True(Call(ctx, base, animation_get_wanted_place, physics, box)))
        Call(ctx, base, group_set_bounds, body, matrix, box);
    return 1;
})

// Moves a vehicle by one tick, the way of its kind.
//   In:  r3 what the driver wants and how fast it goes; r4 vehicle; r5 its state for the physics, see vehicle_physics_begin; r6 and f1 are passed on
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(820F1B88, vehicle_step, {
    enum : uint32_t { kTank, kJeep, kPlane, kScout, kFighter, kTurret, kMantis, kVtol, kChopper, kGuardian };
    const uint32_t control = ctx.r3.u32, vehicle = ctx.r4.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Each kind has its own way: tracks, wheels, wings, legs
    switch (Call(ctx, base, vehicle_get_physics_type, vehicle))
    {
    case kTank:
        Call(ctx, base, tank_update_tracks, control, vehicle, state);
        break;
    case kJeep:
        Call(ctx, base, car_update, control, vehicle, state);
        break;
    case kPlane:
        Call(ctx, base, vehicle_fly_update, control, vehicle, state);
        break;
    case kScout:
        Call(ctx, base, scout_step, control, vehicle, state);
        break;
    case kFighter:
        Call(ctx, base, fighter_update, control, vehicle, state);
        break;
    case kMantis:
        Call(ctx, base, walker_step, control, vehicle);
        break;
    case kVtol:
        Call(ctx, base, vtol_step, control, vehicle, state);
        break;
    case kChopper:
        Call(ctx, base, chopper_update, control, vehicle, state);
        break;
    case kGuardian:
        Call(ctx, base, guardian_step, control, vehicle, state);
        break;
    // Kinds that have nothing to move
    default:
        break;  // a turret stays where it is
    }
    // Whatever it was: tell the others about it
    return Call(ctx, base, object_update_shared_reference_flag, vehicle, state);
})

// Gives a vehicle its new speed. The forces of its wheels and hovering points come together with those of its engine; brakes work against the
// movement, but never too strongly. If it stands on something that moves, all this counts from there.
//   In:  r3 vehicle; r4 its state for the physics; r6 (bool) the engine's forces don't count while enough points touch the ground; r7 the engine's
//        force, or 0; r8 how it turns the vehicle, or 0; r9 passed on; f1 how strongly it brakes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F2778, vehicle_apply_forces, {
    constexpr uint32_t kHoverPointsInTag = 964, kWheelPointsInTag = 976, kMinusOne = 0x82032938, kMovedByKeys = 7;
    constexpr uint32_t kMostBrakeSquared = 0x82058BC0, kMostBrake = 0x82021648;          // 270 * 270; 270
    constexpr uint32_t kMostTurnBrakeSquared = 0x82058BBC, kMostTurnBrake = 0x8202164C;  // 18 * 18; 18
    const uint32_t vehicle = ctx.r3.u32, state = ctx.r4.u32, onlyInAir = ctx.r6.u32, engineForce = ctx.r7.u32, engineTurn = ctx.r8.u32;
    const uint32_t onePlace = ctx.r9.u32, data = Data(ctx, vehicle), tag = TagData(Load32(data)), body = BodyAt(Load32(data + 160));
    const int32_t part = MainPart(body);
    const double tick = Real(TlsSlot(ctx, kGameTime) + 8), wantedBrake = ctx.f1.f64;
    GuestFrame frame(ctx, base, 496);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    const auto AddVectors = [](const Vector& a, const Vector& b) { return Vector{Single(a.x + b.x), Single(a.y + b.y), Single(a.z + b.z)}; };
    const auto Subtract = [](const Vector& a, const Vector& b) { return Vector{Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; };
    const auto AddTimes = [](const Vector& a, double times, const Vector& b) {
        return Vector{Single(a.x * times + b.x), Single(a.y * times + b.y), Single(a.z * times + b.z)};
    };

    // The forces of the points. Brakes only work if these say so
    const uint32_t forceAt = frame.Address(0), turnAt = frame.Address(32);
    const double brake = True(Call(ctx, base, vehicle_apply_points, state, onlyInAir, forceAt, turnAt, onePlace)) ? wantedBrake : zero;

    // Do enough of the points touch something?
    int32_t wheels = 0;
    for (int32_t i = 0; i < int32_t(Load32(tag + kWheelPointsInTag)); ++i)
        wheels += Load8(state + kWheelPoints + uint32_t(i) * kWheelPointSize + 132) != 0 ? 1 : 0;
    int32_t hovering = 0;
    for (int32_t i = 0; i < int32_t(Load32(tag + kHoverPointsInTag)); ++i)
        hovering += Real(state + kHoverPoints + uint32_t(i) * kHoverPointSize + 160) != zero ? 1 : 0;
    const int32_t wheelsTouching = int32_t(Load32(state + 140)), hoverTouching = int32_t(Load32(state + 136));
    const bool isOnGround = (wheelsTouching != 0 && wheelsTouching >= wheels) || (hoverTouching != 0 && hoverTouching >= hovering);
    const bool engineCounts = !isOnGround || !True(onlyInAir);
    Vector force = ReadVector(forceAt);
    if (engineForce != 0 && engineCounts)
        force = AddVectors(ReadVector(engineForce), force);
    if (engineTurn != 0 && engineCounts)
        WriteVector(turnAt, AddVectors(ReadVector(engineTurn), ReadVector(turnAt)));

    // How fast it is now, compared with what it stands on
    const uint32_t speedAt = frame.Address(48), spinAt = frame.Address(0), groundSpeedAt = frame.Address(16), groundSpinAt = frame.Address(104);
    Call(ctx, base, object_get_velocities, vehicle, speedAt, spinAt);
    const bool isCarried = True(Call(ctx, base, object_early_mover_transform_point, vehicle, state + 48, groundSpeedAt, groundSpinAt, 1u,
        0u));
    const Vector groundSpin = ReadVector(groundSpinAt), groundSpeed = ReadVector(groundSpeedAt);
    Vector speed = ReadVector(speedAt), spin = ReadVector(spinAt);
    if (isCarried)
    {
        speed = Subtract(speed, groundSpeed);
        spin = Subtract(spin, groundSpin);
    }

    // How easily it turns, in the directions of the world instead of its own
    const double perMass = Single(Real(kOne) / Real(state + 108));
    const Vector push{Single(force.x * perMass), Single(force.y * perMass), Single(force.z * perMass)};
    const uint32_t movement = Load32(Load32(body + 32) + 64) + 160, rows = frame.Address(128), inertia = frame.Address(64);
    CallMethod(ctx, base, movement, 32, rows);
    for (uint32_t row = 0; row < 3; ++row)
        Copy(inertia + row * 12, rows + row * 16, 12);
    const uint32_t rotation = frame.Address(192), spinChangeAt = frame.Address(16);
    Copy(rotation, state + 12, 36);
    Call(ctx, base, matrix3x3_multiply, rotation, inertia, inertia);
    const uint32_t back = Call(ctx, base, real_matrix3x3_transpose, rotation, rotation);
    Call(ctx, base, matrix3x3_multiply, inertia, back, inertia);
    Call(ctx, base, matrix3x3_transform_vector, inertia, turnAt, spinChangeAt);
    spin = AddTimes(ReadVector(spinChangeAt), tick, spin);
    speed = AddTimes(push, tick, speed);

    if (brake > zero)
    {
        // Against the movement along the ground, and against turning around the axis upwards
        const double strength = Single(Single(Real(kMinusOne) / tick) * brake);
        double alongX = Single(strength * speed.x), alongY = Single(speed.y * strength);
        if (const double squared = Single(alongY * alongY + Single(alongX * alongX)); squared > Real(kMostBrakeSquared))
        {
            const double scale = Single(Real(kMostBrake) / Single(std::sqrt(squared)));
            alongX = Single(scale * alongX);
            alongY = Single(alongY * scale);
        }
        double around = Single(spin.z * strength);
        const double aroundY = Single(spin.y * strength), aroundX = Single(spin.x * strength);
        const double squared = Single(aroundX * aroundX + Single(around * around + Single(aroundY * aroundY)));
        if (squared > Real(kMostTurnBrakeSquared))
            around = Single(Single(Real(kMostTurnBrake) / Single(std::sqrt(squared))) * around);
        const double nothing = Single(tick * zero);
        spin = {Single(nothing + spin.x), Single(nothing + spin.y), Single(around * tick + spin.z)};
        speed = {Single(alongX * tick + speed.x), Single(alongY * tick + speed.y), Single(nothing + speed.z)};
    }
    if (isCarried)
    {
        spin = AddVectors(groundSpin, spin);
        speed = AddVectors(groundSpeed, speed);
    }
    WriteVector(spinAt, spin);

    if (part != -1)
    {
        const uint32_t motion = Load32(PartAt(body, uint32_t(part)) + 64);
        if (Load8(motion + 168) != kMovedByKeys)
        {
            // The physics' vectors have four numbers and stand at multiples of 16
            const uint32_t newSpeed = frame.Address(176);
            WriteVector(newSpeed, speed);
            StoreFloat(newSpeed + 12, zero);
            Call(ctx, base, havok_body_wake, motion);
            CallMethod(ctx, base, motion + 160, 60, newSpeed);
        }
        Call(ctx, base, body_part_push, body, uint32_t(part), spinAt);
    }

    // One bit for each wheel that is in the air or blocked
    Store16(data + 1104, 0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Load32(state + 4) + kWheelCount)); ++i)
    {
        if (i >= 0x10000)
            break;
        const uint32_t point = state + kWheelPoints + i * kWheelPointSize + 132, bit = ShiftBit(i), bits = Load16(data + 1104);
        const bool rolls = Load8(point + 1) == 0 && Load8(point) != 0;
        Store16(data + 1104, rolls ? bits & ~bit : bits | bit);
    }
    return ctx.r3.u32;
})

// Lets a vehicle with jets blow dust from the ground, the stronger the faster it goes.
//   In:  r3 what the driver wants and how fast it goes {speed, .., +8 speed of turning or sideways, ..}; r4 vehicle; f1 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F31E0, vehicle_make_ground_effects, {
    enum : uint32_t { kPlane = 2, kScout = 3, kVtol = 7 };
    const uint32_t control = ctx.r3.u32, vehicle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    // Only what has jets
    switch (Call(ctx, base, vehicle_get_physics_type, vehicle))
    {
    case kPlane:
    {
        // Both as a part of the most that this plane can do, 0 to 1
        const uint32_t settings = Load32(TagData(Load32(Data(ctx, vehicle))) + 812);
        const auto Part = [&](uint32_t value, uint32_t most) {
            const double limit = Real(most);
            const double part = limit > Real(kAlmostNothing) ? Single(Real(value) / limit) : zero;
            if (!(part > zero))
                return zero;
            return part < Real(kOne) ? part : Real(kOne);
        };
        ctx.f1.f64 = Part(control + 8, settings + 32);
        ctx.f2.f64 = Part(control, settings);
        Call(ctx, base, vehicle_make_dust_below_jets, vehicle);
        break;
    }
    case kScout:
        Call(ctx, base, object_make_jet_ground_effects, vehicle);
        break;
    case kVtol:
    {
        // The larger one of both values, whatever direction it goes
        const uint32_t first = frame.Address(0), second = frame.Address(4);
        Call(ctx, base, byte_quads_average, control, first, second);
        ctx.f1.f64 = Real(first) > Real(second) ? Real(first) : Real(second);
        ctx.f2.f64 = zero;
        Call(ctx, base, vehicle_make_dust_below_jets, vehicle);
        break;
    }
    default:
        break;
    }
    return ctx.r3.u32;
})

// The host of a game tells the other consoles that an object got damage, so that these show it too: sparks, blood, and the push that it gets.
//   In:  r3 object; r4 the damage {kind, +4 bits, +8 effect, +12 player, +16 who did it, .., +24 direction, +36 place, +48 to +80 how much ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F6098, damage_send_to_consoles, {
    constexpr uint32_t kCreatures = 0x1003, kDevices = 0x400;  // what this console does in the game; kinds of objects
    constexpr uint32_t kEventKind = 2, kAnyConsole = kNone, kMessageSize = 80, kSender = 0x82808C20;
    constexpr uint32_t kFarthest = 0x82024448, kTwo = 0x820242D8, kThree = 0x820242D4, kSixteen = 0x82022BA0;  // 25, 2, 3, 16
    const uint32_t object = ctx.r3.u32, damage = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    ppc::FlushModeOff flushModeOff(ctx);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kHost || True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;
    const double zero = Real(kZero), nothing = Real(kAlmostNothing);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12), kind = ShiftBit(Load8(entry + 3));
    const uint32_t effect = Load32(damage + 8), effectTag = TagData(effect), objectTag = TagData(Load32(data));

    // Is there something to see?
    const auto IsImportant = [&] {
        const bool isCreature = (kind & kCreatures) != 0;
        if (!isCreature && (kind & kDevices) == 0)
            return false;
        if (Single(Real(effectTag + 64) * Real(objectTag + 20)) > nothing)
            return true;
        if (!isCreature)
            return false;
        const bool isDead = (Load32(data + 276) >> 2 & 1) != 0;
        if ((!isDead || (Load32(damage + 4) & 1) != 0) && (Real(damage + 64) > zero || Real(damage + 68) > zero))
            return true;
        const uint32_t player = Load32(data + 380), by = Load32(damage + 12);
        return player != kNone && by != kNone && by != player;
    };
    if (!IsImportant() || Call(ctx, base, object_get_own_shared_thing, object, 0u) == kNone)
        return ctx.r3.u32;

    // Whom it is about: the object, and who did it, if they still exist
    const uint32_t about = frame.Address(0), by = Load32(damage + 16);
    Store32(about, object);
    Store32(about + 4, by != kNone && Call(ctx, base, object_try_and_get_and_verify_type, by, kNone) != 0 ? by : kNone);

    const uint32_t message = frame.Address(32), origin = frame.Address(8);
    for (uint32_t i = 0; i < kMessageSize; i += 8)
        Store64(message + i, 0);
    Store32(message, effect);
    Store16(message + 8, Load32(damage + 12));
    Copy(message + 12, damage + 24, 12);
    if (CallFloat(ctx, base, vector3d_normalize, message + 12) > nothing)
        Store8(message + 10, 1);  // it has a direction

    // The place, as a direction from the object and how far
    Call(ctx, base, object_get_origin, object, origin);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(message + 28 + i, Single(Real(damage + 36 + i) - Real(origin + i)));
    const double distance = CallFloat(ctx, base, vector3d_normalize, message + 28);
    StoreFloat(message + 40, distance);
    if (!(std::fabs(distance) < nothing))
    {
        if (!(distance > zero))
            StoreFloat(message + 40, zero);
        else if (!(distance < Real(kFarthest)))
            StoreFloat(message + 40, Real(kFarthest));
        Store8(message + 24, 1);
    }
    const auto StoreLimited = [&](uint32_t to, uint32_t from, uint32_t most) {
        const double value = Real(from);
        StoreFloat(message + to, !(value > zero) ? zero : value < Real(most) ? value : Real(most));
    };
    StoreLimited(44, damage + 48, kTwo);
    StoreLimited(48, damage + 52, kTwo);
    Store32(message + 52, Load32(damage + 4));
    Store32(message + 68, Load32(damage + 76));
    StoreLimited(60, damage + 64, kSixteen);
    StoreLimited(56, damage + 68, kThree);
    Store16(message + 64, Load32(damage + 56));
    Store16(message + 66, Load16(damage + 60));
    Store8(message + 76, Load8(damage));
    Store32(message + 72, Load32(damage + 80));
    return Call(ctx, base, simulation_event_send, 0u, kEventKind, about, kAnyConsole, kMessageSize, message, Load32(kSender));
})
