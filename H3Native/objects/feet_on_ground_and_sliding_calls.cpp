// Two functions for how a character stands and moves on the ground: one puts its feet where the ground is, also on a slope, and one finds
// out what holds it up or stops it when it moves.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8210A580, biped_update_foot_lean);
H3_GAME_FUNCTION(8210A968, animation_state_has_resource_data);
H3_GAME_FUNCTION(8210AA60, vector3d_turn_toward);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(8210AC98, model_bend_limb_to_target);
H3_GAME_FUNCTION(8210C1D0, collision_result_get_surface_normal);
H3_GAME_FUNCTION(8210D248, contact_get_slide_direction);
H3_GAME_FUNCTION(8210FCB0, quaternion_interpolate);
H3_GAME_FUNCTION(8210FD50, quaternion_normalize);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(8219CA28, basis_from_forward_and_up_axis);
H3_GAME_FUNCTION(821ECAC8, matrix_get_angles);
H3_GAME_FUNCTION(821ECE48, matrix3x3_inverse_from_determinant);
H3_GAME_FUNCTION(821ECF88, matrix3x3_transform_vector_transposed);
H3_GAME_FUNCTION(822262C8, game_get_script_speed);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::cseries::vectors;
    double Clamp(double value, double least, double most)
    {
        const double atLeast = value > least ? value : least;
        return atLeast < most ? atLeast : most;
    }
    double Length(const Vector& v) { return Single(std::sqrt(Single(v.z * v.z + Single(v.x * v.x + Single(v.y * v.y))))); }
}

