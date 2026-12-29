// Three functions about objects that move: how something that aims turns smoothly to another direction, how the animation of an object is
// written down for the network, and how an object floats in water.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820C1638, animation_channel_is_first);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D8188, unit_channel_is_blocked);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DCD80, animation_state_pair_export);
H3_GAME_FUNCTION(820DD038, animation_state_compare_16);
H3_GAME_FUNCTION(820DD0D0, animation_state_compare);
H3_GAME_FUNCTION(820DD308, animation_state_pair_equal);
H3_GAME_FUNCTION(820E84A8, object_animation_find);
H3_GAME_FUNCTION(820EF198, object_get_floating_balls);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F1B10, physics_body_get_mass);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820F67E8, any_user_is_within);
H3_GAME_FUNCTION(821022B8, animation_get_dominant_animation);
H3_GAME_FUNCTION(82102318, animation_choose_for_action);
H3_GAME_FUNCTION(82107060, record_64_initialize);
H3_GAME_FUNCTION(82107118, impact_array_find);
H3_GAME_FUNCTION(82113F00, body_get_speed_at_point);
H3_GAME_FUNCTION(82115740, place_get_nearest_camera_distance);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(82122788, material_hit_make_effects);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(821B9E60, value_list_append);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821BA488, object_can_be_reset);
H3_GAME_FUNCTION(821BA530, object_update_due);
H3_GAME_FUNCTION(822481A0, impact_begin);  // constraint_begin
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(82251458, group_push_body);
H3_GAME_FUNCTION(82255B00, decal_make_room);
H3_GAME_FUNCTION(82323FD8, movement_plan);
H3_GAME_FUNCTION(82324270, motion_profile_catch_up);
H3_GAME_FUNCTION(823243D8, motion_profile_advance);
H3_GAME_FUNCTION(8244AD78, water_ripple_add);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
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

    constexpr uint32_t kUp = 0x8203AAE4;  // the direction (0, 0, 1)
    constexpr uint32_t kHalfTurn = 0x82024F00, kMinusHalfTurn = 0x82000C20, kFullTurn = 0x820249C8, kMinusFullTurn = 0x82000A30;  // in radians
    constexpr uint32_t kUnitTypes = 0x1003;  // the kinds of objects that can be controlled, one bit each

    using namespace h3::native::cseries::vectors;
    double Clamp(double value, double low, double high)
    {
        const double atLeast = value > low ? value : low;
        return atLeast < high ? atLeast : high;
    }
    // Adds up three products, each step rounded once, in the order in which they are given
    double Sum(double a, double b, double c, double d, double e, double f)
    {
        const double first = Single(a * b), second = Single(c * d + first);
        return Single(e * f + second);
    }
    // Turns a direction of an object into one of the level. A matrix: {scale, +4 forward, +16 left, +28 up, ..}
    Vector ToWorld(uint32_t matrix, const Vector& v)
    {
        const Vector a = ReadVector(matrix + 4), l = ReadVector(matrix + 16), u = ReadVector(matrix + 28);
        return {Sum(l.x, v.y, u.x, v.z, a.x, v.x), Sum(l.y, v.y, u.y, v.z, a.y, v.x), Sum(l.z, v.y, u.z, v.z, a.z, v.x)};
    }
    // And back: how far the direction goes forward, to the left and up
    Vector ToLocal(uint32_t matrix, const Vector& v)
    {
        const auto Along = [&](uint32_t axis) { return Sum(v.y, Real(axis + 4), v.x, Real(axis), v.z, Real(axis + 8)); };
        return {Along(matrix + 4), Along(matrix + 16), Along(matrix + 28)};
    }
    // The largest body of an object in the physics is made of shapes; this is where it is
    uint32_t PhysicsBody(uint32_t handle)
    {
        constexpr uint32_t kBodySize = 144;
        return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * kBodySize;
    }
}

