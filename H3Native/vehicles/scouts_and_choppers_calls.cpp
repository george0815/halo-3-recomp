// Two vehicles of the Covenant: the Banshee, which flies (the "fighter"), and the chopper, whose one big wheel pulls it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820F26B0, quaternion_get_axis_angle);
H3_GAME_FUNCTION(820F2778, vehicle_apply_forces);
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(820F2FC0, real_matrix3x3_transpose);
H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82113F00, body_get_speed_at_point);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(823273C0, unit_or_owner_is_player);
H3_GAME_FUNCTION(8232ABD8, unit_melee_damage);
H3_GAME_FUNCTION(82366700, vector_toward_point_clamped);
H3_GAME_FUNCTION(82366800, vehicle_throttle_speed_get);
H3_GAME_FUNCTION(82366898, object_update_still_ticks);
H3_GAME_FUNCTION(82366998, object_get_still_fraction);
H3_GAME_FUNCTION(82366A98, object_visible_turn_counter_update);
H3_GAME_FUNCTION(82366BE8, vehicle_boost_goes_on);
H3_GAME_FUNCTION(82373D50, vehicle_trick_get_progress_curve);
H3_GAME_FUNCTION(82373DF0, object_set_team_for_all);
H3_GAME_FUNCTION(82373E80, vehicle_trick_in_progress);
H3_GAME_FUNCTION(82373F00, fighter_choose_trick);
H3_GAME_FUNCTION(82374058, vehicle_trick_get_turn);
H3_GAME_FUNCTION(82377618, speed_towards_goal);
H3_GAME_FUNCTION(82378A28, vehicle_move_by_boost);
H3_GAME_FUNCTION(82378AF8, chopper_damp_roll);
H3_GAME_FUNCTION(82394D68, gait_choose);
H3_GAME_FUNCTION(82394F98, vehicle_update_engine);
H3_GAME_FUNCTION(82577F38, value_step_toward_target);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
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
    constexpr uint32_t kForward = 0x8203AACC;                    // the vector (1, 0, 0)
    constexpr uint32_t kNearZero = 0x8203AA78;                   // 0.001
    constexpr uint32_t kFifth = 0x8203385C;                      // 0.2
    constexpr uint32_t kWheelSize = 236, kAxleSize = 172, kWheels = 2936, kAxles = 304;  // in a vehicle's state for the physics
    constexpr uint32_t kMarkerMatrix = 56, kMarkerPlace = kMarkerMatrix + 40;            // in the answer when a marker is looked up

    uint32_t Definition(uint32_t object) { return TagData(Load32(object)); }
    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }

    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    }
    double Power(PPCContext& ctx, uint8_t* base, double value, double exponent)
    {
        ctx.f1.f64 = value;
        ctx.f2.f64 = exponent;
        Call(ctx, base, game_pow);
        return Single(ctx.f1.f64);
    }

    // part / whole, or 0 if the whole is nearly nothing
    double Share(double part, double whole) { return std::fabs(whole) > Real(kNearZero) ? Single(part / whole) : 0.0; }
    double ToUnit(double value) { return !(value > 0.0) ? 0.0 : !(value < 1.0) ? 1.0 : value; }
    double Size(double value) { return value < 0.0 ? -value : value; }
    // Keeps a value between -limit and limit
    double Within(double value, double limit)
    {
        const double low = -limit;
        return !((value > low ? value : low) < limit) ? limit : value > low ? value : low;
    }
    double Sign(double value) { return value == 0.0 ? 0.0 : value < 0.0 ? -1.0 : 1.0; }

    // Three numbers that belong together
    struct Vector
    {
        double x, y, z;
        explicit Vector(double x, double y, double z) : x(x), y(y), z(z) {}
        explicit Vector(uint32_t at) : x(Real(at)), y(Real(at + 4)), z(Real(at + 8)) {}
        void Store(uint32_t at) const
        {
            StoreFloat(at, x);
            StoreFloat(at + 4, y);
            StoreFloat(at + 8, z);
        }
        Vector operator+(const Vector& other) const { return Vector(Single(x + other.x), Single(y + other.y), Single(z + other.z)); }
        Vector operator-(const Vector& other) const { return Vector(Single(x - other.x), Single(y - other.y), Single(z - other.z)); }
        Vector operator*(double by) const { return Vector(Single(x * by), Single(y * by), Single(z * by)); }
    };
    // How far a goes along b. The original adds the three products in this order
    double Along(const Vector& a, const Vector& b) { return Single(a.z * b.z + Single(a.x * b.x + Single(a.y * b.y))); }
    // The same in another order, which can change the last digit
    double AlongLastX(const Vector& a, const Vector& b) { return Single(a.x * b.x + Single(a.z * b.z + Single(a.y * b.y))); }
    // The vector at right angles to a and b
    Vector Cross(const Vector& a, const Vector& b)
    {
        return Vector(Single(a.y * b.z - Single(a.z * b.y)), Single(a.z * b.x - Single(a.x * b.z)), Single(a.x * b.y - Single(a.y * b.x)));
    }

    // How much faster the wheels turn in a gear. -1 is backwards, which has no number
    //   gears: {how many, +4 where}, 68 bytes each {.., +56 the number}
    double GearRatio(uint32_t gears, int32_t gear)
    {
        return gear < 0 || gear >= int32_t(Load32(gears)) ? 0.0 : Real(Load32(gears + 4) + uint32_t(gear) * 68 + 56);
    }

    // The part of a body that belongs to a bone of the model, or -1
    int32_t PartOfBody(uint32_t body)
    {
        const int32_t part = Byte(body + 12);
        return part < 0 || part >= int32_t(Load32(body + 36)) ? -1 : part;
    }

    // Each axle has a number: how strong the engine is now
    void NoteEnginePower(uint32_t physics, uint32_t data)
    {
        for (int32_t i = 0; i < int32_t(Load32(Load32(physics + 4) + 60)); ++i)
            StoreFloat(physics + kAxles + uint32_t(i) * kAxleSize, Real(data + 684));
    }
}

