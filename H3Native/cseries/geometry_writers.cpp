// Geometry: lines and boxes, points and triangles, spheres and polygons, and curves through points.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209E400, real_rectangle3d_contains_point);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::vectors;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kTriangleEpsilon = 0x8273A1C4;  // -0.0001
    constexpr uint32_t kPlaneAxes = 0x8203AB30;  // which two axes are left when one is dropped, for each axis and side (6 bytes each)

    // a1 * a2 + b1 * b2 + c1 * c2, rounded after each step as the original did
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
}

// Which part of a line is in a box? Gives where the line comes in and where it goes out.
//   In:  r3 box {smallest and largest x, y, z}; r4 where the line begins; r5 direction; f1 length; r7 where to put where it comes in; r8 where
//          it goes out
//   Out: r3 = 1, or 0 when it misses the box
// (name unconfirmed)
H3_REPLACE_INT(8209E280, segment_clip_to_bounds, {
    const uint32_t box = ctx.r3.u32, begin = ctx.r4.u32, way = ctx.r5.u32, enterAt = ctx.r7.u32, leaveAt = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double length = ctx.f1.f64;
    // The quick way: are both ends inside? Then the whole line is
    if (True(Call(ctx, base, real_rectangle3d_contains_point, begin, box)))
    {
        const uint32_t end = frame.Address(0);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(end + i, Single(Real(way + i) * length + Real(begin + i)));
        if (True(Call(ctx, base, real_rectangle3d_contains_point, end, box)))
        {
            StoreFloat(enterAt, Real(kZero));
            StoreFloat(leaveAt, length);
            return 1;
        }
    }
    // Else begin with the whole line, and cut it at each pair of walls
    double enter = Real(kZero), leave = length;
    bool misses = false;
    for (uint32_t i = 0; i < 3 && !misses; i++)
    {
        const double along = Real(way + i * 4), from = Real(begin + i * 4), least = Real(box + i * 8), most = Real(box + i * 8 + 4);
        // It runs along these walls: either it is between them all the way, or never
        if (ppc::Abs(along) < Real(kAlmostNothing))
        {
            misses = from < least || from > most;
            continue;
        }
        // Where does it meet the two walls? The nearer one is where it comes in. When it is out before it is in, it misses the box
        const double perStep = Single(Real(kOne) / along);
        const double toLeast = Single(Single(least - from) * perStep), toMost = Single(Single(most - from) * perStep);
        const bool isForward = along > Real(kZero);
        enter = std::max(enter, isForward ? toLeast : toMost);
        leave = std::min(leave, isForward ? toMost : toLeast);
        misses = enter > leave;
    }
    StoreFloat(enterAt, enter);
    StoreFloat(leaveAt, leave);
    return !misses;
})

namespace
{
    // To look at a flat shape in space as if it were drawn on paper, one of the three directions is left out: the one in which the shape's
    // normal (the direction straight up from it) is longest, so that as much as possible stays. Which two are left, as offsets (x 0, y 4, z 8)?
    // The table also says in which order, so that the corners go round the right way
    struct FlatAxes
    {
        uint32_t first, second;
    };
    FlatAxes LeaveOneOut(uint32_t normal)
    {
        const double x = ppc::Abs(Real(normal)), y = ppc::Abs(Real(normal + 4)), z = ppc::Abs(Real(normal + 8));
        const uint32_t longest = !(z < y) && !(z < x) ? 2 : !(y < x) ? 1 : 0;
        const uint32_t entry = kPlaneAxes + (longest * 2 + (Real(normal + longest * 4) > Real(kZero) ? 1 : 0)) * 6;
        return {SignedShort(entry) * 4, SignedShort(entry + 2) * 4};
    }
}

