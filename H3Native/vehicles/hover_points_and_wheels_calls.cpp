// What holds a vehicle: the points where it hovers over the ground, and the points where it touches it, its wheels or tracks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820EC098, physics_body_part_add_velocity);
H3_GAME_FUNCTION(820F1B10, physics_body_get_mass);
H3_GAME_FUNCTION(820F4290, point_get_ground_material);
H3_GAME_FUNCTION(82107060, record_64_initialize);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(821169F0, periodic_function_evaluate);
H3_GAME_FUNCTION(82127D60, vector3d_project);
H3_GAME_FUNCTION(822262C8, game_get_script_speed);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(8224A370, object_facing_refresh);
H3_GAME_FUNCTION(8225AD90, physics_body_test_lines);
H3_GAME_FUNCTION(8225BF50, physics_body_test_box);
H3_GAME_FUNCTION(82579700, body_begin_contact);
H3_GAME_FUNCTION(825798C8, vehicle_point_loses_contacts);
H3_GAME_FUNCTION(825799C0, firing_record_reset);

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

    constexpr uint32_t kMinusOne = 0x82032938, kSmall = 0x8202490C, kThousandth = 0x8203AA78;  // the second: 0.0001
    constexpr uint32_t kTenth = 0x82022DBC, kPointNine = 0x820265BC, kUp = 0x8203AAE4;
    constexpr uint32_t kHoverSize = 172, kHoverDefinitionSize = 76, kWheelSize = 236, kWheelDefinitionSize = 76, kRecordSize = 64;
    constexpr uint32_t kMovesFast = 1 << 6, kNoneShort = 0xFFFF;

    // A number, but not below the first and not above the second limit
    double Limit(double value, double least, double most)
    {
        if (!(value > least))
            value = least;
        return value < most ? value : most;
    }
    double Size(double value) { return value < 0.0 ? -value : value; }
    double Length(double x, double y, double z) { return Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))); }
    // How much of one vector goes along another
    double Along(uint32_t vector, uint32_t direction)
    {
        const double y = Single(Real(vector + 4) * Real(direction + 4));
        return Single(Real(vector) * Real(direction) + Single(Real(vector + 8) * Real(direction + 8) + y));
    }
    void AddTo(uint32_t sum, uint32_t vector)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(sum + i, Single(Real(sum + i) + Real(vector + i)));
    }
    void SetDifference(uint32_t to, uint32_t a, uint32_t b)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(to + i, Single(Real(a + i) - Real(b + i)));
    }
    void SetScaled(uint32_t to, uint32_t vector, double scale)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(to + i, Single(Real(vector + i) * scale));
    }
    // The part of a force that turns: the arm times the force
    void SetTurning(uint32_t to, uint32_t arm, uint32_t force)
    {
        const double x = Real(arm), y = Real(arm + 4), z = Real(arm + 8), fx = Real(force), fy = Real(force + 4), fz = Real(force + 8);
        const double turnX = Single(fz * y - Single(z * fy)), turnY = Single(z * fx - Single(fz * x));
        StoreFloat(to + 8, Single(x * fy - Single(fx * y)));
        StoreFloat(to, turnX);
        StoreFloat(to + 4, turnY);
    }
}