// Turns a direction smoothly toward another one, as an arm or a turret does: it gets faster, turns evenly and gets slower again. It stays
// between limits to the sides and up and down.
//   In:  r3 the matrix of what it is fixed to, or 0; r5 the direction now, changed; r6 the wanted one; r8 around which axis and how fast
//        it turns now, changed; r9 the limits {least and most to the side, least and most up}; on the stack: where to put the wanted angle
//        to the side, or 0; f1 the angle near which to stay when two are the same; f2 seconds; f3 the highest speed; f4 how fast the speed
//        can change
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D8688, direction_turn_toward, {
    constexpr uint32_t kAlmostFullTurn = 0x82000A34, kFullTurnPrecise = 0x820587C0, kMinusOne = 0x82032938;
    const uint32_t matrix = ctx.r3.u32, direction = ctx.r5.u32, wanted = ctx.r6.u32, spin = ctx.r8.u32, limits = ctx.r9.u32;
    const uint32_t wantedYawAt = Load32(ctx.r1.u32 + 92);
    const double presentYaw = ctx.f1.f64, seconds = ctx.f2.f64, highestSpeed = ctx.f3.f64, change = ctx.f4.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const double zero = Real(kZero), one = Real(kOne), pi = Real(kHalfTurn), minusPi = Real(kMinusHalfTurn), fullTurn = Real(kFullTurn),
                 minusFullTurn = Real(kMinusFullTurn);
    // Angles are {to the side, up}
    const uint32_t offset = frame.Address(8), local = frame.Address(24), angles = frame.Address(40), next = frame.Address(64),
                   work = frame.Address(80), before = frame.Address(96), yawPlan = frame.Address(112), pitchPlan = frame.Address(144);
    const auto ToAngles = [&](uint32_t to, uint32_t from) { Call(ctx, base, vector3d_to_angles, to, from); };
    const auto FromAngles = [&](uint32_t to, uint32_t from) { Call(ctx, base, vector3d_from_angles, to, from); };
    const auto Normalize = [&](uint32_t vector) {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    };
    // Turns a vector around an axis by an angle
    const auto Rotate = [&](uint32_t vector, uint32_t axis, double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f2.f64 = cosine;
        ctx.f1.f64 = Single(ctx.f1.f64);
        Call(ctx, base, vector3d_rotate_about_axis, vector, axis);
    };
    const auto Remainder = [&](double value) {
        ctx.f1.f64 = value;
        ctx.f2.f64 = ppc::LoadDouble(kFullTurnPrecise);
        Call(ctx, base, game_fmod);
        return Single(ctx.f1.f64);
    };

    // The limits to the sides can be at most a full turn away
    double leastYaw = Clamp(Real(limits), minusFullTurn, zero), mostYaw = Clamp(Real(limits + 4), zero, fullTurn);
    const double leastPitch = Real(limits + 8), mostPitch = Real(limits + 12);
    Copy(before, direction, 12);
    // Can it turn all the way around?
    const bool turnsAround = !(Single(mostYaw - leastYaw) < Real(kAlmostFullTurn));
    if (turnsAround)
        leastYaw = Clamp(Single(mostYaw - fullTurn), minusFullTurn, zero);

    // Both directions as angles, seen from what it is fixed to
    if (matrix != 0)
    {
        WriteVector(local, ToLocal(matrix, ReadVector(direction)));
        WriteVector(work, ToLocal(matrix, ReadVector(wanted)));
    }
    else
    {
        Copy(local, direction, 12);
        Copy(work, wanted, 12);
    }
    ToAngles(angles, local);
    ToAngles(offset, work);
    bool isInside = true;
    double yaw = Real(offset);
    if (turnsAround)
    {
        if (yaw < leastYaw)
            yaw = Single(yaw + fullTurn);
        else if (yaw > mostYaw)
            yaw = Single(yaw - fullTurn);
        if (wantedYawAt != 0)
            StoreFloat(wantedYawAt, yaw);
    }
    else
    {
        // The same direction can be reached to the left and to the right: take what is nearer
        const double left = yaw > zero ? yaw : Single(yaw + fullTurn), right = yaw > zero ? Single(yaw - fullTurn) : yaw;
        yaw = std::fabs(Single(left - presentYaw)) < std::fabs(Single(right - presentYaw)) ? left : right;
        if (wantedYawAt != 0)
            StoreFloat(wantedYawAt, yaw);
        if (yaw < leastYaw)
        {
            yaw = leastYaw;
            isInside = false;
        }
        else if (yaw > mostYaw)
        {
            yaw = mostYaw;
            isInside = false;
        }
    }
    // Up and down there is only one way
    double pitch = Real(offset + 4);
    if (pitch < leastPitch)
    {
        pitch = leastPitch;
        isInside = false;
    }
    else if (pitch > mostPitch)
    {
        pitch = mostPitch;
        isInside = false;
    }
    StoreFloat(offset, yaw);
    StoreFloat(offset + 4, pitch);
    // The direction at which it will arrive
    if (isInside)
        Copy(next, wanted, 12);
    else
    {
        FromAngles(next, offset);
        if (matrix != 0)
        {
            WriteVector(next, ToWorld(matrix, ReadVector(next)));
            Normalize(next);
        }
    }

    // How fast do both angles change now? Turns it on for a moment to find out
    Copy(work, spin, 12);
    const double turningSpeed = Normalize(work);
    const double nowYaw = Real(angles), nowPitch = Real(angles + 4);
    double yawSpeed = zero, pitchSpeed = zero;
    if (turningSpeed != zero)
    {
        Copy(offset, local, 12);
        Rotate(offset, work, Single(turningSpeed * seconds));
        ToAngles(angles, offset);
        const double perSecond = Single(one / seconds);
        yawSpeed = Single(Single(Real(angles) - nowYaw) * perSecond);
        pitchSpeed = Single(Single(Real(angles + 4) - nowPitch) * perSecond);
    }
    // How far is it? Both angles have a plan of their own, and shall arrive together
    double yawOff = Single(nowYaw - yaw);
    const double pitchOff = Single(nowPitch - pitch);
    StoreFloat(offset + 4, pitchOff);
    // The same angle, but as the shorter way around: between minus and plus a half turn
    const auto ToHalfTurn = [&](double angle) {
        if (angle > pi)
            return Single(angle - fullTurn);
        return angle < minusPi ? Single(angle + fullTurn) : angle;
    };
    if (turnsAround)
        yawOff = ToHalfTurn(yawOff);
    StoreFloat(offset, yawOff);
    // A plan: get faster, turn evenly, get slower, so that it stops just there
    const auto Plan = [&](uint32_t plan, double distance, double speed) {
        ctx.f1.f64 = distance;
        ctx.f2.f64 = speed;
        ctx.f3.f64 = highestSpeed;
        ctx.f4.f64 = change;
        Call(ctx, base, movement_plan, 0u, 0u, 0u, 0u, plan);
    };
    Plan(yawPlan, yawOff, yawSpeed);
    Plan(pitchPlan, pitchOff, pitchSpeed);
    ctx.f1.f64 = highestSpeed;
    ctx.f2.f64 = change;
    // The one that would be there earlier waits for the other one
    Call(ctx, base, motion_profile_catch_up, yawPlan, pitchPlan);
    const auto Advance = [&](uint32_t plan, uint32_t distanceAt, uint32_t speedAt, double speed) {
        ctx.f1.f64 = seconds;
        ctx.f2.f64 = Real(distanceAt);
        ctx.f3.f64 = speed;
        return True(Call(ctx, base, motion_profile_advance, plan, 0u, 0u, distanceAt, 0u, speedAt));
    };
    const bool isYawDone = Advance(yawPlan, offset, angles, yawSpeed), isPitchDone = Advance(pitchPlan, offset + 4, angles + 4, pitchSpeed);
    if (isYawDone && isPitchDone)
    {
        // It has arrived
        Copy(direction, next, 12);
        Copy(spin, kZeroVector, 12);
    }
    else
    {
        // Still on its way: where it is after this tick
        double newYaw = Single(Real(offset) + yaw);
        const double newPitch = Clamp(Single(Real(offset + 4) + pitch), leastPitch, mostPitch);
        if (turnsAround)
        {
            if (newYaw < leastYaw)
                newYaw = Single(mostYaw - Remainder(Single(leastYaw - newYaw)));
            else if (newYaw > mostYaw)
                newYaw = Single(Remainder(Single(newYaw - mostYaw)) + leastYaw);
        }
        newYaw = Clamp(newYaw, leastYaw, mostYaw);
        StoreFloat(local, newYaw);
        StoreFloat(local + 4, newPitch);
        FromAngles(work, local);
        // From where it is now and where it will be after the same time again follows around which axis it turns, and how fast
        StoreFloat(angles, Single(Real(angles) * seconds + newYaw));
        StoreFloat(angles + 4, Single(Real(angles + 4) * seconds + newPitch));
        FromAngles(next, angles);
        const Vector a = ReadVector(work), b = ReadVector(next);
        const double least = Real(kMinusOne), same = Clamp(Sum(a.y, b.y, b.x, a.x, a.z, b.z), least, one);
        WriteVector(spin, {Single(a.y * b.z - Single(b.y * a.z)), Single(a.z * b.x - Single(b.z * a.x)), Single(b.y * a.x - Single(a.y * b.x))});
        Normalize(spin);
        ctx.f1.f64 = Clamp(same, least, one);
        Call(ctx, base, game_acos);
        // The angle between both, divided by the time
        double speed = Single(Single(ctx.f1.f64) / seconds);
        if (speed > highestSpeed)
            speed = highestSpeed;
        const Vector axis = ReadVector(spin);
        WriteVector(spin, {Single(axis.x * speed), Single(speed * axis.y), Single(axis.z * speed)});
        // Back into the directions of the level
        if (matrix != 0)
        {
            const auto Part = [&](uint32_t at) { return Sum(Real(matrix + 28 + at), a.z, Real(matrix + 16 + at), a.y, Real(matrix + 4 + at), a.x); };
            StoreFloat(direction, Part(0));
            StoreFloat(direction + 4, Part(4));
            StoreFloat(direction + 8, Part(8));
            Normalize(direction);
        }
        else
            Copy(direction, work, 12);
    }
    if (!turnsAround)
        return ctx.r3.u32;

    // When it can turn all the way around, check that it hasn't gone past the wanted direction, or the wrong way: then it is set right
    if (matrix != 0)
    {
        const Vector now = ReadVector(direction), to = ReadVector(wanted), was = ReadVector(before);
        WriteVector(next, ToLocal(matrix, now));
        WriteVector(work, ToLocal(matrix, to));
        // Everything as seen from what it is fixed to
        const auto Along = [&](uint32_t axis) { return Sum(was.x, Real(axis), was.y, Real(axis + 4), was.z, Real(axis + 8)); };
        WriteVector(angles, {Along(matrix + 4), Along(matrix + 16), Along(matrix + 28)});
        Normalize(next);
        Normalize(work);
        Normalize(angles);
    }
    else
    {
        Copy(angles, before, 12);
        Copy(next, direction, 12);
        Copy(work, wanted, 12);
    }
    ToAngles(offset, angles);
    ToAngles(local, next);
    ToAngles(angles, work);
    const double wantedYaw = Real(angles), oldYaw = Real(offset), newYaw = Real(local);
    const bool isWantedLeft = !(ToHalfTurn(Single(wantedYaw - oldYaw)) < zero), isStillLeft = !(ToHalfTurn(Single(wantedYaw - newYaw)) < zero),
               hasTurnedLeft = !(ToHalfTurn(Single(newYaw - oldYaw)) < zero);
    // Turned the wrong way: back to the old angle. Gone too far: exactly to the wanted one
    if (isWantedLeft != hasTurnedLeft)
        StoreFloat(local, oldYaw);
    else if (isWantedLeft != isStillLeft)
        StoreFloat(local, wantedYaw);
    else
        return ctx.r3.u32;
    FromAngles(next, local);
    Normalize(next);
    if (matrix != 0)
    {
        WriteVector(direction, ToWorld(matrix, ReadVector(next)));
        Normalize(direction);
    }
    else
        Copy(direction, next, 12);
    return ctx.r3.u32;
})

