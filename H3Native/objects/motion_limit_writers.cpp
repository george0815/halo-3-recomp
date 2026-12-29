// Limits for moving objects: slowing down on the ground, hovering at a height, and a ball around a box.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using cseries::vectors::ReadVector;
    using cseries::vectors::Vector;
    using cseries::vectors::WriteVector;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kMostForce = 0x82024F00;  // pi, half a turn
    constexpr uint32_t kLeastSlope = 0x82029244;  // 0.7853982
    constexpr uint32_t kForceSlope = 0x82021734;  // 14.0
    constexpr uint32_t kForceBase = 0x820587C8;  // 4.712389
    constexpr uint32_t kNoSurface = 0x82022024;  // the lowest number there is
    constexpr uint32_t kLooseSlope = 0x82029730;  // 0.72

    // a1 * a2 + b1 * b2 + c1 * c2, rounded after each step as the console did it
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }

    // Whether a number is above, below or at 0: 1, -1 or 0
    int32_t Sign(double number)
    {
        return number == Real(kZero) ? 0 : number < Real(kZero) ? -1 : 1;
    }

    // A number, but not farther from 0 than "most"
    double Limit(double number, double most)
    {
        const double atLeast = number > -most ? number : -most;
        return atLeast < most ? atLeast : most;
    }
}

// Slows a creature down that slides over the ground: the flatter the ground, the more. On steep ground it goes on sliding.
//   In:  r3 object {+160 physics body, +352 flags}; r4 its velocity (x, y, z), is changed
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820EBE68, creature_slope_slow, {
    const uint32_t object = ctx.r3.u32, velocity = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, object);
    if (Load32(data + 160) == kNone)
        return object;
    const double zero = Real(kZero), one = Real(kOne), strength = Real(TagData(Load32(data)) + 424);
    if (strength == zero)
        return object;
    // How flat must the ground be? The normal of a surface (the direction it faces) is 1 long: the more upright it is, the flatter the surface
    const double least = Real((Load8(data + 352) & 4) != 0 ? kLooseSlope : kCreatureSlope);
    double flattest = Real(kNoSurface);
    // Go through all places where it touches something {+0 (byte) begun, +4 object, +8 which piece of its physics, +10 which place}
    Store32(frame.Address(4), object);
    Store16(frame.Address(8), 0);
    Store16(frame.Address(10), 0xFFFF);
    Store8(frame.Address(0), 0);
    Call(ctx, base, object_contact_iterator_next, frame.Address(0));
    while (True(Call(ctx, base, object_contact_iterator_is_valid, frame.Address(0))))
    {
        // A piece has 72 bytes {+0 those places}, a place 68 bytes {+36 the normal}
        const uint32_t itsBody = Load32(Data(ctx, Load32(frame.Address(4))) + 160);
        const uint32_t pieces = Load32(Element(Load32(kPhysicsBodies), itsBody, 144) + 32);
        const uint32_t place = Load32(pieces + SignedShort(frame.Address(8)) * 72) + SignedShort(frame.Address(10)) * 68;
        // Look for the one that faces up the most: that is what it stands on
        if (Real(place + 44) > flattest)
        {
            Copy(frame.Address(16), place + 36, 12);
            flattest = Real(frame.Address(24));
        }
        Call(ctx, base, object_contact_iterator_next, frame.Address(0));
    }
    if (!(flattest > least))
        return ctx.r3.u32;
    // How much slower does it get in this tick? 1 on level ground, 0 on the steepest; times the strength and how long a tick is
    const double byGround = Single(Single(flattest - least) / Single(one - least));
    const double slower = ClampToUnit(Single(Single(byGround * Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8)) * strength)),
                 rest = Single(one - slower);
    // The part of the velocity that goes into the ground, or away from it, stays. Only what goes along it gets less
    const auto speed = ReadVector(velocity), normal = ReadVector(frame.Address(16));
    const double into = -Sum(speed.y, normal.y, speed.x, normal.x, speed.z, normal.z);
    const auto Slow = [&](double number) {
        const double stays = Single(number * into);
        return Single(Single(Single(number - stays) * rest) + stays);
    };
    WriteVector(velocity, {Slow(speed.x), Slow(speed.y), Slow(speed.z)});
    return ctx.r3.u32;
})