// Is a point in a triangle? And where: gives how far it is towards the second and third corner, 0 to 1 each. With that anything known at the
// corners (such as light) can be worked out for the point.
//   In:  r3 point; r4, r5, r6 corners; r7 and r8 where to put the two numbers (0 when it is outside)
//   Out: f1 = how far it is inside, less than 0 outside
// (name unconfirmed)
H3_REPLACE_FLOAT(822B7C90, triangle_point_barycentric, {
    const uint32_t point = ctx.r3.u32, corner = ctx.r4.u32, secondCorner = ctx.r5.u32, thirdCorner = ctx.r6.u32, towardsSecond = ctx.r7.u32,
                   towardsThird = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The way from the first corner to the point, two edges, and what is straight up from the triangle. The original leaves all of them on the
    // stack; so do we
    const uint32_t way = ctx.r1.u32 - 80, edge = ctx.r1.u32 - 96, otherEdge = ctx.r1.u32 - 64, up = ctx.r1.u32 - 48;
    for (uint32_t i = 0; i < 12; i += 4)
    {
        const double from = Real(corner + i), toPoint = Single(Real(point + i) - from), toSecond = Single(Real(secondCorner + i) - from);
        StoreFloat(otherEdge + i, Single(Real(thirdCorner + i) - from));
        StoreFloat(way + i, toPoint);
        StoreFloat(edge + i, toSecond);
    }
    WriteVector(up, Cross(ReadVector(edge), ReadVector(otherEdge)));
    const FlatAxes axes = LeaveOneOut(up);
    const double wayA = Real(way + axes.first), wayB = Real(way + axes.second), edgeA = Real(edge + axes.first), edgeB = Real(edge + axes.second);
    const double otherA = Real(otherEdge + axes.first), otherB = Real(otherEdge + axes.second), nearlyZero = Real(kTriangleEpsilon);
    // Outside, both numbers are 0
    StoreFloat(towardsSecond, Real(kZero));
    StoreFloat(towardsThird, Real(kZero));
    // On which side of the first edge is the point? And of the second?
    const double third = Single(wayB * edgeA - Single(edgeB * wayA));
    if (!(third > nearlyZero))
        return float(third);
    const double second = Single(otherB * wayA - Single(wayB * otherA));
    double inside = std::min(third, second);
    if (!(second > nearlyZero))
        return float(inside);
    // And of the third: both numbers together may not be more than the triangle's size (which is twice its area)
    const double both = Single(second + third), size = Single(otherB * edgeA - Single(otherA * edgeB));
    inside = std::min(inside, Single(size - both));
    // A triangle that is nearly a line has no inside
    const bool isLine = !(size < nearlyZero) && !(size > Real(kAlmostNothing));
    if (isLine || both > Single(size + Real(kAlmostNothing)))
        return float(inside);
    // Divide by the size, so that they are 0 to 1
    const double perSize = Single(Real(kOne) / size);
    StoreFloat(towardsSecond, Single(perSize * second));
    StoreFloat(towardsThird, Single(perSize * third));
    return float(inside);
})