// Moves a Banshee (the kind "alien fighter") for one tick: how fast it should go to the front and to the side, how it leans into its turns,
// and the tricks in the air.
//   In:  r3 fighter: the Banshee's own data
//        r4 vehicle: the Banshee
//        r5 physics: its state for the physics
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82372B80, fighter_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSteepest = 0x82058BE4, kSlopeCurve = 0x82058BE0;            // 0.589 (34 degrees), 1.698
    constexpr uint32_t kLeanBack = 0x82058BDC, kOneByPi = 0x820008D4;               // -0.7, 0.318
    constexpr uint32_t kCanRoll = 4;
    constexpr uint32_t kRollLeft = 1, kRollRight = 2, kLoop = 3;
    // {.., +4 how much power it has now, +8 how fast it wants to go, +12 how it turns, +16 how fast to the side, +20 how hard it is held in
    // its way, +24 the trick, +25 ticks since it began}
    const uint32_t fighter = ctx.r3.u32, vehicle = ctx.r4.u32, physics = ctx.r5.u32;
    const uint32_t data = Data(ctx, vehicle), definition = Definition(data), settings = Load32(definition + 836);
    const uint32_t clock = TlsSlot(ctx, kGameTime);
    GuestFrame frame(ctx, base, 480);

    // After a trick it can't do the next one for a while
    if (int32_t(Load8(fighter + 25)) > ppc::Fctiwz(Single(Real(settings + 64) * double(Short(clock + 4)) + 0.5)))
        if (const uint32_t way = Call(ctx, base, fighter_choose_trick, vehicle); way != 0)
            Call(ctx, base, object_set_team_for_all, fighter, vehicle, way);

    // Uphill it is slower, downhill faster, and while it boosts faster still
    ctx.f2.f64 = Single(std::sqrt(Single(Real(data + 96) * Real(data + 96) + Single(Real(data + 100) * Real(data + 100)))));
    ctx.f1.f64 = Real(data + 104);
    Call(ctx, base, game_atan2);  // atan2
    const double pitch = Single(ctx.f1.f64);
    double boost = 1.0;
    if (Bit(Load16(data + 1096), 4))
    {
        Call(ctx, base, unit_get_boost, vehicle);
        boost = Single(ctx.f1.f64 * Single(Real(definition + 720) - 1.0) + 1.0);
    }
    double steep = Size(pitch);
    if (steep > 0.0 && !(steep < Real(kSteepest)))
        steep = Real(kSteepest);
    else if (!(steep > 0.0))
        steep = 0.0;
    const double slope = Single(Single(Single((pitch < 0.0 ? 1.0 : -1.0) * Real(settings + 96)) * steep) * Real(kSlopeCurve) + 1.0);
    const double fastest = Single(Single(Real(settings + 20) * slope) * boost);

    // How it is turned: as it flies, or as the trick wants it
    const uint32_t level = frame.Address(96), tricky = frame.Address(160);
    const bool inTrick = True(Call(ctx, base, vehicle_trick_get_turn, fighter, vehicle, physics, level, tricky));
    Store8(fighter + 25, std::min(uint32_t(Load8(fighter + 25)) + 1, 254u));

    const uint32_t speedAt = frame.Address(0), goalAt = frame.Address(16), pushAt = frame.Address(32);
    Call(ctx, base, object_get_velocities, vehicle, speedAt, goalAt);
    const double wanted = Real(fighter + 8);
    const Vector speed = Vector(speedAt) - Vector(TlsSlot(ctx, tls::kPhysicsConstants) + 12);
    speed.Store(speedAt);
    (Vector(data + 96) * Single(Single(wanted * slope) * boost)).Store(goalAt);
    const bool boosts = Bit(Load16(data + 1096), 4);

    // How much of its power it uses, forwards or backwards
    double share = 1.0;
    if (!boosts || inTrick || Bit(Load16(data + 1096), 3))
    {
        if (wanted > 0.0)
            share = Size(fastest) < Real(kNearZero) ? 0.0 : Single(wanted / fastest);
        else
        {
            const double back = Real(settings + 24);
            share = Size(back) < Real(kNearZero) ? 0.0 : Single(Single(-1.0 / back) * wanted);
        }
    }
    const double tick = Real(clock + 8), brake = Real(settings + 32);
    ctx.f1.f64 = Single(Real(settings + 28) * share);
    ctx.f2.f64 = Single(brake * share);
    ctx.f3.f64 = tick;
    Call(ctx, base, vector_toward_point_clamped, speedAt, goalAt, 0u, 0u, pushAt);
    const Vector left(level + 12);
    Vector push(pushAt);
    if (wanted == 0.0)
    {
        // Without gas: slow down, but not to the side
        const double sideways = Along(left, speed);
        Vector(Single(speed.x - Single(left.x * sideways)), Single(speed.y - Single(left.y * sideways)), 0.0).Store(speedAt);
        Call(ctx, base, vector3d_normalize, speedAt);
        if (ctx.f1.f64 != 0.0)
        {
            const double slower = -Single(Real(settings + 88) * Size(brake));
            push = Vector(pushAt) + Vector(speedAt) * slower;
        }
    }
    if (!(wanted > 0.0))
    {
        // Don't push so hard that it goes the other way
        const auto Stop = [](double change, double now) {
            const double after = Single(change + now);
            return (change > 0.0) == (after < 0.0) ? change : -now;
        };
        push = Vector(Stop(push.x, speed.x), Stop(push.y, speed.y), 0.0);
    }

    // To the side
    const uint32_t trick = fighter + 24;
    bool rolls = false;
    if (Call(ctx, base, vehicle_get_physics_type, vehicle) == kCanRoll
        && True(Call(ctx, base, vehicle_trick_in_progress, Data(ctx, vehicle) + 1112, vehicle))) rolls = uint32_t(Byte(trick)) == kRollLeft
        || uint32_t(Byte(trick)) == kRollRight;
    if (!boosts || rolls)
    {
        double strength = 1.0;
        if (rolls)
        {
            Call(ctx, base, vehicle_trick_get_progress_curve, fighter, vehicle);
            strength = Single(Single(Single(1.0 - ctx.f1.f64) * Real(settings + 84)) * boost);
        }
        const double side = Real(fighter + 16), fastestSide = Single(Real(settings + 20) * strength), goal = Single(strength * side);
        double part = 0.0;
        if (!(Size(fastestSide) < Real(kNearZero)))
            part = goal > 0.0 ? Single(Single(strength / fastestSide) * side)
                              : Single(Single(Single(-1.0 / fastestSide) * strength) * side);
        const double sideways = Along(left, speed), sideBrake = Real(settings + 48);
        (left * goal).Store(goalAt);
        (left * sideways).Store(pushAt);
        ctx.f1.f64 = Single(Real(settings + 44) * part);
        ctx.f2.f64 = Single(Single(part * strength) * sideBrake);
        ctx.f3.f64 = tick;
        Call(ctx, base, vector_toward_point_clamped, pushAt, goalAt, 0u, 0u, speedAt);
        const double already = Single(Along(left, push) * part);
        push = Vector(speedAt) + (push - left * already);
        if (side == 0.0)
        {
            // Nobody steers to the side: stop sliding there
            const double slower = Within(Single(Real(settings + 88) * sideBrake), Size(sideways));
            push = left * (sideways < 0.0 ? slower : -slower) + push;
        }
    }

    // The faster it is, the harder it is to push it from its way
    const double across = Single(std::sqrt(Single(speed.x * speed.x + Single(speed.y * speed.y))));
    const double most = Size(Real(fighter + 16)) > across ? Size(Real(fighter + 16)) : across;
    const double top = Size(wanted) > most ? Size(wanted) : most;
    const double slow = Real(settings + 80), fast = Real(settings + 76), over = Single(top - slow);
    double hold = !((over > 0.0 ? over : 0.0) < fast) ? fast : over > 0.0 ? over : 0.0;
    hold = Single(hold / Single(fast - slow));
    StoreFloat(fighter + 20, hold);
    hold = inTrick ? 1.0 : ToUnit(hold);
    StoreFloat(fighter + 20, hold);
    if (wanted == 0.0 && !inTrick)
        StoreFloat(fighter + 20, Single(Single(1.0 - ToUnit(speed.z) * Real(kFifth)) * hold));

    const double mass = Single(Real(physics + 108) * Real(data + 684));
    Vector(Single(mass * push.x), Single(push.y * mass), Single(mass * Single(push.z * Real(fighter + 20)))).Store(pushAt);

    // How it is turned now, and how it should be: {forward, left, up}
    const uint32_t now = level, goal = frame.Address(48), upAt = goal + 24;
    Copy(now, data + 96, 12);
    Cross(Vector(data + 108), Vector(data + 96)).Store(now + 12);
    Copy(now + 24, data + 108, 12);
    if (inTrick)
        Copy(goal, tricky, 36);
    else
    {
        Copy(goal, data + 400, 12);
        const Vector way(goal);
        const double down = -way.z;
        Vector(Single(way.x * down), Single(way.y * down), Single(down * way.z + 1.0)).Store(upAt);
        Call(ctx, base, vector3d_normalize, upAt);
        if (ctx.f1.f64 == 0.0)
            Copy(upAt, kForward, 12);
    }
    Vector forward(goal);
    Vector up(upAt);
    if (True(Call(ctx, base, unit_or_owner_is_player, vehicle)))
    {
        // For players the front is held a bit up or down
        const double angle = Real(settings + 60);
        const double cosine = Cosine(ctx, base, angle), sine = Sine(ctx, base, angle);
        const Vector oldForward = forward;
        forward = Vector(Single(sine * up.x + Single(oldForward.x * cosine)), Single(up.y * sine + Single(oldForward.y * cosine)),
            Single(cosine * oldForward.z + Single(up.z * sine)));
        up = Vector(Single(-oldForward.x * sine + Single(up.x * cosine)), Single(up.y * cosine + Single(-oldForward.y * sine)),
            Single(up.z * cosine + Single(-oldForward.z * sine)));
        forward.Store(goal);
        up.Store(upAt);
    }
    if (!inTrick || uint32_t(Byte(trick)) != kLoop)
    {
        // It leans to the side when it goes there, and into its turns: more if it is fast
        const auto Part = [](double value, double whole) { return whole < Real(kNearZero) ? 0.0 : Single(value / whole); };
        const double leanMost = Real(settings + 8);
        const double fastPart = Part(Size(wanted), Real(settings + 20)), sidePart = Part(Real(fighter + 16), Real(settings + 36));
        double turnPart = std::fabs(Part(Real(fighter + 12), leanMost));
        double curve = Single(speed.y * forward.x - Single(forward.y * speed.x));
        const double least = Single(turnPart * 2.0);
        if (Size(curve) < Real(kNearZero))
            curve = 0.0;
        else if (curve < 0.0)
        {
            const double nearer = Single(curve + least);
            curve = Single((nearer < 0.0 ? nearer : 0.0) - least);
        }
        else
        {
            const double nearer = Single(curve - least);
            curve = Single((nearer > 0.0 ? nearer : 0.0) + least);
        }
        if (fastPart > turnPart)
            turnPart = fastPart;
        double lean = Single(Single(sidePart * leanMost) * Real(kLeanBack));
        const double turnLean = Single(Single(Single(turnPart / fastest) * curve) * leanMost);
        // The larger one if both lean to the same side, else both together
        if (lean < 0.0)
            lean = turnLean < 0.0 ? (turnLean > lean ? lean : turnLean) : Single(lean + turnLean);
        else
            lean = turnLean < 0.0 ? Single(lean + turnLean) : turnLean > lean ? turnLean : lean;
        const double cosine = Cosine(ctx, base, lean), sine = Sine(ctx, base, lean);
        const Vector side = Cross(forward, up);
        up = Vector(Single(side.x * sine + Single(cosine * up.x)), Single(up.y * cosine + Single(side.y * sine)),
            Single(up.z * cosine + Single(side.z * sine)));
        up.Store(upAt);
    }
    Cross(up, forward).Store(goal + 12);

    // The turn that brings it from now to the goal, as an axis and an angle. That gives how fast it must turn
    const uint32_t difference = tricky, quaternion = frame.Address(144), angleAt = speedAt, axisAt = goalAt;
    Call(ctx, base, real_matrix3x3_transpose, now, now);
    Call(ctx, base, matrix3x3_multiply, goal, now, difference);
    Call(ctx, base, matrix3x3_to_quaternion, difference, quaternion);
    Call(ctx, base, quaternion_get_axis_angle, quaternion, angleAt, axisAt);
    const double turnFast = Real(settings + 16);
    const double turn = Single(Single(Real(angleAt) * turnFast) * Real(kOneByPi)), perSecond = Single(1.0 / Real(clock + 8));
    ((Vector(axisAt) * turn - Vector(data + 132)) * perSecond).Store(axisAt);
    // How hard that is depends on how its weight is spread
    Copy(now, physics + 12, 36);
    Call(ctx, base, matrix3x3_multiply, now, physics + 60, goal);
    const uint32_t turnedBack = Call(ctx, base, real_matrix3x3_transpose, now, now);  // that is `now`
    Call(ctx, base, matrix3x3_multiply, goal, turnedBack, goal);
    Call(ctx, base, matrix3x3_transform_vector, goal, axisAt, speedAt);
    (Vector(speedAt) * Single(Real(settings + 52) * Real(data + 684))).Store(speedAt);

    // The engine's sound follows how fast it turns: up quickly, down slowly
    constexpr uint32_t kUpLeast = 0x820334A8, kUpMost = 0x82022838, kDownLeast = 0x820226B4;  // 0.01, 0.05, 0.005
    const double before = Real(fighter + 4);
    const double turnsNow = Single(std::sqrt(Along(Vector(data + 132), Vector(data + 132))));
    const double difference2 = Single(Single(turnsNow / turnFast) - before);
    double step;
    if (Single(turnsNow / turnFast) > before)
    {
        const double room = Single(1.0 - before), speedUp = Single(Single(room * room) * Real(kFifth));
        step = !(speedUp > Real(kUpLeast)) ? Real(kUpLeast) : !(speedUp < Real(kUpMost)) ? Real(kUpMost) : speedUp;
        if (!(difference2 > step))
            step = difference2;
    }
    else
    {
        const double slowDown = Single(Single(before * before) * Real(kUpMost));
        step = -(slowDown > Real(kDownLeast) ? slowDown : Real(kDownLeast));
        if (difference2 > step)
            step = difference2;
    }
    StoreFloat(fighter + 4, Single(before + step));
    NoteEnginePower(physics, data);
    ctx.f1.f64 = 0.0;
    return Call(ctx, base, vehicle_apply_forces, vehicle, physics, 0u, 1u, pushAt, speedAt, 0u);
})