// Finds out which animation an object should play for what it does, and writes it down in the short form that is sent over the network.
//   In:  r3 object; r4 what it should do {+0 and +4 two actions, or 0 or -1, .., +12 two names, +20 how much each counts, +28 bits, +32
//        passed on}; r5 passed on; r6 where to write it down (112 bytes: two states of 44 bytes from +16 on, +88 two animations, +96 how
//        much, +104 .., +108 how long the change takes)
//   Out: r3 = 1 when something has changed
// (name unconfirmed)
H3_REPLACE_INT(820DC840, object_write_down_animation, {
    // Actions, by the numbers of their names
    constexpr uint32_t kNothing = 226, kInSpecialState = 259, kDead = 138, kSamePicture = 833;
    constexpr uint32_t kIsReplay = 0x828C443E, kChangeTime = 0x8202AEE0;
    constexpr uint32_t kSize = 112, kStateSize = 44;
    constexpr uint32_t kMattersForChange = 0x13;  // bits of what is different
    const uint32_t object = ctx.r3.u32, wanted = ctx.r4.u32, passedOn = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const uint32_t handle = frame.Address(16), now = frame.Address(32), chosen = frame.Address(176);
    const uint32_t data = Data(ctx, object), animations = data + uint32_t(Short(data + 336));
    Call(ctx, base, record44_reset, now + 16);
    Call(ctx, base, record44_reset, now + 16 + kStateSize);
    Store16(now + 104, 0);
    Call(ctx, base, animation_state_pair_export, animations, now);
    Call(ctx, base, memory_copy, out, now, kSize);

    // What should it do? Some things are more important than the wish
    const auto Wish = [&](uint32_t at) {
        const uint32_t action = Load32(wanted + at);
        return action != kNone && action != 0 ? action : kNothing;
    };
    uint32_t action = Wish(0);
    const uint32_t second = Wish(4);
    if (Load32(data + 16) == kNone)
    {
        if (Load32(animations + 132) == kInSpecialState)
            action = kInSpecialState;
        else if ((Load32(data + 276) & 4) != 0)
            action = kDead;
        else if ((ShiftBit(uint32_t(Byte(data + 154))) & kUnitTypes) != 0)
            if (const uint32_t its = Data(ctx, object), own = Load32(its + uint32_t(Short(its + 1018)) + 48); own != kNone)
                action = own;
    }
    const uint32_t itsData = Data(ctx, object), motor = itsData + uint32_t(Short(itsData + 354));
    const bool isPlaying = Load8(animations + 17) != 0 && Load32(animations) != kNone && Load16(animations + 10) < 0x8000;
    // Is a new animation needed?
    const auto NeedsNew = [&] {
        constexpr uint32_t kIsOver = 4, kRepeats = 2;
        const bool isOther = (action != Load32(animations + 132) && action != kNothing) || (second != Load32(animations + 144) && second != kNothing);
        const uint32_t bits = Load8(animations + 50);
        if ((bits & kIsOver) != 0)
            return true;
        if ((bits & kRepeats) == 0)
            return isOther;
        // It begins again: when it doesn't move the object, another one can be taken
        const uint32_t main = Call(ctx, base, animation_get_dominant_animation, animations);
        return isOther || (main != 0 && Load16(main + 8) == 0 && (Load16(animations + 12) & 0x20) == 0);
    };
    const bool needsNew = NeedsNew();
    const bool isBusy = Load32(motor) != kNone && Load32(motor + 8) != kNone && Load8(motor + 26) != 0;
    bool starts = true;
    if (isBusy && isPlaying)
        starts = needsNew && True(Call(ctx, base, animation_channel_is_first, motor))
            && !True(Call(ctx, base, unit_channel_is_blocked, object, 0u));

    bool isChosen = false;
    if (!starts)
        isChosen = True(Call(ctx, base, animation_channel_is_first, motor));
    else if (second == kSamePicture)
    {
        // Both states stay on their picture
        constexpr uint32_t kHolds = 1;
        if (Load16(out + 70) < 0x8000)
            Store32(out + 76, Load32(out + 76) | kHolds);
        if (Load16(out + 26) < 0x8000)
            Store32(out + 32, Load32(out + 32) | kHolds);
    }
    else
    {
        constexpr uint32_t kSmoothForPlayers = 0x200;
        uint32_t bits = Load32(wanted + 28);
        const bool isUnit = (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kUnitTypes) != 0;
        if (isUnit && Load32(data + 380) != kNone && Load8(kIsReplay) == 0)
            bits |= kSmoothForPlayers;
        Call(ctx, base, record44_reset, chosen + 16);
        Call(ctx, base, record44_reset, chosen + 16 + kStateSize);
        Store16(chosen + 104, 0);
        if (True(Call(ctx, base, animation_choose_for_action, animations, action, kNothing, kNothing, second, bits, Load32(wanted + 32),
            chosen)))
        {
            Call(ctx, base, memory_copy, out, chosen, kSize);
            isChosen = true;
        }
    }
    if (isChosen)
        for (uint32_t i = 0; i < 8; i += 4)
        {
            // Two more animations on top, such as leaning to a side
            const uint32_t name = Load32(wanted + 12 + i);
            if (name == kNone)
                continue;
            Store16(handle, 0xFFFF);
            Store16(handle + 2, 0xFFFF);
            Store32(frame.Address(4), handle);  // the ninth value goes on the stack
            Call(ctx, base, object_animation_find, animations, Load32(out), Load32(out + 4), Load32(out + 8), name, 0u, frame.Address(160),
                 frame.Address(144));
            if (Short(handle + 2) < 0)
                continue;
            Store32(out + 88 + i, Load32(handle));
            StoreFloat(out + 96 + i, Real(wanted + 20 + i));
        }

    // The change is smooth when another animation plays
    const uint32_t names = Load32(Call(ctx, base, animation_state_compare_16, handle, now, out));
    const uint32_t upper = Load32(Call(ctx, base, animation_state_compare, handle + 4, now + 60, out + 60));
    const uint32_t lower = Load32(Call(ctx, base, animation_state_compare, handle + 8, now + 16, out + 16));
    const bool isOther = names != 0 || (upper & kMattersForChange) != 0 || (lower & kMattersForChange) != 0;
    StoreFloat(out + 108, Real(isOther ? kChangeTime : kZero));
    return True(Call(ctx, base, animation_state_pair_equal, now, out, passedOn)) ? 0 : 1;
})

