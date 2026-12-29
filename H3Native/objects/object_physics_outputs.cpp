// Physics of vehicles: springs, how fast the two tracks of a tank go, and how far something that flies leans.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // (f1 y, f2 x -> f1)

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS8;
    using objects::Single;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001

    constexpr uint32_t kMinusOne = 0x82032938;

    // A number without its sign
    double Size(double number)
    {
        return number < Real(kZero) ? -number : number;
    }
}

// Gives the numbers for a spring that pulls something to a place, and is slowed down so that it doesn't swing for ever.
//   In:  r3 record {+8 definition, +28 place, +56 where it should be, +88 velocity}; r4 to r7 where to put the place, the goal, how it is
//          slowed down, and how it is pulled (x, y, z each)
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82367C28, physics_body_get_spring_vectors, {
    const uint32_t record = ctx.r3.u32, placeOut = ctx.r4.u32, goalOut = ctx.r5.u32, slowedOut = ctx.r6.u32, pullOut = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t lastOfGoal = Load32(record + 64);
    Copy(placeOut, record + 28, 12);
    Copy(goalOut, record + 56, 12);
    Copy(slowedOut, record + 88, 12);
    // The definition {+48 and +60 how far ahead to look, +52 how much to slow down, +56 how strong the spring is}
    const uint32_t definition = TagData(Load32(record + 8));
    const double ahead = Single(Real(definition + 60) * Real(definition + 48));
    for (uint32_t axis = 0; axis < 12; axis += 4)
    {
        // Where will it be in a moment if it goes on like this? The farther that is from the goal, the more it is pulled
        const double speed = Real(slowedOut + axis), reached = Single(speed * ahead + Real(placeOut + axis));
        StoreFloat(pullOut + axis, Single(Single(Real(goalOut + axis) - reached) * Real(definition + 56)));
        // The faster, the more it is slowed down
        StoreFloat(slowedOut + axis, Single(speed * Real(definition + 52)));
    }
    return lastOfGoal;
})

// Gives how fast the left and the right track of a tank go. To turn, one goes faster than the other; or one forward and one backwards.
//   In:  r3 state {+4 speed, +12 gear, +24 how much it turns}; r4 vehicle; r5 and r6 where to put left and right
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8236FE10, tank_get_track_speeds, {
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, leftOut = ctx.r5.u32, rightOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The part of the definition that is only for tanks {+12 and +28 how much it can turn, +52 how many gears, +56 those, 68 bytes each}
    const uint32_t tank = Load32(TagData(Load32(Data(ctx, vehicle))) + 788), gear = Signed8(Load8(state + 12));
    // How fast is it in this gear?
    const bool hasGear = int32_t(gear) >= 0 && int32_t(gear) < int32_t(Load32(tank + 52));
    const double speed = Single(Real(state + 4) * (hasGear ? Real(Load32(tank + 56) + gear * 68 + 56) : Real(kZero)));
    // How much does it turn, as a part of what it can? In the first gear that is another number. Not 0, as it divides by it
    const double most = Real(tank + (gear == 0 ? 28 : 12)), least = Real(kThousandth);
    const double turn = Single(Real(state + 24) / (most > least ? most : least));
    // The more it turns, the less it goes straight on. One side gets the turn taken away, the other one gets it added
    const double aside = Single(Size(speed) * turn), straight = Single(Real(kOne) - Size(turn));
    StoreFloat(leftOut, Single(straight * speed - aside));
    StoreFloat(rightOut, Single(straight * speed + aside));
    return state;
})

// Gives how the pilot of a VTOL (a Hornet) steers: forward, sideways, and up or down.
//   In:  r3 vehicle {+400 where the pilot looks, +496 how they steer, +664 what it is on, or NONE}; r4 where to put it (three numbers, -1 to
//          1)
//   Out: r3 is a leftover
// (name after what it does; the kind of vehicle is known from vehicle_step, 0x820F1B88, and from its tag)
H3_REPLACE_INT(82375980, vtol_get_steering, {
    const uint32_t vehicle = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, vehicle), settings = Load32(TagData(Load32(data)) + 872), owner = Load32(data + 664);
    Copy(out, data + 496, 12);
    const double one = Real(kOne), minusOne = Real(kMinusOne);
    double lift;
    if (Load32((owner != kNone ? Data(ctx, owner) : data) + 364) != kNone)
    {
        // An actor steers it {+364}: they say themselves how far up or down
        lift = Real(data + 504);
    }
    else
    {
        // A player: by how far up or down they look. The height and the length of the part on the ground (by Pythagoras) give the angle
        const double x = Real(data + 400), y = Real(data + 404);
        ctx.f1.f64 = Real(data + 408);
        ctx.f2.f64 = Single(std::sqrt(Single(x * x + Single(y * y))));
        Call(ctx, base, game_atan2);
        const double angle = Single(ctx.f1.f64);
        // The definition has where up {+28} and down {+36} begin, and at what angle each is as strong as it can be {+24, +32}
        const bool isUp = angle > Real(settings + 28);
        const uint32_t limits = settings + (isUp ? 24 : 32);
        const double most = Real(limits), begin = Real(limits + 4);
        // Straight ahead: neither
        if (!isUp && !(angle < begin))
        {
            StoreFloat(out + 8, Real(kZero));
            return ctx.r3.u32;
        }
        // Hardly any room between both: at once as strong as it can be
        const double room = Single(most - begin);
        lift = room > Real(kThousandth) ? Single(Single(angle - begin) / room) : isUp ? one : minusOne;
    }
    // Keep it between -1 and 1
    StoreFloat(out + 8, !(lift > minusOne) ? minusOne : lift < one ? lift : one);
    return ctx.r3.u32;
})

#endif