// Moves a chopper for one tick: its engine and gears, how its big wheel is turned and pulls it around, and how it leans.
//   In:  r3 the chopper's own data, r4 the chopper, r5 its state for the physics
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82377818, chopper_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kLowest = 0x820225CC, kHighest = 0x82032900;  // -20 and 20
    // {.., +4 turns of the engine, +8 speed, +12 gear, .., +40 the wheel, +44 how fast it turns, +48 how far it steers, +52 how far
    // it leans, +56 how long it stands still, +57 its boost}
    const uint32_t chopper = ctx.r3.u32, vehicle = ctx.r4.u32, physics = ctx.r5.u32;
    const uint32_t data = Data(ctx, vehicle), settings = Load32(Definition(data) + 884), engine = settings + 20;
    const double tick = Real(TlsSlot(ctx, kGameTime) + 8);
    GuestFrame frame(ctx, base, 496);

    // The engine, as in a car
    const double halfTurn = Single(Real(chopper + 48) * 0.5);
    const double cosine = Cosine(ctx, base, halfTurn), sine = Sine(ctx, base, halfTurn);
    Call(ctx, base, vehicle_throttle_speed_get, vehicle);
    const double wanted = ctx.f1.f64, power = Size(wanted);
    const uint32_t force = frame.Address(80), turning = frame.Address(64);
    Copy(force, kZeroVector, 12);
    Copy(turning, kZeroVector, 12);
    Call(ctx, base, object_visible_turn_counter_update, chopper + 57, vehicle);
    const uint32_t stops = Call(ctx, base, vehicle_boost_goes_on, chopper + 57, vehicle);
    ctx.f1.f64 = wanted;
    const uint32_t gear = Call(ctx, base, gait_choose, chopper, engine, 0u, stops, Load32(data + 664) != kNone ? 1u : 0u, 0u);
    ctx.f1.f64 = power;
    Call(ctx, base, vehicle_update_engine, vehicle, chopper, engine, 0u, gear, stops);
    const double wheelSpeed = True(stops) ? 0.0 : Single(Real(chopper + 4) * GearRatio(engine + 8, Byte(chopper + 12)));

    // A matrix that is turned around the axis pointing up, in the vehicle
    const uint32_t scratch = frame.Address(48);
    const auto Steer = [&](uint32_t matrix, uint32_t turn, double sineOfHalf) {
        StoreFloat(turn, 0.0);
        StoreFloat(turn + 4, 0.0);
        StoreFloat(turn + 8, sineOfHalf);
        StoreFloat(turn + 12, cosine);
        Call(ctx, base, matrix3x3_from_quaternion, matrix + 4, turn);
        Vector(0.0, 0.0, 0.0).Store(matrix + 40);
        StoreFloat(matrix, 1.0);
        Call(ctx, base, matrix4x3_multiply, physics + 8, matrix, matrix);
    };
    const auto WheelCount = [&] { return int32_t(Load32(Load32(physics + 4) + 72)); };
    for (int32_t i = 0; i < WheelCount(); ++i)
    {
        const uint32_t notes = Load32(Load32(Load32(physics + 4) + 76) + uint32_t(i) * 76 + 4);
        const uint32_t wheel = physics + kWheels + uint32_t(i) * kWheelSize, matrix = wheel - 40;
        StoreFloat(wheel + 108, wheelSpeed);
        if (True(stops))
            Store8(wheel + 95, 1);
        if (Bit(notes, 2))
            Steer(matrix, scratch, sine);
        else if (Bit(notes, 3))
            Steer(matrix, scratch, -sine);
        else
            Copy(matrix + 4, physics + 12, 36);
    }
    NoteEnginePower(physics, data);

    // The big wheel holds the chopper in its way: look how fast the place where it touches the ground slides to the side
    const uint32_t marker = frame.Address(160), speedAt = frame.Address(0), placeAt = frame.Address(16);
    const uint32_t groundSpeed = frame.Address(32), groundTurning = scratch;
    double slides = 0.0, turnsNow = 0.0;
    const bool hasMarker = int16_t(Call(ctx, base, object_markers_get, vehicle, Load32(settings + 60), marker, 1u, 0u)) != 0;
    const uint32_t body = Load32(data + 160) == kNone ? 0 : Load32(Load32(kPhysicsBodies) + 68) + uint32_t(Load16(data + 162)) * kBodySize;
    if (hasMarker && body != 0 && PartOfBody(body) != -1)
    {
        // How fast a place moves over the ground, which can move too (on a lift, for example)
        const auto SpeedOverGround = [&](uint32_t place, uint32_t groundAt) {
            const bool moves = True(Call(ctx, base, object_early_mover_transform_point, vehicle, place, groundSpeed, groundTurning, 1u,
                0u));
            return moves ? Vector(speedAt) - Vector(groundAt) : Vector(speedAt);
        };
        Copy(speedAt, kZeroVector, 12);
        Vector slide(speedAt);
        if (const int32_t count = WheelCount(); count > 0)
        {
            // The middle of all points on the ground
            Vector middle(kZeroVector);
            for (int32_t i = 0; i < count; ++i)
                middle = Vector(physics + 2948 + uint32_t(i) * kWheelSize) + middle;
            (middle * Single(1.0 / Single(double(count)))).Store(placeAt);
            Call(ctx, base, body_get_speed_at_point, body, uint32_t(PartOfBody(body)), speedAt, placeAt);
            slide = SpeedOverGround(placeAt, groundSpeed);
        }
        // How fast it turns around the wheel's axis. (Before this, the original also compares two directions, but doesn't use the answer)
        Call(ctx, base, object_get_velocities, vehicle, 0u, speedAt);
        Call(ctx, base, object_get_center_of_mass, vehicle, placeAt);
        turnsNow = AlongLastX(SpeedOverGround(placeAt, groundTurning), Vector(marker + kMarkerMatrix + 28));

        const uint32_t steered = frame.Address(96), markerPlace = marker + kMarkerPlace;
        Steer(steered, speedAt, sine);
        Call(ctx, base, body_get_speed_at_point, body, uint32_t(PartOfBody(body)), speedAt, markerPlace);
        const Vector markerSpeed = SpeedOverGround(markerPlace, groundSpeed);
        const Vector left(steered + 16), carLeft(physics + 24);
        slides = -AlongLastX(left, slide);
        double sideSpeed = AlongLastX(carLeft, markerSpeed);
        sideSpeed = !(sideSpeed > Real(kLowest)) ? Real(kLowest) : !(sideSpeed < Real(kHighest)) ? Real(kHighest) : sideSpeed;

        // Push the wheel back to the side, and turn the chopper with it
        ctx.f1.f64 = sideSpeed;
        ctx.f2.f64 = Real(settings + 68);
        ctx.f3.f64 = sideSpeed;
        ctx.f4.f64 = Real(settings + 72);
        ctx.f5.f64 = 0.0;
        ctx.f6.f64 = Real(settings + 76);
        Call(ctx, base, speed_towards_goal, 0u, 0u, 0u, 0u, 0u, 0u, groundSpeed);
        const double strength = Single(Single(Real(settings + 64) * Real(physics + 108)) * ctx.f1.f64);
        const Vector push = Vector(marker + kMarkerMatrix + 16) * strength, arm = Vector(markerPlace) - Vector(physics + 96);
        const Vector up(physics + 36);
        (Vector(force) + push).Store(force);
        const Vector torque = Cross(arm, push);
        (Vector(turning) + up * AlongLastX(up, torque)).Store(turning);
    }

    // How far it leans: by how fast it turns, and how fast it slides
    const uint32_t limits = groundSpeed;
    StoreFloat(limits, 1.0);
    StoreFloat(limits + 4, -1.0);
    const double turnMost = Real(settings + 88), slideMost = Size(Real(settings + 80)), nearZero = Real(kNearZero);
    double part = 0.0;
    if (Size(turnMost) > nearZero)
        part = Single(Within(Single((wheelSpeed < 0.0 ? -1.0 : 1.0) * turnsNow), turnMost) / turnMost);
    const double byTurn = Single(std::fabs(Power(ctx, base, std::fabs(part), Real(settings + 92))) * Sign(part));
    part = 0.0;
    if (slideMost > nearZero)
        part = Within(Single(slides / Real(settings + 80)), slideMost);
    const double bySlide = Single(std::fabs(Power(ctx, base, std::fabs(part), Real(settings + 84))) * Sign(part));
    const uint32_t lean = chopper + 52;
    ctx.f1.f64 = Size(byTurn) > Size(bySlide) ? byTurn : bySlide;
    ctx.f2.f64 = Real(settings + 100);
    ctx.f3.f64 = tick;
    Call(ctx, base, value_step_toward_target, lean, limits);

    // Wheels on the side to which it leans hold less
    for (int32_t i = 0; i < WheelCount(); ++i)
    {
        const uint32_t name = Load32(Load32(Load32(physics + 4) + 76) + uint32_t(i) * 76);
        Call(ctx, base, object_markers_get, vehicle, name, marker, 1u, 0u);
        if ((Real(marker + 48) < 0.0) != (Real(lean) < 0.0))
            continue;
        const double far = ToUnit(std::fabs(Real(lean))), less = Single(1.0 - Real(settings + 96));
        const uint32_t grip = physics + 3036 + uint32_t(i) * kWheelSize;
        StoreFloat(grip, Single(-(Single(less * Single(far * far)) * Real(grip) - Real(grip))));
    }

    // Move it
    Store8(physics + 133, Real(physics + 44) < 0.0 ? 1u : 0u);  // it lies on its head
    Call(ctx, base, object_get_still_fraction, chopper + 56, vehicle);
    Call(ctx, base, vehicle_apply_forces, vehicle, physics, 0u, 1u, force, turning, 0u);
    StoreFloat(chopper + 8, Real(physics + 112));
    bool touches = false;
    for (int32_t i = 0; i < WheelCount() && !touches; ++i)
        touches = Load8(physics + 3028 + uint32_t(i) * kWheelSize) != 0;
    if (!touches)
        Store8(chopper + 17, 0);
    ctx.f1.f64 = power;
    Call(ctx, base, object_update_still_ticks, chopper + 56, vehicle, 0u, stops);

    // The big wheel needs some time to turn faster or slower
    const double before = Real(chopper + 44), change = Single(wheelSpeed - before), most = Single(Real(settings + 104) * tick);
    StoreFloat(chopper + 44, change > most ? Single(most + before) : !(change < -most) ? wheelSpeed : Single(before - most));
    const double angle = Single(Real(chopper + 44) * tick + Real(chopper + 40));
    StoreFloat(chopper + 40, angle);
    double rest = 0.0;
    if (Real(settings + 56) > nearZero)
    {
        ctx.f1.f64 = angle;
        ctx.f2.f64 = Real(settings + 56);
        Call(ctx, base, game_fmod);
        rest = Single(ctx.f1.f64);
    }
    StoreFloat(chopper + 40, rest);
    if (rest < 0.0)
        StoreFloat(chopper + 40, Single(rest + Real(settings + 56)));
    Call(ctx, base, vehicle_move_by_boost, vehicle, physics);
    return Call(ctx, base, chopper_damp_roll, chopper, vehicle, physics);
})