// Adds the push that lets something float at its height: it gets faster at first, and slower in time, so that it stops just there.
//   In:  r3 engine {+0 object, +92 how heavy}; r4 gravity (x, y, z); r5 the push so far (x, y, z), is changed; r6 1 it moves; f1 and f2 how
//          strong; f3 how far to go, below 0 the other way
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82366DA0, hover_push_add, {
    const uint32_t engine = ctx.r3.u32, gravity = ctx.r4.u32, push = ctx.r5.u32, moves = ctx.r6.u32;
    const double part = ctx.f1.f64, amount = ctx.f2.f64, distance = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), two = Real(kTwo);
    if (!(amount > zero))
        return engine;
    // All in the direction that is "up" for the object
    const uint32_t data = Data(ctx, Load32(engine));
    const auto up = ReadVector(data + 108);
    double speed, most;
    if (True(moves))
    {
        // How fast does it go up now?
        speed = Sum(Real(data + 136), up.y, Real(data + 140), up.z, Real(data + 132), up.x);
        most = Real(kMostForce);
    }
    else
    {
        // It doesn't move by itself: half of what gravity does to it
        speed = Single(Sum(up.y, Real(gravity + 4), Single(up.z + one), Real(gravity + 8), Real(gravity), up.x) * half);
        most = Real(kForceBase);
        // It goes the wrong way: allow a stronger push, the faster it goes
        if ((distance > zero) != (speed > zero))
        {
            const double size = ppc::Abs(speed), least = Real(kLeastSlope), highest = Real(kMostForce);
            const double limited = !(size > least) ? least : size < highest ? size : highest;
            most = Single(Single(limited - least) * Real(kForceSlope) + most);
        }
    }
    const int32_t way = Sign(distance);
    // The original leaves this number below its part of the stack; so do we
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(way)));
    // How fast may it be, to be able to stop in time? As in the textbook: the root of 2 * acceleration * way
    double wanted = Single(Single(std::sqrt(Single(Single(ppc::Abs(distance) * most) * two))) * Single(double(way)));
    // Nearly there: just as fast as is needed to be there in two ticks
    const double tick = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    if (way == Sign(wanted) && ppc::Abs(distance) < Single(Single(ppc::Abs(wanted) * tick) * two))
        wanted = Single(Single(distance / tick) * half);
    // The change of speed that this needs, but not more than allowed
    const double change = Limit(Single(Single(wanted - speed) * Single(one / tick)), most);
    const double strength = Single(Single(Single(Real(engine + 92) * change) * part) * amount);
    const auto before = ReadVector(push);
    WriteVector(push, {Single(up.x * strength + before.x), Single(up.y * strength + before.y), Single(up.z * strength + before.z)});
    return engine;
})

// Gives a ball around the eight corners of a box.
//   In:  r3 corners (x, y, z each); r5 where to put the center; r6 where to put the radius
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82577AA8, corners_bounding_sphere, {
    const uint32_t corners = ctx.r3.u32, centerOut = ctx.r5.u32, radiusOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), half = Real(kHalf);
    Vector points[8];
    for (uint32_t i = 0; i < 8; i++)
        points[i] = ReadVector(corners + i * 12);
    // Which two are the farthest apart? Compare each with each, by Pythagoras. The squares are good enough for that
    double farthest = zero;
    const Vector *first = points, *second = points;
    for (const Vector* a = points; a < points + 7; a++)
    {
        for (const Vector* b = a + 1; b < points + 8; b++)
        {
            const double x = Single(a->x - b->x), y = Single(a->y - b->y), z = Single(a->z - b->z);
            const double squared = Sum(x, x, z, z, y, y);
            if (squared > farthest)
            {
                farthest = squared;
                first = a;
                second = b;
            }
        }
    }
    // The center is in the middle between them, and the radius half their distance
    const double radius = Single(Single(std::sqrt(farthest)) * half);
    const Vector center = {
        Single(Single(first->x + second->x) * half), Single(Single(first->y + second->y) * half), Single(Single(first->z + second->z) * half)};
    // The original leaves the center below its part of the stack; so do we
    WriteVector(ctx.r1.u32 - 48, center);
    Copy(centerOut, ctx.r1.u32 - 48, 12);
    // Is a corner still outside? Then make the ball larger
    double largest = zero;
    for (const Vector& point : points)
    {
        const double x = Single(center.x - point.x), y = Single(center.y - point.y), z = Single(center.z - point.z);
        const double away = Single(std::sqrt(Sum(z, z, x, x, y, y)));
        if (away > radius && away > largest)
            largest = away;
    }
    StoreFloat(radiusOut, largest > zero ? largest : radius);
    return corners;
})