// Puts the feet of a character on the ground. Its animations are made for flat ground. On a slope one foot has to be higher than the other
// one, each foot is turned as the ground is, and the whole body moves down a little so that both legs are long enough.
//   In:  r3 biped; r4 how many bones; r5 where the bones are (52 bytes each: how large, forward, left, up, place)
//   Out: r3 is a leftover, which nobody uses. The bones are changed
// (name unconfirmed)
H3_REPLACE_INT(82109AD8, biped_put_feet_on_ground, {
    constexpr uint32_t kMarkerSize = 112, kBoneSize = 52, kMostUp = 0x820340AC, kTiny = 0x8202490C;
    constexpr uint32_t kUp = 0x8203AAE4, kNoTurn = 0x8203AAA8, kGap = 0x8275DD20;
    constexpr uint32_t kFeetStand = 0x2000, kHasNoFeet = 8, kOnGround = 1;  // names unconfirmed
    // In the definition: how fast the slope may change, and how far feet and body move
    constexpr uint32_t kMostSlope = 976, kKeepsSlope = 1200, kMostDown = 1204, kKeepsShift = 1208, kShiftOnSlope = 1216,
                       kMostRoll = 1220, kMostPitch = 1224;
    // In the biped: the way up that the ground has, how far the body was moved, and where the feet were
    constexpr uint32_t kGroundUp = 1324, kSmoothUp = 1360, kShift = 1348, kFeetWere = 1400;
    const uint32_t biped = ctx.r3.u32, boneCount = ctx.r4.u32, bones = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 832);
    const uint32_t data = Data(ctx, biped), animations = data + uint32_t(Short(data + 336)), definition = TagData(Load32(data));
    Call(ctx, base, biped_update_foot_lean, biped);

    // Only when it stands on its own feet
    const auto IsMotorOff = [&] {
        const uint32_t now = Data(ctx, biped);
        return Load32(now + uint32_t(Short(now + 358))) == 0;
    };
    const bool isStanding = Load8(data + 1218) == kOnGround && IsMotorOff() &&
                            !True(Call(ctx, base, unit_state_ask_at_28, biped));
    if (Load32(data + 16) != kNone || (!isStanding && (Load16(data + 1096) & kFeetStand) == 0) || (Load32(definition + 908) & kHasNoFeet) != 0)
        return ctx.r3.u32;
    // Some animations say themselves where the feet are; then only their height is changed
    const bool onlyHeight = True(Call(ctx, base, animation_state_has_resource_data, animations)) && (Load16(data + 1096) & kFeetStand) == 0;
    const uint32_t markers = frame.Address(352);
    if (int16_t(Call(ctx, base, object_markers_get, biped, names::kLeftFoot, markers, 1u, 0u)) == 0 ||
        int16_t(Call(ctx, base, object_markers_get, biped, names::kRightFoot, markers + kMarkerSize, 1u, 0u)) == 0)
        return ctx.r3.u32;
    const uint32_t feet = frame.Address(144), body = frame.Address(80), up = frame.Address(0), scratch = frame.Address(16), pill = frame.Address(48),
                   radiusAt = frame.Address(64);
    Call(ctx, base, memory_copy_fast, feet, markers + 56, kBoneSize);
    Call(ctx, base, memory_copy_fast, feet + kBoneSize, markers + kMarkerSize + 56, kBoneSize);
    Call(ctx, base, object_get_world_matrix, biped, body);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), tiny = Real(kTiny);
    const Vector middle = ReadVector(body + 40);

    // How high the hip is, usually
    const double hip = Real(bones + 48);
    const auto AtLeastTiny = [&](double value) { return value < tiny ? tiny : value; };
    double height = AtLeastTiny(Single(hip - middle.z));
    if (Load16(data + 312) != 0xFFFF)
        if (const uint32_t places = data + uint32_t(Short(data + 312)); places != 0 && (Short(data + 310) & ~31) != 0)
            height = AtLeastTiny(Real(places + 24));

    // Which way is up on this ground? Not more than it can stand, and it changes smoothly
    Copy(up, Load8(data + 1218) == kOnGround ? data + kGroundUp : kUp, 12);
    const double mostSlope = Real(definition + kMostSlope);
    ctx.f1.f64 = mostSlope;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = mostSlope;
    Call(ctx, base, math_sine);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    Call(ctx, base, vector3d_turn_toward, up, kUp, 0u, 0u, up);
    {
        const Vector now = ReadVector(up), before = ReadVector(data + kSmoothUp);
        const double keeps = Real(definition + kKeepsSlope);
        WriteVector(up, {Single(Single(before.x - now.x) * keeps + now.x), Single(Single(before.y - now.y) * keeps + now.y),
                         Single(Single(before.z - now.z) * keeps + now.z)});
    }
    Call(ctx, base, vector3d_normalize, up);
    Copy(data + kSmoothUp, up, 12);

    // A point on the ground under it: the pill that stands for the body when it collides ends a little above
    Call(ctx, base, biped_get_collision_pill, biped, pill, scratch, radiusAt);
    const bool hasGap = Load8(data + 1218) != kOnGround || (Load8(data + 1323) & 1) != 0;
    const double down = Single((hasGap ? -Real(kGap) : zero) - Real(radiusAt));
    const Vector normal = ReadVector(up), end = ReadVector(pill);
    const Vector ground = {Single(down * normal.x + end.x), Single(down * normal.y + end.y), Single(down * normal.z + end.z)};
    const double above = Single(middle.z - ground.z), sinks = above < zero ? zero : above;

    double shiftX = zero, shiftY = zero, shiftZ = zero;
    bool isChanged = false;
    if (std::fabs(Single(normal.z - one)) < tiny)
    {
        // Flat ground
        for (uint32_t i = 0; i < 2; ++i)
        {
            const uint32_t footZ = feet + i * kBoneSize + 48;
            const double z = Single(Real(footZ) - sinks);
            StoreFloat(footZ, ground.z > z ? ground.z : z);
        }
    }
    else
    {
        // How much the ground goes up along x and y
        const double by = Single(one / normal.z), slopeX = -Single(by * normal.x), slopeY = -Single(by * normal.y), perHeight = Single(one / height);
        const auto Rise = [&](double x, double y) { return Single(Single(y - ground.y) * slopeY + Single(Single(x - ground.x) * slopeX)); };
        const double riseOfBody = Rise(middle.x, middle.y);
        for (uint32_t i = 0; i < 2; ++i)
        {
            const uint32_t foot = feet + i * kBoneSize, marker = markers + i * kMarkerSize, axes = marker + 60;
            // The higher the animation lifts the foot, the less the ground counts
            const Vector place = ReadVector(marker + 96);
            const double groundZ = Single(Rise(place.x, place.y) + ground.z), part = Single(perHeight * Single(hip - place.z));
            const double share = part > zero ? (part < one ? part : one) : zero, counts = Single(share * share);
            const double z = Real(foot + 48), way = Single(groundZ - z);
            StoreFloat(foot + 48, way > zero ? groundZ : Single(way * counts + z));
            const double now = Real(foot + 48);
            StoreFloat(foot + 48, now > hip ? hip : now);
            if (onlyHeight)
                continue;

            // How would the foot have to turn to stand flat on this ground?
            const uint32_t standing = frame.Address(256), inverse = frame.Address(304), angles = scratch, turn = pill;
            Call(ctx, base, basis_from_forward_and_up_axis, axes, up, standing, standing + 12, standing + 24);
            const Vector a = ReadVector(axes), b = ReadVector(axes + 12), c = ReadVector(axes + 24);
            double determinant = Single(Single(c.x * a.y) * b.z);
            determinant = Single(Single(a.x * b.y) * c.z + determinant);
            determinant = Single(Single(a.z * b.x) * c.y + determinant);
            determinant = -Single(Single(a.x * b.z) * c.y - determinant);
            determinant = -Single(Single(a.y * b.x) * c.z - determinant);
            determinant = -Single(Single(a.z * b.y) * c.x - determinant);
            ctx.f1.f64 = determinant;
            Call(ctx, base, matrix3x3_inverse_from_determinant, axes, 0u, inverse);
            Call(ctx, base, matrix3x3_multiply, inverse, standing, body + 4);
            Copy(body + 40, kZeroVector, 12);
            Call(ctx, base, matrix_get_angles, body, angles);

            // Not more than an ankle can, and only as much as the ground counts
            const double mostRoll = Real(definition + kMostRoll), roll = Clamp(Real(angles + 8), -mostRoll, mostRoll);
            const double mostPitch = Real(definition + kMostPitch), pitch = Clamp(Real(angles + 4), -mostPitch, mostPitch);
            ctx.f1.f64 = zero;
            ctx.f2.f64 = pitch;
            ctx.f3.f64 = roll;
            Call(ctx, base, matrix4x3_from_angles, body);
            Call(ctx, base, matrix3x3_to_quaternion, body + 4, turn);
            ctx.f1.f64 = counts;
            Call(ctx, base, quaternion_interpolate, kNoTurn, turn, 0u, turn);
            Call(ctx, base, quaternion_normalize, turn);
            Call(ctx, base, matrix3x3_from_quaternion, body + 4, turn);
            Call(ctx, base, matrix3x3_multiply, axes, body + 4, foot + 4);
        }
        isChanged = true;

        if (!onlyHeight)
        {
            // The body leans against the slope, but not farther than the foot that is farther up
            const uint32_t direction = scratch;
            StoreFloat(direction, -normal.x);
            StoreFloat(direction + 4, -normal.y);
            Call(ctx, base, vector2d_normalize, direction);
            const double much = -Single(Real(definition + kShiftOnSlope) * height);
            shiftX = Single(much * Real(direction));
            shiftY = Single(much * Real(direction + 4));
            if (!(std::fabs(shiftX) < tiny) || !(std::fabs(shiftY) < tiny))
            {
                StoreFloat(direction, shiftX);
                StoreFloat(direction + 4, shiftY);
                Call(ctx, base, vector2d_normalize, direction);
                const double length = ctx.f1.f64, x = Real(direction), y = Real(direction + 4);
                const auto Along = [&](uint32_t foot) {
                    return Single(Single(Real(foot + 44) - middle.y) * y + Single(Single(Real(foot + 40) - middle.x) * x));
                };
                const double first = Along(feet), second = Along(feet + kBoneSize), farther = first > second ? first : second;
                const double most = Single(farther * farther), distance = length < most ? length : most;
                shiftX = Single(distance * x);
                shiftY = Single(distance * y);
            }

            // The body goes to the middle between the feet
            const double firstZ = Real(markers + 104), secondZ = Real(markers + kMarkerSize + 104);
            const double most = Single(std::fabs(height) * Real(kMostUp)), least = -Single(std::fabs(height) * half);
            const double first = Clamp(Single(Real(feet + 48) - firstZ), least, most);
            const double second = Clamp(Single(Real(feet + kBoneSize + 48) - secondZ), least, most);
            const double low = first > second ? second : first, high = first > second ? first : second;
            const double both = Single((high > zero ? high : zero) + (low > zero ? zero : low));
            shiftZ = Clamp(Single(both * half + riseOfBody), -most, most);
            StoreFloat(feet + 48, Single(firstZ + first));
            StoreFloat(feet + kBoneSize + 48, Single(secondZ + second));
        }
    }

    // Moves the whole body, smoothly
    const double most = Single(Real(definition + kMostDown) * height), lean = Real(data + 1684);
    shiftZ = Single(shiftZ - sinks);
    if (!(std::fabs(lean) < tiny))
        shiftZ = Clamp(Single(lean + shiftZ), -most, most);
    const uint32_t shift = data + kShift;
    const double keeps = Real(definition + kKeepsShift), changes = Single(one - keeps), counts = Single(one - Real(data + 880));
    const double wanted[3] = {shiftX, shiftY, shiftZ};
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(shift + i * 4, Single(changes * wanted[i] + Single(Real(shift + i * 4) * keeps)));
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(shift + i * 4, Single(Real(shift + i * 4) * counts));
    StoreFloat(shift + 8, Clamp(Real(shift + 8), -most, most));
    if (const Vector by = ReadVector(shift); !(std::fabs(by.x) < tiny) || !(std::fabs(by.y) < tiny) || !(std::fabs(by.z) < tiny))
    {
        isChanged = true;
        for (int32_t i = 0; i < int32_t(boneCount); ++i)
        {
            const uint32_t bone = bones + uint32_t(i) * kBoneSize + 40;
            for (uint32_t j = 0; j < 3; ++j)
                StoreFloat(bone + j * 4, Single(Real(bone + j * 4) + Real(shift + j * 4)));
        }
    }
    Call(ctx, base, memory_copy, data + kFeetWere, feet, kBoneSize);
    Call(ctx, base, memory_copy, data + kFeetWere + kBoneSize, feet + kBoneSize, kBoneSize);
    if (!isChanged)
        return ctx.r3.u32;

    // Bends the legs so that the feet come to these places
    const uint32_t model = TagData(Load32(definition + 64));
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t marker = markers + i * kMarkerSize;
        ctx.f1.f64 = one;
        Call(ctx, base, model_bend_limb_to_target, Load32(model + 12), uint32_t(int32_t(Short(marker))), marker + 4, feet + i * kBoneSize,
            0u, boneCount, bones);
    }
    return ctx.r3.u32;
})