// Moves a number towards a goal like a real thing: it speeds up, and brakes in time. For something that repeats (an angle) it takes the
// shorter way.
//   In:  r3 number; r4 its speed; f1 goal; f2 seconds; f3 how fast it can speed up; f4 how fast it can be; f5 the smallest value (the largest
//          is 1); on the stack: 1 when it repeats
//   Out: r3 = 1 when it is there, else 0
// (name unconfirmed)
H3_REPLACE_INT(8211A078, value_approach_target, {
    const uint32_t number = ctx.r3.u32, speedAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double goal = ctx.f1.f64, seconds = ctx.f2.f64, gain = ctx.f3.f64, fastest = ctx.f4.f64, least = ctx.f5.f64,
                 one = Real(kOne), two = Real(kRealTwo), half = Real(kHalf);
    const bool repeats = Load8(ctx.r1.u32 + 87) != 0;
    const double now = Real(number), speed = Real(speedAt), range = Single(one - least);
    const auto Within = [&](double value) { return value < least ? least : value > one ? one : value; };
    // How far is it still? When that is more than half way round, the other way is shorter
    double distance = Single(goal - now);
    if (repeats)
    {
        const double halfRange = Single(range * half);
        if (distance > halfRange)
            distance = -Single(halfRange * two - distance);
        else if (distance < ppc::Neg(halfRange))
            distance = Single(halfRange * two + distance);
    }
    // Is it there? It can be off by as much as one step can change
    const double perStep = Single(Single(seconds * seconds) * gain), miss = ppc::Abs(Single(speed * seconds - distance));
    if (!(miss > std::min(perStep, Single(seconds * fastest))))
    {
        StoreFloat(speedAt, Real(kZero));
        StoreFloat(number, Within(goal));
        return 1;
    }
    // How fast can it be so that it can still brake in time? That is the root of 2 times braking times distance
    const double square = Single(Single(ppc::Abs(distance) * gain) * two);
    double best = square < Single(fastest * fastest) ? Single(std::sqrt(square)) : fastest;
    if (distance < Real(kZero))
        best = ppc::Neg(best);
    // How much faster or slower should it get each second? Not more than it can
    double change = Single(Single(best - speed) / seconds);
    if (ppc::Abs(change) > gain)
    {
        const int32_t sign = change > 0 ? 1 : change < 0 ? -1 : 0;
        // The original leaves this on the stack; so do we
        Store64(ctx.r1.u32 - 16, uint64_t(int64_t(sign)));
        change = Single(sign * gain);
    }
    change = Single(change * seconds);
    // The new speed, and where it is then. (The original adds half of the change to the new speed; to the old one would be right)
    const double newSpeed = Single(change + speed);
    double next = Single(Single(change * half + newSpeed) * seconds + now);
    // Things that repeat go on from the other end
    if (repeats && next < least)
        next = Single(range + next);
    else if (repeats && next > one)
        next = Single(next - range);
    StoreFloat(speedAt, newSpeed);
    StoreFloat(number, Within(next));
    return 0;
})

// One entry of a motion tracker's list: works out how far the object is from the player, and counts its time down.
//   In:  r3 list (12 bytes each: object, distance squared, ticks left); r4 which one; r5 the player's place
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82133A60, motion_tracker_update_object, {
    const uint32_t list = ctx.r3.u32, which = ctx.r4.u32, place = ctx.r5.u32;
    constexpr uint32_t kEntryBytes = 12;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t entry = list + which * kEntryBytes, origin = frame.Address(0);
    Call(ctx, base, object_get_origin, Load32(entry), origin);
    // By Pythagoras, but without the root
    const double x = Single(Real(place) - Real(origin)), y = Single(Real(place + 4) - Real(origin + 4)),
                 z = Single(Real(place + 8) - Real(origin + 8));
    const int32_t ticks = int32_t(Load32(entry + 8));
    StoreFloat(entry + 4, Sum(z, z, x, x, y, y));
    if (ticks > 0)
        Store32(entry + 8, uint32_t(ticks - 1));
    return ctx.r3.u32;
})