// Gives one of the numbers by which a chopper's looks and sounds are driven, such as how its big wheel turns.
//   In:  r3 chopper: the chopper's own data, see chopper_update
//        r4 vehicle: the chopper
//        r5 name: the number's name
//        r6 valueAt: where to put it
//        r7 isOnAt: where to put 1 if it is on (1 byte; only for the engine's power)
//   Out: r3 = 1, or 0 if a chopper has no such number
// (name unconfirmed)
H3_REPLACE_INT(82378690, chopper_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Names: speed_absolute, front and back, left and right tire_position and tire_velocity, engine_cruising
    constexpr uint32_t kSpeed = 539, kFirstPlace = 546, kFirstSpeed = 550, kLastSpeed = 553, kCruising = 557;
    const uint32_t chopper = ctx.r3.u32, vehicle = ctx.r4.u32, name = ctx.r5.u32, valueAt = ctx.r6.u32, isOnAt = ctx.r7.u32;
    // {.., +24 turns of the engine, +28 gears, .., +56 how far the wheel rolls in one turn}
    const uint32_t data = Data(ctx, vehicle), settings = Load32(Definition(data) + 884);
    GuestFrame frame(ctx, base, 16);
    const auto Turns = [&] { return Share(Real(chopper + 4), Real(settings + 24)); };
    // The engine is on as long as there is power
    if (name == names::kEnginePower)
    {
        const bool isOn = Real(data + 684) > 0.0;
        StoreFloat(valueAt, isOn ? Turns() : 0.0);
        Store8(isOnAt, isOn ? 1u : 0u);
        return 1;
    }
    switch (name)
    {
    case kSpeed:
    {
        // As a part of the speed in the highest gear
        const uint32_t gears = settings + 28;
        const double fastest = std::fabs(Single(Real(settings + 24) * GearRatio(gears, int16_t(Load32(gears) - 1))));
        StoreFloat(valueAt, Share(std::fabs(Single(Real(chopper + 4) * GearRatio(gears, Byte(chopper + 12)))), fastest));
        break;
    }
    case names::kJump:
    {
        const bool slides = True(Call(ctx, base, vehicle_boost_goes_on, chopper + 57, vehicle)) || Bit(Load32(data + 392), 1);
        StoreFloat(valueAt, slides || Load8(chopper + 58) != 0 ? 1.0 : 0.0);
        break;
    }
    // There is only one big wheel, so all four wheels are the same: how far it has turned
    case kFirstPlace:
    case kFirstPlace + 1:
    case kFirstPlace + 2:
    case kFirstPlace + 3:
        StoreFloat(valueAt, Share(Real(chopper + 40), Real(settings + 56)));
        break;
    // And how fast it turns
    case kFirstSpeed:
    case kFirstSpeed + 1:
    case kFirstSpeed + 2:
    case kLastSpeed:
        StoreFloat(valueAt, Share(std::fabs(Real(chopper + 4)), std::fabs(Real(settings + 24))));
        break;
    // Drives evenly: fast, but without more power
    case kCruising:
        StoreFloat(valueAt, Single(ToUnit(Single(1.0 - Real(chopper))) * Turns()));
        break;
    case names::kEngineRpm:
        StoreFloat(valueAt, Turns());
        break;
    default:
        return 0;
    }
    return 1;
})

// An animation says that a character hits now with its fist or weapon.
//   In:  r3 character, r5 bits: 1 for the hit
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8237A030, action_melee_ai_key, {
    if ((ctx.r5.u32 & 1) == 0)
        return ctx.r3.u32;
    return Call(ctx, base, unit_melee_damage, ctx.r3.u32, 0u);
})
