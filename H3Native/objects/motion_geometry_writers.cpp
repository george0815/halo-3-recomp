// Geometry for moving about: the way around something round, a change of speed that isn't too fast, and points of an animation.
//
// The functions round after each step like the original, so that the results are the same to the last bit.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using cseries::vectors::ReadVector;
    using cseries::vectors::Vector;
    using cseries::vectors::WriteVector;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kMargin = 0x82000A7C, kMinusOne = 0x82032938;  // 1 / 256 and -1

    // a1 * a2 + b1 * b2 + c1 * c2, rounded after each step as the console did it
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
}

// Gives the two directions from a point that just touch a circle: to go past it on one side or on the other. All as seen from above.
//   In:  r3 circles {+12 the first, 20 bytes each: +8 center, +16 radius}; r4 which; r5 point; f1 how much larger; r7 and r8 where to put the
//          directions (x, y), turned clockwise and counterclockwise; r9 where to put how far it is to where they touch
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820D0980, circle_tangent_directions, {
    const uint32_t circles = ctx.r3.u32, number = ctx.r4.u32, point = ctx.r5.u32, clockwiseOut = ctx.r7.u32, otherOut = ctx.r8.u32,
                   distanceOut = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t circle = circles + 12 + uint32_t(Signed16(number)) * 20;
    const double zero = Real(kZero), one = Real(kOne);
    // The way from the point to the center, and by Pythagoras how long it is
    double y = Single(Real(circle + 12) - Real(point + 4)), x = Single(Real(circle + 8) - Real(point));
    const double length = Single(std::sqrt(Single(x * x + Single(y * y))));
    // The point is right in the center: straight to both sides
    if (ppc::Abs(length) < Real(kAlmostNothing) || !(length > zero))
    {
        StoreFloat(clockwiseOut, zero);
        StoreFloat(distanceOut, zero);
        StoreFloat(clockwiseOut + 4, Real(kMinusOne));
        StoreFloat(otherOut, zero);
        StoreFloat(otherOut + 4, one);
        return circles;
    }
    // Make the way 1 long
    const double inverse = Single(one / length);
    x = Single(inverse * x);
    y = Single(inverse * y);
    // The radius (a bit larger) divided by the distance is the sine of the angle between the way to the center and the direction that just
    // touches. Inside the circle: at most a right angle
    const double size = Single(Single(Single(Real(circle + 16) + ctx.f1.f64) + Real(kMargin)) * inverse), sine = size > one ? one : size;
    // The cosine, by Pythagoras: sine and cosine squared make 1
    const double cosine = Single(std::sqrt(Single(ppc::Fnmsub(sine, sine, one))));
    StoreFloat(distanceOut, Single(cosine * length));
    // Turn the way to the center by this angle, once to each side
    StoreFloat(clockwiseOut, Single(ppc::Fnmsub(ppc::Neg(sine), y, Single(cosine * x))));
    StoreFloat(clockwiseOut + 4, Single(ppc::Neg(sine) * x + Single(cosine * y)));
    StoreFloat(otherOut, Single(ppc::Fnmsub(sine, y, Single(cosine * x))));
    StoreFloat(otherOut + 4, Single(sine * x + Single(cosine * y)));
    return circles;
})

// Gives by how much a vector has to change in each second to become another one in a time, but not more than allowed. (Probably both are
// velocities, and it gives how much faster something must become.)
//   In:  r3 the vector now; r4 the one that it shall become; r7 where to put the change; f1 the most that is allowed in the direction of the
//          new one; f2 the most to the side of it, and away from it; f3 how many seconds
//   Out: r3 = r7
// (name unconfirmed)
H3_REPLACE_INT(82366700, vector_toward_point_clamped, {
    const uint32_t now = ctx.r3.u32, wanted = ctx.r4.u32, out = ctx.r7.u32;
    const double mostAhead = ctx.f1.f64, mostElse = ctx.f2.f64, seconds = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const double perSecond = Single(Real(kOne) / seconds);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(out + axis, Single(Real(wanted + axis) - Real(now + axis)));
    const Vector change = {Single(Real(out) * perSecond), Single(Real(out + 4) * perSecond), Single(Real(out + 8) * perSecond)};
    WriteVector(out, change);
    // How much do the two go the same way? (By the dot product)
    double most = mostElse;
    const auto goal = ReadVector(wanted);
    if (const double ahead = Sum(change.x, goal.x, change.y, goal.y, change.z, goal.z); ahead > Real(kAlmostNothing))
    {
        // Divided by both lengths this would be the cosine of the angle between the two. All squared, so that it needs no roots.
        // From 0 to 1: that part of the way from the one limit to the other
        const double changeSquared = Sum(change.y, change.y, change.z, change.z, change.x, change.x);
        const double goalSquared = Sum(goal.z, goal.z, goal.y, goal.y, goal.x, goal.x);
        const double cosineSquared = Single(Single(Single(ahead * ahead) / changeSquared) / goalSquared);
        most = Single(cosineSquared * Single(mostAhead - mostElse) + mostElse);
    }
    // More than allowed? Then make it shorter, in the same direction. It compares the squares: that saves the root
    const double squared = Sum(change.y, change.y, change.z, change.z, change.x, change.x);
    if (squared > Single(most * most))
    {
        const double part = Single(most / Single(std::sqrt(squared)));
        WriteVector(out, {Single(change.x * part), Single(change.y * part), Single(change.z * part)});
    }
    return out;
})

// Gives a point from a list in an animation's data, and how far it is from there to the next one.
//   In:  r3 animation {+0 data, +4 header, +10 how many points}; r4 which; r5 where to put the point; r6 where to put how far
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822FCF70, keyframe_position_and_delta, {
    const uint32_t animation = ctx.r3.u32, number = ctx.r4.u32, pointOut = ctx.r5.u32, wayOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Copy(pointOut, kZeroVector, 12);
    Copy(wayOut, kZeroVector, 12);
    const uint32_t header = Load32(animation + 4);
    if (Load16(header + 4) == 0)
        return animation;
    // Where does the list begin? The parts of the data follow each other: add up how long those before it are
    const uint32_t before =
        SignedShort(header + 6) + SignedShort(header + 2) + Signed8(Load8(header + 1)) + Load32(header + 12) + Signed8(Load8(header));
    const uint32_t point = Load32(animation) + before + number * 12;
    Copy(pointOut, point, 12);
    // After the last one there is no next
    if (int32_t(number + 1) < int16_t(Load16(animation + 10)))
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(wayOut + axis, Single(Real(point + 12 + axis) - Real(point + axis)));
    return animation;
})