// Whether a sphere touches a flat surface with several corners, for footprints and other decals.
//   In:  r3 surface {+4 plane, +8 middle, +20 radius around it, +28 how many corners, +32 corners}; r4 {+16 planes, 16 bytes each}; r5 the
//          sphere's middle; f1 its radius
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82229758, sphere_touches_polygon, {
    const uint32_t surface = ctx.r3.u32, shapes = ctx.r4.u32, center = ctx.r5.u32;
    constexpr uint32_t kPlaneBytes = 16, kCornerBytes = 12;
    ppc::FlushModeOff flushModeOff(ctx);
    const double radius = ctx.f1.f64, x = Real(center), y = Real(center + 4), z = Real(center + 8);
    // How far is it from the surface's plane?
    const uint32_t plane = Load32(shapes + 16) + Load32(surface + 4) * kPlaneBytes;
    const double above = Single(Sum(y, Real(plane + 4), x, Real(plane), z, Real(plane + 8)) - Real(plane + 12));
    if (!(ppc::Abs(above) < radius))
        return 0;
    // And is it near enough to the surface at all? Compare the squares: that saves a square root
    const double toX = Single(Real(surface + 8) - x), toY = Single(Real(surface + 12) - y), toZ = Single(Real(surface + 16) - z);
    const double reach = Single(Real(surface + 20) + radius);
    if (!(Sum(toY, toY, toZ, toZ, toX, toX) < Single(reach * reach)))
        return 0;
    // The point of the plane that is nearest to the sphere. The original has it on its stack, and behind it the corners; so do we
    const uint32_t nearest = ctx.r1.u32 - 1056, flat = ctx.r1.u32 - 1040;
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(nearest + i, Single(Real(plane + i) * -above + Real(center + i)));
    // Now make all of it flat, so that two numbers for each point are enough
    const FlatAxes axes = LeaveOneOut(plane);
    const double a = Real(nearest + axes.first), b = Real(nearest + axes.second);
    const int32_t count = int32_t(Load32(surface + 28));
    for (int32_t i = 0; i < count; i++)
    {
        const uint32_t corner = Load32(surface + 32) + uint32_t(i) * kCornerBytes;
        StoreFloat(flat + uint32_t(i) * 8, Real(corner + axes.first));
        StoreFloat(flat + uint32_t(i) * 8 + 4, Real(corner + axes.second));
    }
    // The sphere cuts the plane in a circle. How large is it? By Pythagoras
    const double circle = Single(std::sqrt(Single(radius * radius - Single(above * above)))), circleSquared = Single(circle * circle);
    // For each edge: is the circle completely on its outer side?
    for (int32_t i = 0; i < int16_t(count); i++)
    {
        // The edge goes from this corner to the next one; after the last comes the first
        const uint32_t from = flat + uint32_t(i) * 8, to = flat + (i + 1 < int16_t(count) ? uint32_t(i + 1) * 8 : 0);
        const double alongA = Single(Real(to) - Real(from)), alongB = Single(Real(to + 4) - Real(from + 4));
        const double wayA = Single(a - Real(from)), wayB = Single(b - Real(from + 4));
        const double length = Single(alongA * alongA + Single(alongB * alongB));
        // Above 0 the middle is on the outer side. Then how far? All of it squared, to save a root
        const double outside = Single(wayA * alongB - Single(wayB * alongA));
        if (length != 0.0 && outside > 0.0 && Single(outside * outside) > Single(length * circleSquared))
            return 0;
    }
    return 1;
})

// Gives a point on a smooth curve through four points, for a moment between them.
//   In:  r3 where to put it; r4 to r7 the points; f1 time of the first; f2 time between two; f3 moment
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822962D0, points_interpolate_cubic, {
    const uint32_t out = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32, fourth = ctx.r7.u32;
    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0
    ppc::FlushModeOff flushModeOff(ctx);
    const double begin = ctx.f1.f64, step = ctx.f2.f64, twoSteps = Single(step * Real(kRealTwo)), threeSteps = Single(step * Real(kRealThree));
    // How long is it since the first, the second and the third point?
    const double sinceFirst = Single(ctx.f3.f64 - begin), sinceSecond = Single(ctx.f3.f64 - Single(begin + step));
    const double sinceThird = Single(ctx.f3.f64 - Single(twoSteps + begin)), perStep = Single(Real(kOne) / step);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        // How much does it change from one point to the next, and how much does that change itself change?
        const double change = Single(Real(second + i) - Real(first + i)), secondChange = Single(Real(third + i) - Real(second + i));
        const double thirdChange = Single(Real(fourth + i) - Real(third + i));
        const double bend = Single(secondChange - change), secondBend = Single(thirdChange - secondChange);
        // Put them together into one smooth curve. This is a well-known formula (Newton's, with divided differences)
        const double bends = Single(Single(sinceThird * Single(secondBend - bend)) / threeSteps);
        const double slopes = Single(Single(Single(bends + bend) * sinceSecond) / twoSteps);
        StoreFloat(out + i, Single(Single(Single(slopes + change) * perStep) * sinceFirst + Real(first + i)));
    }
    return out;
})