// Lets an object float: each of its shapes is made of balls, and water pushes and slows each ball that is under it. Also makes the
// splashes.
//   In:  r3 object {.., +120 speed, .., +172 bits: 0x200 rests, 0x400 is in water, .., +180 (s16) for how many ticks in water, or less
//        than 0 out of it}
//   Out: r3 (bool) it touches water
// (name unconfirmed)
H3_REPLACE_INT(820DE760, object_update_floating, {
    constexpr uint32_t kRests = 0x200, kIsInWater = 0x400;
    constexpr uint32_t kBallToVolume = 0x8200098C;  // 4.1887903: 4/3 pi
    constexpr uint32_t kTenSeconds = 0x82022850, kThird = 0x820008D8, kUsualDensity = 0x820336F0;  // 1000
    constexpr uint32_t kTiny = 0x8203AA78, kSplashFor = 0x8202A318;  // 0.001; 40 units
    constexpr uint32_t kSplashEffect = 0x827832DC;
    constexpr uint32_t kImpactSize = 180, kGroupEntries = 34;
    constexpr uint32_t kBallSize = 16, kShapeBallsSize = 136;
    const uint32_t object = ctx.r3.u32, globals = Load32(kGameGlobalsTag);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12), definition = TagData(Load32(data));
    if (globals == 0 || Load8(definition + 27) == 6)
        return 0;
    // What rests isn't looked at in each tick
    const uint32_t bits = Load32(data + 172);
    const auto IsDue = [&] {
        if ((bits & kRests) != 0 && (bits & kIsInWater) == 0)
            return false;
        if ((bits & 0x80) == 0 || Load32(data + 160) == kNone)
            return false;
        if ((bits & kIsInWater) != 0)
            return true;
        // Five times a second, the objects one after the other
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const int32_t every = Short(time + 4) / 5, turn = int32_t(Load32(time + 12) + uint32_t(every) + object);
        return every != 0 && turn % every == 0;
    };
    if (!IsDue())
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2112);
    const bool isResting = (bits & kRests) != 0, isDead = (Load32(data + 276) & 4) != 0;
    const bool isUnit = (ShiftBit(Load8(entry + 3)) & kUnitTypes) != 0;
    const uint32_t body = PhysicsBody(Load32(data + 160));
    const uint32_t speedAt = frame.Address(72), force = frame.Address(272), drag = frame.Address(288), ball = frame.Address(144),
                   surface = frame.Address(112), bounce = frame.Address(128), firstSurface = frame.Address(160), firstNormal = frame.Address(184),
                   water = frame.Address(208), firstBounce = frame.Address(316), firstFlow = frame.Address(304), matrix = frame.Address(336),
                   splash = frame.Address(400), shapes = frame.Address(432);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kTiny);
    const auto Weight = [&] {
        const uint32_t weight = Load8(definition + 26);  // how large the splashes are, 0 to 2
        return weight >= 2 ? 2u : weight;
    };
    const uint32_t weight = Weight();
    // Which balls does it have? {how many shapes, then for each: which liquid it is made for, how many balls, 8 of {place, radius}}
    Store32(shapes, 0);
    for (uint32_t i = 0; i < 10; ++i)
        Store32(shapes + 8 + i * kShapeBallsSize, 0);
    Store16(frame.Address(1796), 0xFFFF);
    Store32(data + 172, bits & ~kIsInWater);

    bool isInWater = false, isAllUnder = true;
    uint32_t material = kNone;
    double fastest = zero;
    if (True(Call(ctx, base, object_get_floating_balls, object, shapes)))
    {
        uint32_t ballsBefore = 0;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(shapes)); ++i)
        {
            constexpr uint32_t kShapeSize = 72;
            const uint32_t type = Load8(Load32(Load32(body + 32) + i * kShapeSize + 64) + 168);
            if (type == 6 || type == 7)
                continue;
            const uint32_t balls = shapes + 4 + i * kShapeBallsSize;
            // After ten seconds in water a thing gets heavier, so that it sinks at last
            int32_t liquid = int32_t(Load32(balls));
            const uint32_t time = TlsSlot(ctx, kGameTime);
            const int32_t inWater = Short(data + 180) > 0 ? Short(data + 180) : 0;
            const double seconds = Single(Real(time + 8) * Single(double(inWater))), ten = Real(kTenSeconds);
            if (seconds > ten)
                liquid = objects::TruncateToInt32(
                    Single(Single(Single(seconds - ten) * Real(kThird) + Single(double(liquid))) + one));
            const int32_t count = int32_t(Load32(balls + 4));
            if (count == 0)
                continue;
            double volume = zero;
            bool hasDensity = false;
            Call(ctx, base, body_part_get_place, body, i, matrix);
            const double toVolume = Real(kBallToVolume);
            const auto Cube = [](double radius) { return Single(Single(radius * radius) * radius); };
            for (int32_t j = 0; j < count; ++j)
                volume = Single(Cube(Real(balls + 20 + uint32_t(j) * kBallSize)) * toVolume + volume);

            for (int32_t j = 0; j < count; ++j)
            {
                // Where is this ball, and is it in water?
                const uint32_t index = ballsBefore + uint32_t(j), at = balls + 8 + uint32_t(j) * kBallSize;
                const double scale = Real(matrix), radius = Real(at + 12);
                const double y = Single(Real(at + 4) * scale), z = Single(Real(at + 8) * scale), x = Single(Real(at) * scale);
                const auto Part = [&](uint32_t which) {
                    return Single(Sum(Real(matrix + 16 + which), y, Real(matrix + 28 + which), z, Real(matrix + 4 + which), x) +
                                  Real(matrix + 40 + which));
                };
                const Vector place = {Part(0), Part(4), Part(8)};
                WriteVector(ball, place);
                Store16(water + 60, 0xFFFF);  // what it finds {.., +20 which way is up, .., +36 flow, +48 how much is under water, .., +60 liquid}
                ctx.f1.f64 = radius;
                const auto FindProperties = [&]() -> uint32_t {
                    if (!True(Call(ctx, base, water_find_at, 1u, ball, 0u, water)))
                        return 0;
                    const int32_t which = Short(water + 60);
                    if (which < 0 || which >= int32_t(Load32(globals + 380)))
                        return 0;
                    constexpr uint32_t kLiquidSize = 368, kPropertiesSize = 40;
                    const uint32_t kind = Load32(globals + 384) + uint32_t(which) * kLiquidSize;
                    if (kind == 0)
                        return 0;
                    // The last set of properties if there aren't so many
                    int32_t set = int32_t(Call(ctx, base, object_can_be_reset, object));
                    const int32_t sets = int32_t(Load32(kind + 36));
                    if (set >= sets - 1)
                        set = sets - 1;
                    return set < 0 || set >= sets ? 0 : Load32(kind + 40) + uint32_t(set) * kPropertiesSize;
                };
                // {how strongly it slows things down, +4 and +8 for this, .., +16 five densities}
                const uint32_t properties = FindProperties();
                if (properties == 0)
                {
                    isAllUnder = false;
                    continue;
                }
                const uint32_t foundMaterial = Load16(water + 60);
                const double slowing = Real(properties), slowingShare = Real(properties + 4), slowingPower = Real(properties + 8);
                Call(ctx, base, physics_body_get_mass, body, i);
                const double mass = ctx.f1.f64;
                double density = Real(kUsualDensity), speed = zero;
                if (uint32_t(liquid - 1) <= 4)
                {
                    hasDensity = true;
                    density = Real(properties + uint32_t(liquid + 3) * 4);
                }
                Call(ctx, base, body_get_speed_at_point, body, i, speedAt, ball);
                const Vector whole = ReadVector(speedAt), flow = ReadVector(water + 36);
                WriteVector(speedAt, {Single(whole.x - flow.x), Single(whole.y - flow.y), Single(whole.z - flow.z)});
                const double under = Real(water + 48);

                // The water slows it down
                if (hasDensity || (isUnit && !isResting && !isDead))
                {
                    Call(ctx, base, vector3d_normalize, speedAt);
                    speed = ctx.f1.f64;
                    if (!(fastest > speed))
                        fastest = speed;
                    if (speed != zero && !isResting)
                    {
                        const double tick = Real(TlsSlot(ctx, kGameTime) + 8);
                        ctx.f1.f64 = Single(speed * slowingShare);
                        ctx.f2.f64 = slowingPower;
                        Call(ctx, base, game_pow);
                        const Vector direction = ReadVector(speedAt);
                        const double strength = -Single(Single(Single(Single(ctx.f1.f64) * tick) * under) * slowing);
                        WriteVector(drag, {Single(direction.x * strength), Single(direction.y * strength), Single(direction.z * strength)});
                        Call(ctx, base, group_push_body, body, i, ball, drag);
                    }
                }
                // And pushes it up, by its share of the volume
                if (hasDensity && mass > tiny && density > tiny && !isResting)
                {
                    const double perMass = Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) / mass);
                    double push = Single(Single(Cube(radius) * toVolume) / volume);
                    push = Single(Single(Single(push / density) * mass) * perMass);
                    push = Single(Single(push * Real(TlsSlot(ctx, kGameTime) + 8)) * under);
                    const double sideways = Single(push * zero);
                    WriteVector(force, {sideways, sideways, push});
                    Call(ctx, base, group_push_body, body, i, ball, force);
                }

                // The point on the water above it, and its direction as if it bounced off there
                const Vector v = ReadVector(speedAt), normal = ReadVector(water + 20);
                const double into = Sum(normal.y, v.y, normal.z, v.z, normal.x, v.x);
                const double depth = -Single(Sum(normal.y, place.y, normal.z, place.z, normal.x, place.x) - Real(water + 32));
                WriteVector(surface, {Single(normal.x * depth + place.x), Single(normal.y * depth + place.y), Single(normal.z * depth + place.z)});
                WriteVector(bounce,
                            {Single(v.x - Single(normal.x * into)), Single(v.y - Single(normal.y * into)), Single(v.z - Single(normal.z * into))});
                if (!isInWater)
                {
                    isInWater = true;
                    material = foundMaterial;
                    Copy(firstNormal, water + 20, 12);
                    Copy(firstSurface, surface, 12);
                    Copy(firstBounce, bounce, 12);
                    Copy(firstFlow, water + 36, 12);
                    Store32(data + 172, Load32(data + 172) | kIsInWater);
                    Store32(frame.Address(4), splash);  // the ninth value goes on the stack
                    Call(ctx, base, material_hit_find_effects, 0u, surface, kNone, uint32_t(Load16(kSplashEffect)), material, 0u,
                        weight + 10, weight);
                }
                if (const uint32_t trail = Load32(splash + 24); trail != kNone)
                {
                    // Ripples, only when somebody is near
                    ctx.f1.f64 = Single(depth - radius);
                    ctx.f2.f64 = speed;
                    if (True(Call(ctx, base, object_update_due, shapes, object, 0u, 0u, index, Load32(shapes + 1368))))
                    {
                        ctx.f1.f64 = Real(kSplashFor);
                        if (True(Call(ctx, base, any_user_is_within, surface)))
                            Call(ctx, base, water_ripple_add, trail, surface, bounce, water + 36);
                    }
                }
                if (under < one)
                    isAllUnder = false;
            }
            if (count > 0)
                ballsBefore += uint32_t(count);
        }
    }

    // The contacts with water that belong to this body
    const auto ForEachImpact = [&](const auto& does) {
        for (int32_t i = 0; i < int32_t(Call(ctx, base, body_count_impacts, body)); ++i)
        {
            const uint32_t list = Load32(TlsSlot(ctx, tls::kImpactLists) + 68);
            const uint32_t handle = Load32(list + ((Load32(body + 16) & 0xFFFF) * kGroupEntries + uint32_t(i) + 1) * 4);
            const uint32_t impact = TlsElement(ctx, tls::kImpacts, handle, kImpactSize);
            constexpr uint32_t kWithWater = 3;
            if (Load32(impact + 4) == kWithWater && Load16(impact + 12) != 0)
                does(impact, handle);
        }
    };
    const int32_t ticks = Short(data + 180);
    if (!isInWater)
    {
        ForEachImpact([&](uint32_t impact, uint32_t handle) { Call(ctx, base, impact_lose_contact, impact, handle, 0u); });
        const int32_t now = Short(data + 180);
        Store16(data + 180, uint32_t((now <= -32767 ? -32767 : now >= 0 ? 0 : now) - 1));
        return 0;
    }
    if (Single(Real(TlsSlot(ctx, kGameTime) + 8) * Single(double(-ticks))) > Real(kHalf))
    {
        // It was out of the water for more than half a second: a splash, the larger the faster it falls in
        const Vector v = ReadVector(data + 120);
        const double speed = Single(std::sqrt(Sum(v.y, v.y, v.x, v.x, v.z, v.z)));
        ctx.f1.f64 = Clamp(Single(speed * Real(kHalf)), zero, one);
        Store32(frame.Address(36), 0);  // the values after the eighth go on the stack
        Store32(frame.Address(12), data + 28);
        Store32(frame.Address(4), firstNormal);
        Store32(frame.Address(28), firstFlow);
        Call(ctx, base, material_hit_make_effects, Load32(definition + 140), object, weight + 10, Weight(), material, 0u, firstSurface,
            firstNormal);
    }
    const int32_t before = Short(data + 180);
    Store16(frame.Address(220), 0xFFFF);
    Store16(frame.Address(232), 0xFFFF);
    Store16(data + 180, uint32_t((before <= 0 ? 0 : before >= 32766 ? 32766 : before) + 1));
    Call(ctx, base, object_get_center_of_mass, object, firstSurface);
    // And a sound that goes on while it is in water
    const uint32_t record = water, recordPlace = water + 28;
    Store16(frame.Address(6), material);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(28), kNone);
    Store32(frame.Address(12), firstSurface);
    Store32(frame.Address(20), kUp);
    Call(ctx, base, record_64_initialize, record, 3u, 0u, object, 0u, uint32_t(Load16(frame.Address(1796))), kNone, kNone);
    if (Call(ctx, base, impact_array_find, body, record, 0u) == kNone)
    {
        Call(ctx, base, place_get_nearest_camera_distance, recordPlace);  // leaves in f1 how old another one must be to be replaced
        if (True(Call(ctx, base, decal_make_room, body, 1u, Load32(record + 8))))
        {
            const uint32_t impact = Call(ctx, base, impact_begin, record);
            Call(ctx, base, value_list_append, body, impact);
            const uint32_t at = TlsElement(ctx, tls::kImpacts, impact, kImpactSize);
            Store16(at + 12, Load16(at + 12) + 1);
        }
    }
    // Its loudness goes with the speed; there is one for under water and one for the surface
    const double loudness = Clamp(Single(fastest * Real(kThird)), tiny, one);
    ForEachImpact([&](uint32_t impact, uint32_t) {
        StoreFloat(impact + 92, isAllUnder ? zero : loudness);
        StoreFloat(impact + 96, isAllUnder ? loudness : zero);
    });
    return 1;
})