// Works out the forces on a vehicle from the points where it hovers and from its wheels or tracks: how they carry it, and how they
// slide or hold. Also makes dust and noise where they slide.
//   In:  r3 the vehicle for this step {+0 object, +4 definition, +44 how far its top looks up, +48 what it stands on, +96 middle, +108
//        length of the step, +112 how far the tracks went, +116 and +120 up and down, +128 speed, +133 doesn't hover, +134 makes noise,
//        +136 and +140 how many points move fast, +196 hover points, +2896 wheels}; r4 fast wheels don't hold; r5 where to put the force;
//        r6 where to put how it turns; r7 one place for all hover points, or 0
//   Out: r3 = 1 if it stands firmly on more than half of its wheels
// (name unconfirmed)
H3_REPLACE_INT(82578140, vehicle_apply_points, {
    const uint32_t vehicle = ctx.r3.u32, slides = ctx.r4.u32, force = ctx.r5.u32, turning = ctx.r6.u32, onePlace = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1808);
    const uint32_t slide = frame.Address(56), slideAt = frame.Address(72), push = frame.Address(88), ahead = frame.Address(104);
    const uint32_t groundTurning = frame.Address(120), groundSpeed = frame.Address(160), direction = frame.Address(184);
    const uint32_t along = frame.Address(200), ground = frame.Address(224), pushed = frame.Address(232), otherPush = frame.Address(248);
    const uint32_t record = frame.Address(272), across = frame.Address(336), contacts = frame.Address(352), hits = frame.Address(480);
    const uint32_t middle = vehicle + 96, definition = Load32(vehicle + 4), data = Data(ctx, Load32(vehicle));
    const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + (Load32(data + 160) & 0xFFFF) * 144, parts = data + uint32_t(Short(data + 1922));
    const double zero = Real(kZero), one = Real(kOne), minusOne = Real(kMinusOne), small = Real(kSmall);

    // How the vehicle moves and turns, relative to what it stands on
    Call(ctx, base, object_get_velocities, Load32(vehicle), slide, slideAt);
    double speedX = Real(slide), speedY = Real(slide + 4), speedZ = Real(slide + 8);
    double turnX = Real(slideAt), turnY = Real(slideAt + 4), turnZ = Real(slideAt + 8);
    if (True(Call(ctx, base, object_early_mover_transform_point, Load32(vehicle), vehicle + 48, groundSpeed, groundTurning, 1u, 0u)))
    {
        speedX = Single(speedX - Real(groundSpeed));
        speedY = Single(speedY - Real(groundSpeed + 4));
        speedZ = Single(speedZ - Real(groundSpeed + 8));
        turnX = Single(turnX - Real(groundTurning));
        turnY = Single(turnY - Real(groundTurning + 4));
        turnZ = Single(turnZ - Real(groundTurning + 8));
    }
    Copy(force, kZeroVector, 12);
    Copy(turning, kZeroVector, 12);
    // How fast a point of the vehicle moves
    const auto SetSpeed = [&](uint32_t to, uint32_t arm) {
        const double x = Real(arm), y = Real(arm + 4), z = Real(arm + 8);
        const double atX = Single(turnY * z - Single(turnZ * y)), atY = Single(turnZ * x - Single(z * turnX));
        const double atZ = Single(y * turnX - Single(turnY * x));
        StoreFloat(to, Single(atX + speedX));
        StoreFloat(to + 4, Single(atY + speedY));
        StoreFloat(to + 8, Single(atZ + speedZ));
    };
    const auto IsFast = [&](uint32_t flags, double normalZ) {
        if ((flags & kMovesFast) == 0)
            return false;
        Call(ctx, base, game_get_script_speed);
        return normalZ < ctx.f1.f64;
    };

    // How much higher or lower than usual a hover point has to hold the vehicle, -1 to 1
    const auto GetLift = [&](uint32_t point) {
        constexpr uint32_t kOneThroughPi = 0x820008D4;  // 0.31830987
        const double strength = Real(point + 104);
        double lift = Limit(Single(Single(Real(definition + 36) * Real(vehicle + 128)) * Real(kOneThroughPi)), minusOne, one);
        const double wanted = -Single(strength * Real(vehicle + 120));
        lift = Single((Real(vehicle + 116) < zero ? one : minusOne) * lift);
        const double sign = lift == zero ? 0.0 : lift < zero ? -1.0 : 1.0;
        lift = Single(Single(Single(lift * lift) * sign) * strength);
        if (Size(wanted) > Size(lift))
            lift = wanted;
        // Nothing below a tenth
        if (lift > zero)
            return Limit(Single(lift - Real(kTenth)), zero, one);
        return Limit(Single(lift + Real(kTenth)), minusOne, zero);
    };
    // A vehicle that is tipped over hovers less: between two values of how far its top looks up
    const auto GetPartForTilt = [&](uint32_t pointDefinition, double up) {
        const double full = Real(pointDefinition + 24), none = Real(pointDefinition + 28);
        const double range = Single(full - none), backwards = Single(none - full);
        if (Size(range) < Real(kThousandth) || Size(backwards) < Real(kThousandth))
            return up > none ? one : zero;
        if (none < full)
        {
            if (!(up > none))
                return zero;
            return up < full ? Single(Single(up - none) / range) : one;
        }
        if (!(up > full))
            return one;
        return up < none ? Single(Single(none - up) / backwards) : zero;
    };

    // The points where it hovers {+0 up, +16 place, +28 to it from the middle, +40 speed, +52 force, +64 how it turns, +92 what is
    // below, +96 is something below, +97 works, +104 how strongly it goes up, +112 force from the ground, +124 strength, +128 how
    // much it swings, +132 near}
    const auto Hover = [&](int32_t number) {
        constexpr uint32_t kSwingPerPoint = 0x82058BB8, kSwingSpeed = 0x82022518, kSwingLess = 0x82058824;  // 42, 0.3, 0.1
        constexpr uint32_t kSwingPart = 0x8205866C, kSwingRest = 0x820271B8;                                // 0.55, 0.45
        const uint32_t point = vehicle + 196 + uint32_t(number) * kHoverSize - 16;
        const uint32_t pointDefinition = Load32(definition + 64) + uint32_t(number) * kHoverDefinitionSize;
        const uint32_t arm = point + 28, speed = point + 40, fromGround = point + 112;
        SetDifference(arm, onePlace != 0 ? onePlace : point + 16, middle);
        SetSpeed(speed, arm);
        const double scale = Single(Real(definition + 32) * GetLift(point) + one);

        // Look down from there
        const double radius = Single(scale * Real(pointDefinition + 32)), height = Single(scale * Real(pointDefinition + 16));
        const double far = Single(height + radius);
        Copy(record, point + 16, 12);
        StoreFloat(record + 12, Single(far * zero));
        StoreFloat(record + 16, Single(far * zero));
        StoreFloat(record + 20, Single(far * minusOne));
        if (Load8(point + 97) != 0 && True(Call(ctx, base, physics_body_test_box, Load32(data + 160), record)))
        {
            // The nearer the ground, the more it carries; and it slows down
            const uint32_t normal = record + 28;
            const double depth = Single(far * Real(record + 24) - radius);
            const double tilt = GetPartForTilt(pointDefinition, Real(point));
            const double near = depth > zero ? Single(one - Single(depth / height)) : one;
            const double normalX = Real(normal), normalY = Real(normal + 4), normalZ = Real(normal + 8);
            double down = Single(Real(speed + 8) * normalZ + Single(normalX * Real(speed)));
            down = Single(Single(normalY * Real(speed + 4) + down) * Real(pointDefinition + 20));
            const double carried = Single(Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) * near) * near - down);
            double strength = Single(Single(carried * Real(point + 124)) * Real(pointDefinition + 8));
            strength = Single(Single(strength * Real(vehicle + 108)) * tilt);
            if (IsFast(Load32(record + 40), normalZ))
                Store32(vehicle + 136, Load32(vehicle + 136) + 1);

            // It swings a little, each point at another time
            if (const double swing = Real(point + 128); swing > zero)
            {
                const uint32_t time = TlsSlot(ctx, kGameTime);
                const int32_t count = int32_t(Load32(definition + 60)), next = count == 0 ? 0 : (number + 1) / count;
                const double start = Single(double(number) * Real(kSwingPerPoint));
                const double rate = Single(Single(double(next)) * Real(kSwingLess) + Real(kPointNine));
                const double now = Single(Single(rate * ToReal(Load32(time + 12))) * Real(time + 8));
                ctx.f1.f64 = Single(now * Real(kSwingSpeed) + start);
                Call(ctx, base, periodic_function_evaluate, 8u);
                const double part = Single(ctx.f1.f64 * Real(kSwingPart) + Real(kSwingRest));
                strength = Single(ppc::Fnmsub(part, swing, one) * strength);
            }
            StoreFloat(fromGround, Single(normalX * strength + Real(fromGround)));
            StoreFloat(fromGround + 4, Single(normalY * strength + Real(fromGround + 4)));
            StoreFloat(fromGround + 8, Single(normalZ * strength + Real(fromGround + 8)));
            Store32(point + 92, Load32(record + 44));
            StoreFloat(point + 132, near);
            Store8(point + 96, 1);
        }
        AddTo(point + 52, fromGround);
        SetTurning(point + 64, arm, point + 52);
        AddTo(force, point + 52);
        AddTo(turning, point + 64);
    };
    if (Load8(vehicle + 133) == 0)
    {
        for (int32_t i = 0; i < int32_t(Load32(definition + 60)); ++i)
            Hover(i);
    }

    // Now the wheels. First look what is below all of them
    int32_t wheels = 0, holding = 0, contactCount = 0;
    bool isOnMover = false;
    for (uint32_t i = 0; i < 16; ++i)
        Store16(hits + 8 + i * kRecordSize, kNoneShort);
    const double mostForce = Single(Real(definition + 28) * Real(vehicle + 108));
    if (int32_t(Load32(definition + 72)) > 0)
    {
        ctx.f1.f64 = Real(definition + 24);
        const uint32_t isQuiet = Load8(vehicle + 134) == 0 ? 1 : 0, count = Load32(definition + 72);
        Call(ctx, base, physics_body_test_lines, Load32(data + 160), ctx.r4.u32, vehicle + 2896, hits, count, parts, isQuiet);
        if (Load8(vehicle + 134) != 0)
            Store32(data + 1276, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    const auto StopContacts = [&](int32_t number) {
        Call(ctx, base, vehicle_point_loses_contacts, vehicle, uint32_t(number), 0u);
        Call(ctx, base, vehicle_point_loses_contacts, vehicle, uint32_t(number), 1u);
    };

    // A wheel {+4 ahead, +52 place, +64 to it from the middle, +76 speed, +88 force, +100 how it turns, +112 is on something that
    // moves, +116 its speed, +132 touches the ground, +133 slides, +134 is broken, +135 is blocked, +136 how deep it is in the
    // ground, +140 how deep it was, +144 how strongly it is pressed, +148 how fast it rolls, +152 how fast it slides, +156 force of
    // the ground, +168 normal of the ground, +196 material, +199 is off} If it stands on another thing that can move: push that down
    const auto PushOther = [&](uint32_t wheel, uint32_t hit, double into) {
        constexpr uint32_t kSixteenth = 0x82001094, kSixteen = 0x82022BA0, kEight = 0x82026480, kFixed = 7, kMoved = 6;
        const uint32_t object = Load32(hit + 40), normal = wheel + 168;
        if (object == kNone || !(Real(wheel + 144) > zero))
            return;
        const uint32_t otherBody = Load32(Data(ctx, object) + 160);
        if (otherBody == kNone)
            return;
        const uint32_t part = Load32(hit + 44), other = Load32(Load32(kPhysicsBodies) + 68) + (otherBody & 0xFFFF) * 144;
        if (int32_t(part) < 0 || int32_t(part) >= int32_t(Load32(other + 36)))
            return;
        const uint32_t kind = Load8(Load32(Load32(other + 32) + part * 72 + 64) + 168);
        if (kind == kFixed || kind == kMoved)
            return;
        const double perSecond = Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) * into);
        Call(ctx, base, physics_body_get_mass, other, part);
        const double length = Real(vehicle + 108);
        const double mass = Limit(ctx.f1.f64, Single(length * Real(kSixteenth)), Single(length * Real(kSixteen)));
        double strength = Single(Single(Single(Real(wheel + 176) + one) * Real(kHalf)) / mass);
        strength = Single(strength * Real(wheel + 144));
        strength = Single(strength * strength);
        const double most = perSecond > Real(kEight) ? perSecond : Real(kEight);
        if (!(strength < most))
            strength = most;
        strength = Single(Single(Real(TlsSlot(ctx, kGameTime) + 8) * strength) * minusOne);
        SetScaled(otherPush, normal, strength);
        Call(ctx, base, physics_body_part_add_velocity, other, part, otherPush);
    };
    // How the wheel holds or slides on the ground
    const auto Hold = [&](uint32_t wheel, uint32_t wheelDefinition, bool isDriven) {
        const uint32_t normal = wheel + 168;
        const auto SetFlat = [&](uint32_t to, uint32_t vector) {
            const double part = Along(vector, normal);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(to + i, Single(Real(vector + i) - Single(Real(normal + i) * part)));
        };
        SetFlat(ahead, wheel + 4);
        Call(ctx, base, vector3d_normalize, ahead);
        if (ctx.f1.f64 == zero)
            return;
        SetFlat(along, wheel + 76);

        // It rolls ahead; the rest of its speed is sliding
        if (isDriven)
        {
            const double rolls = -Real(wheel + 148);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(slideAt + i, Single(Single(Real(ahead + i) * rolls) + Real(along + i)));
        }
        else
        {
            const double part = Along(along, ahead);
            const double x = Single(Real(ahead) * part), y = Single(Real(ahead + 4) * part), z = Single(Real(ahead + 8) * part);
            StoreFloat(slideAt, Single(Real(along) - x));
            StoreFloat(slideAt + 4, Single(Real(along + 4) - y));
            StoreFloat(slideAt + 8, Single(Real(along + 8) - z));
            const double forwards = Single(x * Real(ahead) + Single(z * Real(ahead + 8) + Single(y * Real(ahead + 4))));
            StoreFloat(wheel + 148, Single(Length(x, y, z) * (forwards > zero ? one : minusOne)));
        }
        const double sliding = Length(Real(slideAt), Real(slideAt + 4), Real(slideAt + 8));
        StoreFloat(wheel + 152, sliding);

        const bool isBroken = Load8(wheel + 134) != 0, isBlocked = isBroken || Load8(wheel + 135) != 0;
        const double gripSliding = Real(isBroken ? wheelDefinition + 28 : definition + 16);
        const double mostSpeed = Real(isBroken ? wheelDefinition + 36 : wheelDefinition + 24);
        const double grip = Real(isBroken ? wheelDefinition + 32 : definition + 4);
        const double speed = isBlocked ? Length(Real(along), Real(along + 4), Real(along + 8)) : sliding;
        const uint32_t against = isBlocked ? along : slideAt;
        // Less on steep ground
        const double range = Single(Real(definition + 20) - Real(definition + 24));
        const double steep = Limit(Single(Single(Real(definition + 20) - Real(wheel + 176)) / range), zero, one);
        const double flat = Single(one - steep);
        if (speed > mostSpeed)
        {
            Copy(direction, against, 12);
            Call(ctx, base, vector3d_normalize, direction);
            Store8(wheel + 133, 1);
            const double root = Single(std::sqrt(Single(gripSliding * Real(kPointNine))));
            const double strength = Single(Single(Single(root * Real(wheelDefinition + 8)) * Real(wheel + 144)) * flat);
            SetScaled(push, direction, -strength);
        }
        else
        {
            const double pressed = Limit(Real(wheel + 144), -mostForce, mostForce);
            ++holding;
            const double root = Single(std::sqrt(Single(grip * Real(kPointNine))));
            const double perStep = Single(Single(root * Real(TlsSlot(ctx, kGameTime) + 8)) * Real(wheelDefinition + 8));
            SetScaled(push, against, -Single(Single(perStep * pressed) * flat));
        }
        Copy(slide, slideAt, 12);
    };
    // Dust and noise where it touches the ground
    const auto MakeContact = [&](uint32_t wheel, uint32_t wheelDefinition, int32_t number) {
        const uint32_t normal = wheel + 168;
        if (!(Real(wheel + 140) > small) || !(Real(wheel + 176) > Real(definition + 24)))
            return;
        const double before = Real(wheel + 140), more = Single(Real(wheel + 152) - Real(wheelDefinition + 24));
        const double tooFast = more > zero ? more : zero;
        Store16(record + 12, kNoneShort);
        Store16(record + 24, kNoneShort);
        Call(ctx, base, vector3d_normalize, slide);
        if (ctx.f1.f64 == zero)
            Copy(slide, kUp, 12);
        const double up = -Single(Single(before - Real(wheel + 136)) - small);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(groundSpeed + i, Single(Real(normal + i) * up + Real(wheel + 52 + i)));
        const uint32_t place = groundSpeed,
            material = Load16(Call(ctx, base, point_get_ground_material, ground, uint32_t(Load16(wheel + 196)), place));
        Store32(frame.Address(28), uint32_t(number));
        Store32(frame.Address(20), normal);
        Store32(frame.Address(12), place);
        Store32(frame.Address(36), 0);
        Store16(frame.Address(6), material);
        const uint32_t kind = Load16(wheelDefinition + 64);
        Call(ctx, base, record_64_initialize, record, 0u, 0u, Load32(vehicle), 0u, kind, kNone, kNone);
        const auto IsBlocked = [&] { return Load8(wheel + 134) != 0 || Load8(wheel + 135) != 0 ? 1u : 0u; };
        ctx.f1.f64 = tooFast;
        Call(ctx, base, body_begin_contact, vehicle, record, slide, ctx.r6.u32, IsBlocked());
        Store8(record + 56, 1);
        ctx.f1.f64 = tooFast;
        const uint32_t contact = Call(ctx, base, body_begin_contact, vehicle, record, slide, ctx.r6.u32, IsBlocked());
        if (contact == kNone)
            return;
        for (int32_t i = 0; i < contactCount; ++i)
            if (Load32(contacts + uint32_t(i) * 4) == contact)
                return;
        if (contactCount < 32)
            Store32(contacts + uint32_t(contactCount++) * 4, contact);
    };

    for (int32_t i = 0; i < int32_t(Load32(definition + 72)); ++i)
    {
        const uint32_t wheel = vehicle + 2896 + uint32_t(i) * kWheelSize, normal = wheel + 168;
        if (Load8(wheel + 199) != 0)
        {
            StopContacts(i);
            continue;
        }
        const uint32_t wheelDefinition = Load32(definition + 76) + uint32_t(i) * kWheelDefinitionSize;
        const uint32_t hit = hits + uint32_t(i) * kRecordSize;
        const bool isDriven = (Load32(wheelDefinition + 4) >> 1 & 1) != 0;
        Copy(push, kZeroVector, 12);
        ++wheels;
        SetDifference(wheel + 64, wheel + 52, middle);
        SetSpeed(wheel + 76, wheel + 64);
        Call(ctx, base, firing_record_reset, vehicle, hit, uint32_t(i));
        if (Load8(wheel + 112) != 0)
        {
            SetDifference(wheel + 76, wheel + 76, wheel + 116);
            isOnMover = true;
        }
        if (Real(wheel + 136) > small && Real(wheelDefinition + 12) > small)
        {
            // It is in the ground: that pushes back like a spring
            const double hardness = Single(Single(Real(definition + 8) / Real(wheelDefinition + 12)) * Real(wheel + 140));
            const double into = Along(wheel + 76, normal);
            Copy(slide, kUp, 12);
            if (!(std::fabs(hardness) < small))
            {
                const double slower = Single(Real(definition + 12) * into);
                const double spring = Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) / hardness);
                StoreFloat(wheel + 144, Single(Single(spring * Real(wheel + 136) - slower) * Real(vehicle + 108)));
            }
            SetScaled(wheel + 156, normal, Real(wheel + 144));
            PushOther(wheel, hit, into);
            const bool isFast = IsFast(Load32(hit + 36), Real(hit + 32));
            Store32(vehicle + 140, Load32(vehicle + 140) + (isFast ? 1 : 0));
            if (!True(slides) || !isFast)
                Hold(wheel, wheelDefinition, isDriven);
            Store8(wheel + 132, 1);
            MakeContact(wheel, wheelDefinition, i);
        }
        else
            StopContacts(i);
        AddTo(wheel + 88, wheel + 156);
        AddTo(wheel + 88, push);
        SetTurning(wheel + 100, wheel + 64, wheel + 88);
        AddTo(force, wheel + 88);
        AddTo(turning, wheel + 100);

        // How far a track goes
        if (!isDriven || Load8(wheel + 132) == 0)
            continue;
        Call(ctx, base, vector3d_project, push, wheel + 4, pushed, across);
        const double y = Real(pushed + 4), z = Real(pushed + 8), x = Real(pushed);
        const double length = Single(std::sqrt(Single(x * x + Single(y * y + Single(z * z)))));
        const double went = Real(vehicle + 112);
        StoreFloat(vehicle + 112, Along(push, wheel + 4) > zero ? Single(went - length) : Single(went + length));
    }

    // Contacts from before that were not renewed end, unless the same one goes on under another number
    const auto GoesOn = [&](uint32_t contact, uint32_t entry, uint32_t numbers, uint32_t list) {
        bool isFound = false;
        for (int32_t i = 0; i < contactCount; ++i)
        {
            if (Load32(contacts + uint32_t(i) * 4) != contact)
                continue;
            const int32_t count = int32_t(Call(ctx, base, body_count_impacts, body));
            for (int32_t j = 0; j < count; ++j)
            {
                const uint32_t other = list + (Load32(numbers + 4 + uint32_t(j) * 4) & 0xFFFF) * 180;
                if (Load8(other + 17) == 0xFF || Load8(other + 18) != 0)
                    continue;
                if (Load16(other + 52) == Load16(entry + 52) && Load16(other + 54) == Load16(entry + 54))
                {
                    isFound = true;
                    break;
                }
            }
        }
        return isFound;
    };
    for (int32_t i = 0; i < int32_t(Call(ctx, base, body_count_impacts, body)); ++i)
    {
        const uint32_t numbers = Load32(TlsSlot(ctx, tls::kImpactLists) + 68) + (Load32(body + 16) & 0xFFFF) * 136;
        const uint32_t list = Load32(TlsSlot(ctx, tls::kImpacts) + 68), contact = Load32(numbers + 4 + uint32_t(i) * 4);
        const uint32_t entry = list + (contact & 0xFFFF) * 180;
        if (Load8(entry + 18) == 0)
            continue;
        if (GoesOn(contact, entry, numbers, list))
            Call(ctx, base, object_facing_refresh, entry);
        else
        {
            while (Short(entry + 12) > 0)
                Call(ctx, base, impact_lose_contact, entry, contact, 0u);
        }
    }
    if (isOnMover || Load32(definition + 72) == 0 || holding <= wheels >> 1)
        return 0;
    return Real(vehicle + 44) > Real(definition + 24) ? 1 : 0;
})