// A character moves and touches things. Finds out against which of them it moves (up to three at once), and in which direction it can go
// on: along one surface, along the edge between two, or not at all. Also tells how hard it runs into something, and into whom.
//   In:  r3 the character {+0 how it moves now, .., +99 bits, +100 which way is up for it}; r4 what it wants {+0 definition, .., +8 ..,
//        +20 bits, .., +32 how high it can step, .., +60 how the ground moves, +72 how that one moves on which it stands, .., +88 its
//        body, +92 body on which it stands, +96 which part of it}; r5 (bool) compare with how it moves now; r6 how it wants to move; r7
//        where to put the way that the surface looks; r8 where to put the surface; r9 where to put how hard it is; r10 where to put whom
//        it hits, or NONE
//   Out: r3 (bool) it stands on something
// (name unconfirmed)
H3_REPLACE_INT(8210C518, character_find_what_holds_it, {
    constexpr uint32_t kBodySize = 144, kPartSize = 72, kContactSize = 68, kNoContact = 0x82033794;
    constexpr uint32_t kUp = 0x8203AAE4, kDown = 0x8203AB18, kSmall = 0x8203AA78, kTiny = 0x8202490C, kMinusOne = 0x82032938, kLessDown = 0x8202AF7C,
                       kAgainst = 0x82001324;
    enum : uint32_t { kOnlyNear = 2, kSticks = 2, kIsHeld = 32, kHasOwnUp = 64, kMovesWithOther = 128 };  // names unconfirmed
    const uint32_t self = ctx.r3.u32, question = ctx.r4.u32, usesOwn = ctx.r5.u32 & 0xFF, wantedAt = ctx.r6.u32;
    const uint32_t normalOut = ctx.r7.u32, contactOut = ctx.r8.u32, strengthOut = ctx.r9.u32, objectOut = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const auto Body = [&](uint32_t handle) { return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * kBodySize; };
    const uint32_t bits = Load32(question + 20), body = Body(Load32(question + 88)), definition = Load32(question);
    const bool isHeld = (bits & kIsHeld) != 0, onlyNear = (bits & kOnlyNear) != 0, hasOwnUp = (bits & kHasOwnUp) != 0;
    double leastUp = Real(definition + 96);
    const double zero = Real(kZero), one = Real(kOne), small = Real(kSmall), tiny = Real(kTiny), minusOne = Real(kMinusOne);
    Vector wanted = ReadVector(wantedAt);

    // Its own axes, when "up" isn't the usual direction
    const uint32_t axes = frame.Address(176), surfaceUp = frame.Address(72), chosen = frame.Address(72), direction = frame.Address(32);
    if (hasOwnUp)
    {
        Copy(axes + 24, self + 100, 12);
        Call(ctx, base, vector3d_up_perpendicular, axes + 24, axes);
        const Vector a = ReadVector(axes), c = ReadVector(axes + 24);
        WriteVector(axes + 12, {Single(a.z * c.y - Single(c.z * a.y)), Single(c.z * a.x - Single(a.z * c.x)), Single(a.y * c.x - Single(c.y * a.x))});
    }
    const uint32_t noContact = Load32(kNoContact);
    StoreFloat(strengthOut, zero);
    Store32(contactOut, noContact);
    Copy(normalOut, kUp, 12);
    Store32(objectOut, kNone);

    // How it moves compared to what is under it
    const auto Without = [](const Vector& v, uint32_t other) {
        return Vector{Single(v.x - Real(other)), Single(v.y - Real(other + 4)), Single(v.z - Real(other + 8))};
    };
    if (usesOwn != 0)
        wanted = Without(wanted, self);
    else if (Load32(question + 8) != kNone && (Load32(question + 20) & kMovesWithOther) != 0)
        wanted = Without(wanted, question + 72);

    // Goes through everything that touches it, until the function gives true
    const auto ForEachContact = [&](uint32_t cursor, auto&& function) {
        Store16(cursor + 8, 0);
        Store16(cursor + 10, 0xFFFF);
        Store8(cursor, 0);
        Store32(cursor + 4, Load32(body + 8));
        for (;;)
        {
            Call(ctx, base, object_contact_iterator_next, cursor);
            if (!True(Call(ctx, base, object_contact_iterator_is_valid, cursor)))
                return;
            const uint32_t touched = Body(Load32(Data(ctx, Load32(cursor + 4)) + 160));
            if (function(Load32(Load32(touched + 32) + uint32_t(Short(cursor + 8)) * kPartSize) + uint32_t(Short(cursor + 10)) * kContactSize))
                return;
        }
    };
    const auto IsBiped = [&](uint32_t object) { return (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 1) != 0; };
    const auto IsLeftOut = [&](uint32_t contact) {  // other characters, for some
        return (Load32(Load32(question)) >> 7 & 1) != 0 && Load32(contact + 20) != kNone && IsBiped(Load32(contact + 20));
    };
    const uint32_t cursor = frame.Address(0), secondCursor = frame.Address(16), thirdCursor = frame.Address(88), normal = frame.Address(56);

    // A surface that is too steep: "up" must be more than that from now on
    if (!hasOwnUp)
        ForEachContact(cursor, [&](uint32_t contact) {
            if ((Load8(contact + 64) & 64) == 0 && (Load8(self + 99) & 2) == 0)
                return false;
            Call(ctx, base, collision_result_get_surface_normal, contact, surfaceUp);
            Call(ctx, base, game_get_script_speed);
            const double z = Real(surfaceUp + 8);
            if (const double more = Single(z + small); z < ctx.f1.f64 && !(leastUp > more))
                leastUp = more;
            return false;
        });

    // Against what does it press? Against the ground on which it stood, if that is still there
    Vector toward = wanted;
    const uint32_t standsOn = Load32(question + 92);
    if (standsOn != kNone)
        ForEachContact(cursor, [&](uint32_t contact) {
            if (IsLeftOut(contact))
                return false;
            const bool isSame = standsOn == Load32(contact + 16) && Load32(question + 96) == uint32_t(int32_t(int8_t(Load8(contact + 66))));
            Copy(normal, contact + 36, 12);
            if (hasOwnUp)
                Call(ctx, base, matrix3x3_transform_vector_transposed, axes, normal, normal);
            if (!isSame || !((isHeld && !hasOwnUp) || Real(normal + 8) > leastUp))
                return false;
            toward = {Single(Real(normal) * minusOne), Single(Real(normal + 4) * minusOne), Single(Real(normal + 8) * minusOne)};
            return true;
        });
    const bool sticks = (Load32(question + 20) & kSticks) != 0;
    if (sticks)
        toward = Without(toward, self + 100);
    else if (!isHeld)
    {
        if (Load32(question + 8) != 0)
            toward = ReadVector(kDown);
        else if (toward.z < zero)
            toward.z = Single(toward.z * Real(kLessDown));
        const Vector moves = ReadVector(question + 60);
        if (Single(moves.z * moves.z + Single(moves.x * moves.x + Single(moves.y * moves.y))) == zero)
            toward = ReadVector(kDown);
    }

    uint32_t count = 0;
    const double length = Length(toward);
    if (!(std::fabs(length) < tiny) && length != zero)
    {
        const double by = Single(one / length);
        toward = {Single(by * toward.x), Single(by * toward.y), Single(by * toward.z)};
        WriteVector(direction, toward);
        Vector way = toward;  // what is left of the direction
        const double against = Real(kAgainst);
        const auto Contact = [&](uint32_t which) {
            return Load32(Load32(body + 32) + uint32_t(int32_t(which) >> 16) * kPartSize) + uint32_t(int32_t(int16_t(which))) * kContactSize;
        };
        for (uint32_t i = 0; i < 3; ++i)
        {
            // The surface against which it goes the most. Each round begins without one: if none is found, that was all
            uint32_t pick = noContact;
            double most = Real(kLargest);
            ForEachContact(secondCursor, [&](uint32_t contact) {
                if (IsLeftOut(contact) || (sticks && standsOn != kNone && standsOn != Load32(contact + 16)))
                    return false;
                Copy(normal, contact + 36, 12);
                const Vector n = ReadVector(normal);
                const double left = Single(way.x * n.x + Single(way.z * n.z + Single(way.y * n.y)));
                const double all = Single(n.z * toward.z + Single(n.x * toward.x + Single(n.y * toward.y)));
                if (hasOwnUp)
                    Call(ctx, base, matrix3x3_transform_vector_transposed, axes, normal, normal);
                if (!onlyNear && hasOwnUp && !(Real(normal + 8) > leastUp))
                    return false;
                if (left < against && left < most && all < against)
                {
                    pick = Load32(secondCursor + 8);
                    most = left;
                }
                return false;
            });
            if (pick >> 16 == 0xFFFF && count == 0 && isHeld)
                ForEachContact(thirdCursor, [&](uint32_t contact) {
                    // It must be held by something: takes the first one
                    if (IsLeftOut(contact))
                        return false;
                    pick = Load32(thirdCursor + 8);
                    most = minusOne;
                    const Vector n = ReadVector(contact + 36);
                    toward = {Single(n.x * minusOne), Single(n.y * minusOne), Single(n.z * minusOne)};
                    WriteVector(direction, toward);
                    way = toward;
                    return true;
                });
            if (pick >> 16 == 0xFFFF)
                break;
            Store32(contactOut, pick);
            Store32(chosen + count * 4, pick);
            ++count;
            if (count == 1)
            {
                // Along this surface
                const Vector n = ReadVector(Contact(pick) + 36);
                way = {Single(toward.x - Single(n.x * most)), Single(toward.y - Single(n.y * most)), Single(toward.z - Single(n.z * most))};
            }
            else if (count == 2)
            {
                // Along the edge between the two
                const Vector a = ReadVector(Contact(Load32(chosen)) + 36), b = ReadVector(Contact(Load32(chosen + 4)) + 36);
                Vector edge = {Single(b.z * a.y - Single(a.z * b.y)), Single(a.z * b.x - Single(b.z * a.x)), Single(b.y * a.x - Single(a.y * b.x))};
                const double size = Single(std::sqrt(Single(edge.x * edge.x + Single(edge.z * edge.z + Single(edge.y * edge.y)))));
                if (!(std::fabs(size) < tiny))
                {
                    const double share = Single(one / size);
                    edge = {Single(share * edge.x), Single(edge.y * share), Single(edge.z * share)};
                }
                const double along = Single(edge.x * toward.x + Single(edge.z * toward.z + Single(edge.y * toward.y)));
                way = {Single(edge.x * along), Single(edge.y * along), Single(edge.z * along)};
            }
        }
        Call(ctx, base, contact_get_slide_direction, self, question, hasOwnUp ? axes : 0u, usesOwn, direction, chosen, count, normalOut);
    }

    // Whom does it touch? A character counts more than a thing. And how hard does it hit something? That is only worked out for
    // those who ask for near contacts
    const double reach = Single(Real(question + 32) + Real(Load32(question) + 12));
    const bool isNearOnly = (Load32(question + 20) & kOnlyNear) != 0;
    ForEachContact(cursor, [&](uint32_t contact) {
        const Vector n = ReadVector(contact + 36);
        const double strength = -Single(n.x * wanted.x + Single(n.z * wanted.z + Single(n.y * wanted.y)));
        if (isNearOnly && Real(contact + 32) < Single(reach - small) && strength > Real(strengthOut))
            StoreFloat(strengthOut, strength);
        const uint32_t other = Load32(contact + 20);
        if (other != kNone && (Load32(objectOut) == kNone || IsBiped(other)))
            Store32(objectOut, other);
        return false;
    });
    if (count == 0)
        return 0;
    return isHeld || Real(normalOut + 8) > leastUp ? 1 : 0;
})
