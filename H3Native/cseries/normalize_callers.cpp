// Vector maths for directions: work out "forward, left and up" of something, turn a direction step by step, find where a line touches a circle, how
// far away the nearest player is, unpack small vectors.
//
// To "normalize" a vector is to make it 1 long without changing its direction. Three such directions at right angles to each other are a "basis";
// together with a size and a position they are a matrix (13 numbers: size, forward, left, up, position). The cross product of two vectors is at right
// angles to both; it is how the third direction is found from two. When the two point the same way it is 0 long, so another direction has to be
// taken instead.
//
// All of it has to come out exactly as on the console, to the last bit, or saved films would go differently. So every single step is rounded as the
// original does it (Single), and in the original's order.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820BBCF0, basis_from_forward_with_up_fallback);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(8219CA28, basis_from_forward_and_up_axis);
H3_GAME_FUNCTION(8236DAA0, basis_from_forward_and_up);
H3_GAME_FUNCTION(8238CD68, matrix4x3_from_axis_matrix);
H3_GAME_FUNCTION(82575930, circle_tangent_point);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kRealPointEight = 0x82022510;  // 0.8
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealTwenty = 0x82032900;  // 20.0
    constexpr uint32_t kRealTurnScale = 0x82058948;  // 0.2380952
    constexpr uint32_t kRealRange400 = 0x82000958;  // 400.0
    constexpr uint32_t kAxisX = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kAxisZ = 0x8203AAE4;  // (0, 0, 1): up
    constexpr uint32_t kAxisY = 0x8203AAD8;  // (0, 1, 0): left

    constexpr uint32_t kEyeWeights = 0x820254C4;  // how bright red, green and blue look to the eye: 0.2126, 0.7152, 0.0722

    using namespace cseries::vectors;

    // Make a direction 1 long, and give how long it was. One without a length stays as it is and gives 0
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }
    double NormalizeFlat(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector2d_normalize, vector);
        return ctx.f1.f64;
    }

    // a1 * b1 + a2 * b2 + a3 * b3, added up in this order and rounded after each step
    double Sum(double a1, double b1, double a2, double b2, double a3, double b3)
    {
        return Single(a3 * b3 + Single(a2 * b2 + Single(a1 * b1)));
    }

    // Whether a direction is nearly the same as one of the axes
    bool IsNearly(const Vector& it, double x, double y, double z)
    {
        const double most = Real(kAlmostNothing);
        return std::fabs(Single(it.x - x)) < most && std::fabs(Single(it.y - y)) < most && std::fabs(Single(it.z - z)) < most;
    }
}

// Works out in which direction light comes, from the light of the three colors red, green and blue: each counts as
// much as the eye sees it (21, 72 and 7 percent).
//   In:  r3, r4 and r5 the light of the three colors; r6 where to put the direction
//   Out: f1 = its length before it was made one long
// (name unconfirmed)
H3_REPLACE_FLOAT(82161F78, weighted_vector_combine_normalize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t red = ctx.r3.u32, green = ctx.r4.u32, blue = ctx.r5.u32, out = ctx.r6.u32;
    const double ofRed = Real(kEyeWeights), ofGreen = Real(kEyeWeights + 4), ofBlue = Real(kEyeWeights + 8);
    const auto Weighed = [&](uint32_t at) { return Real(green + at) * ofGreen + Single(Real(red + at) * ofRed + Single(Real(blue + at) * ofBlue)); };
    // Each color has its x in the fourth number, y in the second and z in the third; x and y point the other way
    StoreFloat(out, Single(-Weighed(12)));
    StoreFloat(out + 4, Single(-Weighed(4)));
    StoreFloat(out + 8, Single(Weighed(8)));
    return Normalize(ctx, base, out);
})

// Works out forward and left from a direction and an up vector.
//   In:  r3 direction; r4 another one, in case the first has none; r5 up, or 0 to stay flat; r6 where to put forward and left (at +12)
//   Out: r3 = that address
// (name unconfirmed)
H3_REPLACE_INT(8236DAA0, basis_from_forward_and_up, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t direction = ctx.r3.u32, instead = ctx.r4.u32, up = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t left = out + 12;
    Copy(out, direction, 12);
    if (up != 0)
    {
        // Left is at right angles to up and forward. Then forward anew from left and up, so that all three are at right angles to each other
        WriteVector(left, Cross(ReadVector(up), ReadVector(direction)));
        Normalize(ctx, base, left);
        WriteVector(out, Cross(ReadVector(left), ReadVector(up)));
        Normalize(ctx, base, out);
        return out;
    }
    // Without an up everything is flat, and up is the sky
    const double zero = Real(kZero);
    StoreFloat(out + 8, zero);
    if (Normalize(ctx, base, out) == zero)
    {
        // It pointed straight up or down: take the other direction, or else the x axis
        Copy(out, instead, 12);
        StoreFloat(out + 8, zero);
        if (Normalize(ctx, base, out) == zero)
            Copy(out, kAxisX, 12);
    }
    // Left of a flat direction: turn it by a quarter, (x, y) becomes (-y, x)
    const double y = Real(out + 4), x = Real(out);
    StoreFloat(left, -y);
    StoreFloat(left + 4, x);
    StoreFloat(left + 8, zero);
    return out;
})

// Works out forward, left and up, so that all three are at right angles to each other. Forward counts most: up is changed to fit.
//   In:  r3 forward; r4 up; r5, r6 and r7 where to put forward, left and up
//   Out: r3 = the address for up
// (name unconfirmed)
H3_REPLACE_INT(820BBCF0, basis_from_forward_with_up_fallback, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t direction = ctx.r3.u32, sky = ctx.r4.u32, forward = ctx.r5.u32, left = ctx.r6.u32, up = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    Copy(forward, direction, 12);
    const double zero = Real(kZero);
    if (Normalize(ctx, base, forward) == zero)
        Copy(forward, kAxisX, 12);
    WriteVector(left, Cross(ReadVector(sky), ReadVector(forward)));
    if (Normalize(ctx, base, left) == zero)
    {
        // Up and forward point the same way: take the z axis for up, or the x axis when forward is the z axis itself
        const Vector it = ReadVector(forward);
        const bool isUpright = IsNearly(it, 0.0, 0.0, 1.0) || IsNearly(it, 0.0, 0.0, -1.0);
        Copy(frame.Address(0), isUpright ? kAxisX : kAxisZ, 12);
        WriteVector(left, Cross(ReadVector(frame.Address(0)), it));
        Normalize(ctx, base, left);
    }
    // The real up: at right angles to both
    WriteVector(up, Cross(ReadVector(forward), ReadVector(left)));
    Normalize(ctx, base, up);
    return up;
})

// Works out forward, left and up, so that all three are at right angles to each other. Up counts most: forward is changed to fit.
//   In:  r3 forward; r4 up; r5, r6 and r7 where to put forward, left and up
//   Out: r3 = the address for forward
// (name unconfirmed)
H3_REPLACE_INT(8219CA28, basis_from_forward_and_up_axis, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t direction = ctx.r3.u32, sky = ctx.r4.u32, forward = ctx.r5.u32, left = ctx.r6.u32, up = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    Copy(up, sky, 12);
    const double zero = Real(kZero);
    if (Normalize(ctx, base, up) == zero)
        Copy(up, kAxisZ, 12);
    WriteVector(left, Cross(ReadVector(up), ReadVector(direction)));
    if (Normalize(ctx, base, left) == zero)
    {
        // Up and forward point the same way: take the x axis for forward, or the z axis when up is the x axis itself
        const Vector it = ReadVector(up);
        const bool isForward = IsNearly(it, 1.0, 0.0, 0.0) || IsNearly(it, -1.0, 0.0, 0.0);
        Copy(frame.Address(0), isForward ? kAxisZ : kAxisX, 12);
        WriteVector(left, Cross(it, ReadVector(frame.Address(0))));
        Normalize(ctx, base, left);
    }
    // The real forward: at right angles to both
    WriteVector(forward, Cross(ReadVector(left), ReadVector(up)));
    Normalize(ctx, base, forward);
    return forward;
})

// Works out how far something moves towards a place in this tick: not faster than its speed allows. When it is far behind and has to go back, it may
// be faster.
//   In:  r3 the direction in which it goes now; r4 the way that is left; r5 where to put the step; r7 1 when it may be faster; r8 a byte to
//          set to 1 when it is; f1 speed
//   Out: r3 = 1 when that isn't the whole way, else 0
// (name unconfirmed)
H3_REPLACE_INT(822B19F8, direction_step_limited, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t heading = ctx.r3.u32, way = ctx.r4.u32, step = ctx.r5.u32, mayHurry = ctx.r7.u32, hurries = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    const double speed = ctx.f1.f64, seconds = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    // Which way, and how far is it?
    Copy(frame.Address(0), way, 12);
    const double distance = Normalize(ctx, base, frame.Address(0));
    const Vector towards = ReadVector(frame.Address(0));
    double most = Single(seconds * speed);
    if (True(mayHurry))
    {
        // Below 0 means that the place is behind it
        const Vector it = ReadVector(heading);
        if (Sum(it.z, towards.z, it.y, towards.y, it.x, towards.x) < Real(kZero) && distance > Real(kRealPointEight))
        {
            // The farther behind, the faster: from 0.8 on it grows to 1 at 5 units, squared, times 20 per second
            const double one = Real(kOne), grown = Single(Single(distance - Real(kRealPointEight)) * Real(kRealTurnScale));
            const double hurry = grown < one ? grown : one;
            // And tell the caller about it
            Store8(hurries, 1);
            most = Single(Single(Single(hurry * hurry) * Real(kRealTwenty)) * seconds + most);
        }
    }
    // It can't get there in this tick
    if (distance > most)
    {
        WriteVector(step, {Single(towards.x * most), Single(towards.y * most), Single(towards.z * most)});
        return 1;
    }
    // It can: go all the way
    Copy(step, way, 12);
    return 0;
})

// Works out how far a place where an AI character could stand is from where it is now, and in which direction, if it is less than 20 units.
//   In:  r3 place {+12 where, +40 the distance, +52 the direction}; r4 the choice {+85 whether it wants the direction, +1824 where the
//          character is}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82561B00, firing_position_measure_distance, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t place = ctx.r3.u32, choice = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t way = frame.Address(0);
    const double x = Single(Real(place + 12) - Real(choice + 1824));
    const double z = Single(Real(place + 20) - Real(choice + 1832));
    const double y = Single(Real(place + 16) - Real(choice + 1828));
    WriteVector(way, {x, y, z});
    // Compare the squares (20 * 20 = 400): that saves a square root
    if (Sum(x, x, z, z, y, y) < Real(kRealRange400))
    {
        StoreFloat(place + 40, Normalize(ctx, base, way));
        if (Load8(choice + 85) != 0)
            Copy(place + 52, way, 12);
    }
    return ctx.r3.u32;
})

// Works out where a mark on the radar of the display (HUD) belongs. What is too far away is put on its border.
//   In:  r3 {+3260 how far the radar sees, +3264 its size}; r4 the thing; r5 where to put the mark {+0 x, +4 y, +12 kind of mark, +14 size};
//          r6 the player; f1 and f2 cosine and sine of where the player looks
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A3E58, planar_offset_toward_radius, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t radar = ctx.r3.u32, thing = ctx.r4.u32, mark = ctx.r5.u32, player = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const double cosine = ctx.f1.f64, sine = ctx.f2.f64;
    // The way from the player to the thing, as seen from above
    const uint32_t way = frame.Address(0);
    double x = Single(Real(thing) - Real(player)), y = Single(Real(thing + 4) - Real(player + 4));
    WriteVector(way, {x, y, Real(kZero)});
    // Compare the squares: that saves a square root
    const double range = Real(radar + 3260);
    const bool isInside = Single(y * y + Single(x * x)) < Single(range * range);
    if (!isInside)
    {
        // Shorten the way so that it ends at the border
        Normalize(ctx, base, way);
        x = Single(range * Real(way));
        y = Single(range * Real(way + 4));
    }
    // Turn it, so that "ahead" is up on the radar, and make it as large as the radar is on this screen
    const double right = Single(y * cosine - Single(x * sine)), ahead = Single(x * cosine + Single(y * sine));
    StoreFloat(mark, Single(right * Real(radar + 3264)));
    // These numbers tell a thing inside the radar from one that is held at its border
    Store8(mark + 12, isInside ? 5 : 6);
    StoreFloat(mark + 4, Single(ahead * Real(radar + 3264)));
    Store8(mark + 14, isInside ? 1 : 2);
    Store8(mark + 13, 0);
    return 1;
})

// Works out the matrix of an element of the display (HUD), which can point away from the middle of the screen.
//   In:  r3 element {+24 x and y, +32 above 0 to let it point}; r4 where to put the matrix {+0 size, +4 right, +16 down, +28 towards the
//          player, +40 place}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249B908, axes_from_planar_offset, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t element = ctx.r3.u32, matrix = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t down = frame.Address(0), right = frame.Address(16), place = frame.Address(32);
    Store64(down, ppc::Load64(element + 24));
    const double x = Real(down), y = Real(down + 4), zero = Real(kZero);
    WriteVector(place, {x, y, zero});
    // Usually x goes to the right and y down
    uint32_t rightFrom = kAxisX, downFrom = kAxisY;
    if (Real(element + 32) > zero)
    {
        // From the middle of the screen to the element: that is its "down"
        const double half = Real(kHalf);
        StoreFloat(down + 8, zero);
        StoreFloat(down, Single(ppc::Fnmsub(Real(kDisplayNow + 136), half, x)));
        StoreFloat(down + 4, Single(ppc::Fnmsub(Real(kDisplayNow + 140), half, y)));
        Normalize(ctx, base, down);
        // And "right" is at right angles to it, flat on the screen
        const Vector it = ReadVector(down);
        const double flat = Single(it.z * zero);
        WriteVector(right, {Single(it.y - flat), Single(flat - it.x), Single(it.x * zero - Single(it.y * zero))});
        rightFrom = right;
        downFrom = down;
    }
    StoreFloat(matrix, Real(kOne));
    Copy(matrix + 4, rightFrom, 12);
    Copy(matrix + 16, downFrom, 12);
    Copy(matrix + 28, kAxisZ, 12);
    Copy(matrix + 40, place, 12);
    return 1;
})

// Whoever turns a biped has to keep it upright: its up is the sky, and its direction gets flat. Not for one that walks on walls, climbs, leaps or is
// limp.
//   In:  r3 biped; r5 its direction, or 0; r6 its up, or 0
//   Out: r3 as it came, or the direction's address
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(82345E80, biped_correct_orientation, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t biped = ctx.r3.u32, direction = ctx.r5.u32, up = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t object = Data(ctx, biped);
    // It is attached to something: that decides
    if (Load32(object + 16) != kNone)
        return ctx.r3.u32;
    // This kind may lean (a creature that walks on walls)
    if ((Load32(TagData(Load32(object)) + 908) >> 3 & 1) != 0)
        return ctx.r3.u32;
    // Nor while it climbs or leaps, or while its body is limp (these are states of its motor, see types/motor_names.h)
    const uint32_t state = Load32(object + SignedShort(object + 358));
    if (state == motor_states::kClimb || state == motor_states::kLeap || Load8(object + 1218) == 3)
        return ctx.r3.u32;
    if (up != 0 && Real(up + 8) != Real(kOne))
        Copy(up, kAxisZ, 12);
    const double zero = Real(kZero);
    if (direction == 0 || Real(direction + 8) == zero)
        return ctx.r3.u32;
    // Flat, and 1 long
    StoreFloat(direction + 8, zero);
    if (Normalize(ctx, base, direction) == zero)
    {
        // It pointed straight up or down: take the x axis
        Copy(direction, kAxisX, 12);
    }
    return ctx.r3.u32;
})

// Makes sure that an object's forward and up are 1 long and at right angles to each other.
//   In:  r3 object {+96 forward, +108 up}; r4 forward; r5 up
//   Out: r3 = r4 or r5
// (name unconfirmed)
H3_REPLACE_INT(8231B138, object_axes_orthonormalize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, forward = ctx.r4.u32, up = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Two cross products in a row: what is left of up is only the part at right angles to forward
    const Vector it = ReadVector(forward);
    WriteVector(up, Cross(Cross(it, ReadVector(up)), it));
    const double zero = Real(kZero);
    if (Normalize(ctx, base, forward) > zero)
    {
        // Up pointed the same way as forward, so nothing was left of it: take any direction at right angles
        if (!(Normalize(ctx, base, up) > zero))
            Call(ctx, base, vector3d_up_perpendicular, forward, up);
        return ctx.r3.u32;
    }
    // Forward has no direction: take those that the object has now
    const uint32_t data = Data(ctx, object);
    Copy(forward, data + 96, 12);
    Copy(up, data + 108, 12);
    return ctx.r3.u32;
})

// Gives a flat direction, and the one at right angles to it.
//   In:  r3 {+0 direction, +8 above 0 to turn the other one around}; r4 another one, in case the first has none; r5 where to put the
//          direction; r6 where to put the one at right angles
//   Out: r3 as it came, or r5
// (name unconfirmed)
H3_REPLACE_INT(820F0500, direction2d_from_points, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t source = ctx.r3.u32, instead = ctx.r4.u32, direction = ctx.r5.u32, side = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Copy(direction, source, 8);
    const double x = Real(direction), y = Real(direction + 4), zero = Real(kZero);
    const double length = Single(std::sqrt(Single(x * x + Single(y * y))));
    if (std::fabs(length) < Real(kAlmostNothing))
    {
        // It has no direction: take the other one
        Copy(direction, instead, 8);
        if (Real(source + 8) > zero)
        {
            const double insteadX = Real(direction), insteadY = Real(direction + 4);
            StoreFloat(direction, -insteadX);
            StoreFloat(direction + 4, -insteadY);
        }
        // Neither has that one: take the x axis
        if (NormalizeFlat(ctx, base, direction) == zero)
            Copy(direction, kAxisX, 8);
    }
    else
    {
        // Make it 1 long: multiply by 1 / length, as the original does
        const double scale = Single(Real(kOne) / length);
        StoreFloat(direction, Single(x * scale));
        StoreFloat(direction + 4, Single(y * scale));
    }
    // Turn it by a quarter: (x, y) becomes (-y, x)
    StoreFloat(side, -Real(direction + 4));
    StoreFloat(side + 4, Real(direction));
    return ctx.r3.u32;
})

// Finds where a line from a point touches a circle: that is the way around something round.
//   In:  r3 point; r4 the circle's middle; r6 on which side to go; r7 where to put it; f1 radius
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82575930, circle_tangent_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t point = ctx.r3.u32, middle = ctx.r4.u32, side = ctx.r6.u32, out = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const double radius = ctx.f1.f64, zero = Real(kZero);
    const double pointX = Real(point), pointY = Real(point + 4), middleX = Real(middle), middleY = Real(middle + 4);
    // From the middle of the circle to the point
    const double x = Single(pointX - middleX), y = Single(pointY - middleY);
    const double squared = Single(x * x + Single(y * y));
    const double rest = Single(ppc::Fnmsub(radius, radius, squared));
    const uint32_t places = frame.Address(0);
    if (rest > zero)
    {
        // The point is outside. By Pythagoras the line is as long as the root of what is left
        const double scale = Single(radius / squared), length = Single(std::sqrt(rest));
        const double alongX = Single(x * radius), alongY = Single(y * radius), acrossX = Single(y * length), acrossY = Single(x * length);
        // There are two such places, one on each side
        const double firstX = Single(Single(alongX + acrossX) * scale + middleX), firstY = Single(Single(alongY - acrossY) * scale + middleY);
        const double secondX = Single(Single(alongX - acrossX) * scale + middleX), secondY = Single(Single(acrossY + alongY) * scale + middleY);
        StoreFloat(places, firstX);
        StoreFloat(places + 4, firstY);
        StoreFloat(places + 8, secondX);
        StoreFloat(places + 12, secondY);
        // Is the second one to the left of the first, as seen from the point? (the sign of the cross product)
        const double across = Single(Single(secondX - pointX) * Single(firstY - pointY));
        const bool secondIsLeft = Single(Single(secondY - pointY) * Single(firstX - pointX) - across) > zero;
        Copy(out, (side & 0xFF) == (secondIsLeft ? 1u : 0u) ? places : places + 8, 8);
        return ctx.r3.u32;
    }
    // It is inside: go straight out from the middle, or along the y axis
    StoreFloat(places, x);
    StoreFloat(places + 4, y);
    if (NormalizeFlat(ctx, base, places) == zero)
        Copy(places, kAxisY, 8);
    StoreFloat(out, Single(Real(places) * radius + middleX));
    StoreFloat(out + 4, Single(Real(places + 4) * radius + Real(middle + 4)));
    return ctx.r3.u32;
})

// Finds the place where one has to turn when going around something round, from one point to another.
//   In:  r3 from where; r4 the circle's middle; r5 to where; r7 on which side to go; r10 where to put it; f1 radius
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8211F8D0, circle_tangent_pair_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t from = ctx.r3.u32, middle = ctx.r4.u32, to = ctx.r5.u32, side = ctx.r7.u32, out = ctx.r10.u32;
    constexpr uint32_t kRealTwentieth = 0x82022838, kRealFour = 0x8202A1A4;  // 0.05, 4.0
    GuestFrame frame(ctx, base, 80);
    // A little more than the radius, to be safe
    const double radius = Single(ctx.f1.f64 + Real(kRealTwentieth));
    // Begin at the middle of the circle
    Copy(out, middle, 12);
    // Where do the lines from both points touch the circle? The second one is seen from the other end, so its side is the other one
    const uint32_t first = frame.Address(0), second = frame.Address(8);
    ctx.f1.f64 = radius;
    Call(ctx, base, circle_tangent_point, from, middle, ctx.r5.u32, side, first);
    ctx.f1.f64 = radius;
    Call(ctx, base, circle_tangent_point, to, middle, ctx.r5.u32, (side & 0xFF) == 0 ? 1 : 0, second);
    const double middleX = Real(middle), middleY = Real(middle + 4), firstX = Real(first), firstY = Real(first + 4);
    // From the middle of the circle to both places
    const double x1 = Single(firstX - middleX), y1 = Single(firstY - middleY);
    const double x2 = Single(Real(second) - middleX), y2 = Single(Real(second + 4) - middleY);
    // Where do the two lines meet? Not at all when they go the same way: then this number is nearly 0
    const double across = Single(y2 * x1 - Single(y1 * x2));
    const double squared = Single(radius * radius);
    if (!(std::fabs(across) < Real(kAlmostNothing)))
    {
        const double scale = Single(squared / across);
        StoreFloat(out + 4, Single(Single(x1 - x2) * scale + middleY));
        StoreFloat(out, Single(ppc::Fnmsub(Single(y1 - y2), scale, middleX)));
        // It is good unless it is more than twice the radius away. Compare the squares: that saves a square root
        const double x = Single(Real(out) - Real(middle)), y = Single(Real(out + 4) - Real(middle + 4));
        if (!(Single(x * x + Single(y * y)) > Single(squared * Real(kRealFour))))
            return ctx.r3.u32;
    }
    // Otherwise go on from the first place for one radius
    const double wayX = Single(firstX - Real(from)), wayY = Single(firstY - Real(from + 4));
    const double length = Single(std::sqrt(Single(wayY * wayY + Single(wayX * wayX))));
    double x, y;
    if (std::fabs(length) < Real(kAlmostNothing))
    {
        // The point is right there: take the y axis
        Copy(first, kAxisY, 8);
        x = Real(first);
        y = Real(first + 4);
    }
    else
    {
        const double scale = Single(Real(kOne) / length);
        x = Single(scale * wayX);
        y = Single(wayY * scale);
    }
    StoreFloat(out, Single(x * radius + firstX));
    StoreFloat(out + 4, Single(y * radius + firstY));
    return ctx.r3.u32;
})

// Lets an object look in a flat direction, and stand upright. Does nothing when it is attached to something, or when the direction has no length.
//   In:  r3 object; r4 direction
//   Out: r3 as it came, or something the original left there
// (name unconfirmed)
H3_REPLACE_INT(82354B38, object_set_planar_forward, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, direction = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Something else decides over an object that is attached to it
    const uint32_t data = Data(ctx, object), flat = frame.Address(0);
    if (Load32(data + 16) != kNone)
        return ctx.r3.u32;
    Copy(flat, direction, 8);
    const double zero = Real(kZero);
    if (NormalizeFlat(ctx, base, flat) > zero)
    {
        WriteVector(data + 96, {Real(flat), Real(flat + 4), zero});
        Copy(data + 108, kAxisZ, 12);
    }
    return ctx.r3.u32;
})

// Copies into a record where an object is, where its up is, and in which direction it moves.
//   In:  r3 record {+44 object, +84 and +88 become 0, +100 direction, +112 up, +124 position}
//   Out: r3 = the record's address + 100
// (name unconfirmed)
H3_REPLACE_INT(8224A370, object_facing_refresh, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t object = Load32(record + 44), data = Data(ctx, object), direction = record + 100;
    Copy(record + 112, data + 108, 12);
    Call(ctx, base, object_get_origin, object, record + 124);
    const double zero = Real(kZero);
    StoreFloat(record + 84, zero);
    StoreFloat(record + 88, zero);
    // How it moves, or where it looks when it stands still
    Copy(direction, data + 120, 12);
    if (Normalize(ctx, base, direction) == zero)
        Copy(direction, data + 96, 12);
    return ctx.r3.u32;
})

// Puts something that an actor knows (a "prop") at the front of the actor's list, and notes how far away it is.
//   In:  r3 actor {+100 the first in its list, +856 where its eyes are}; r4 reference to a prop {+8 actor, +16 object, +36 next, +40 the one
//          before, +52 distance}
//   Out: r3 is something the original left there
// (name unconfirmed)
H3_REPLACE_INT(82557338, prop_reference_attach_to_actor, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, propId = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorId), props = Load32(TlsSlot(ctx, tls::kPropReferences) + 68), prop = props + (propId & 0xFFFF) * 60;
    // The one that was first comes after it now
    const uint32_t first = Load32(actor + 100);
    if (first != kNone)
        Store32(props + (first & 0xFFFF) * 60 + 40, propId);
    Store32(prop + 36, Load32(actor + 100));
    Store32(actor + 100, propId);
    const uint32_t object = Load32(prop + 16);
    Store32(prop + 8, actorId);
    Call(ctx, base, object_get_origin, object, frame.Address(0));
    // How far away is it? By Pythagoras
    const double x = Single(Real(actor + 856) - Real(frame.Address(0))), y = Single(Real(actor + 860) - Real(frame.Address(4))),
                 z = Single(Real(actor + 864) - Real(frame.Address(8)));
    StoreFloat(prop + 52, Single(std::sqrt(Sum(z, z, x, x, y, y))));
    return ctx.r3.u32;
})

// ---------------------------------------------------------------------------
// Functions that use the ones above: matrices, things that lean or hang, and distances to players.

namespace
{
    constexpr uint32_t kRealPointNine = 0x820265BC;  // 0.9
    constexpr uint32_t kRealUnitLength = 0x82000BCC;  // 0.995
    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0
    constexpr uint32_t kRealPointTwo = 0x8203385C;  // 0.2
}

// Makes a matrix from a position, forward and up.
//   In:  r3 where to put it {+0 size, +4 forward, +16 left, +28 up, +40 position}; r4 position; r5 forward; r6 up
//   Out: r3 = the matrix's address + 28
// (name unconfirmed)
H3_REPLACE_INT(8210B0B8, matrix4x3_from_forward_up, {
    const uint32_t matrix = ctx.r3.u32, position = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    StoreFloat(matrix, Real(kOne));
    Copy(matrix + 40, kZeroVector, 12);
    Call(ctx, base, basis_from_forward_with_up_fallback, forward, up, matrix + 4, matrix + 16, matrix + 28);
    Copy(matrix + 40, position, 12);
    return ctx.r3.u32;
})

// Gives a direction as seen by somebody who looks forward: how much of it is ahead, to the left, and up.
//   In:  r4 0 to stay flat; r5 direction; r6 forward; r7 where to put it
//   Out: r3 = that address
// (name unconfirmed)
H3_REPLACE_INT(820BBBD0, vector_to_basis_local, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t withHeight = ctx.r4.u32, direction = ctx.r5.u32, forward = ctx.r6.u32, out = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    if (True(withHeight))
    {
        // Work out left and up for this forward
        const uint32_t left = frame.Address(0), up = frame.Address(16);
        Call(ctx, base, basis_from_forward_with_up_fallback, forward, kAxisZ, frame.Address(32), left, up);
        // The product of the direction with each of the three says how much of it goes there
        const auto Along = [&](uint32_t axis) {
            return Sum(Real(direction), Real(axis), Real(direction + 8), Real(axis + 8), Real(direction + 4), Real(axis + 4));
        };
        const Vector it = ReadVector(direction), ahead = ReadVector(forward);
        StoreFloat(out, Sum(ahead.z, it.z, ahead.y, it.y, it.x, ahead.x));
        StoreFloat(out + 4, Along(left));
        StoreFloat(out + 8, Along(up));
    }
    else
    {
        // The same in two dimensions, where left is (-y, x)
        const double x = Real(forward), y = Real(forward + 4);
        StoreFloat(out, Single(Real(direction) * x + Single(Real(direction + 4) * y)));
        const double toTheLeft = Single(Real(direction + 4) * x);
        StoreFloat(out + 8, Real(kZero));
        StoreFloat(out + 4, Single(Real(direction) * -y + toTheLeft));
    }
    Normalize(ctx, base, out);
    return ctx.r3.u32;
})

// Moves something a step towards the place it should have as seen from its owner. Used for things that are held and swing.
//   In:  r3 a counter that goes down; r4 where to put the new place (at +12); r5 {+8 definition, +32 size, +260 forward, +308 where it is,
//          +340 where it should be, +352 speed}
//   Out: r3 is something the original left there
// (name unconfirmed)
H3_REPLACE_INT(820E2808, held_object_sway_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t counter = ctx.r3.u32, out = ctx.r4.u32, record = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    // Left and up for its forward
    const uint32_t forward = record + 260, up = frame.Address(0), left = frame.Address(16);
    Call(ctx, base, basis_from_forward_with_up_fallback, forward, kAxisZ, frame.Address(32), left, up);
    // This kind is always moved straight up, not along its own up
    if ((Load32(Load32(record + 8) + 176) & 1) != 0)
        Copy(up, kAxisZ, 12);
    // So far forward, left and up should it be, for its size
    const double size = Real(record + 32);
    const double byForward = Single(Real(record + 340) * size), byLeft = Single(Real(record + 344) * size), byUp = Single(Real(record + 348) * size);
    const double most = Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Real(record + 352));
    // The way from where it is to there
    double way[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        const uint32_t at = i * 4;
        const double wanted = Sum(Real(forward + at), byForward, Real(left + at), byLeft, Real(up + at), byUp);
        way[i] = Single(wanted - Real(record + 308 + at));
    }
    const uint32_t wayAt = left, direction = up;
    WriteVector(wayAt, {way[0], way[1], way[2]});
    Copy(direction, wayAt, 12);
    // Too far for this tick: only go one step
    const bool isTooFar = Normalize(ctx, base, direction) > most;
    for (uint32_t i = 0; i < 3; i++)
    {
        const uint32_t at = i * 4;
        const double step = isTooFar ? Single(Real(direction + at) * most) : way[i];
        StoreFloat(out + 12 + at, Single(Real(record + 308 + at) + step));
    }
    // One less, but not below 0
    const uint32_t remaining = Load32(counter) - 1;
    Store32(counter, int32_t(remaining) > 0 ? remaining : 0);
    return ctx.r3.u32;
})

// Turns a matrix so that its up is a given direction. Position and size stay.
//   In:  r3 the direction; r4 matrix; r5 where to put the new one
//   Out: r3 = the new one's address + 4
// (name unconfirmed)
H3_REPLACE_INT(8238CD68, matrix4x3_from_axis_matrix, {
    const uint32_t up = ctx.r3.u32, matrix = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Copy(out + 40, matrix + 40, 12);
    StoreFloat(out, Real(matrix));
    Call(ctx, base, basis_from_forward_and_up_axis, matrix + 4, up, out + 4, out + 16, out + 28);
    return ctx.r3.u32;
})

// Gives in which direction a character wants to walk in the world, where its body points and where it aims.
//   In:  r3 the character {+108 up, +400 where its body should point, +412 where it should aim, +496 and +500 how fast forwards and to the
//          left}; r4 0 to stay flat; r5 where to put where the body points; r6 where it aims; r7 the way
//   Out: r3 = r6
// (name unconfirmed)
H3_REPLACE_INT(8236DC20, biped_get_walk_way, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t character = ctx.r3.u32, withHeight = ctx.r4.u32, bodyOut = ctx.r5.u32, aim = ctx.r6.u32, way = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, character), up = data + 108, forward = frame.Address(0), left = frame.Address(12);
    Call(ctx, base, object_get_orientation, character, bodyOut, 0);
    Call(ctx, base, basis_from_forward_and_up, data + 400, data + 96, True(withHeight) ? up : 0, forward);
    // So far forward, and so far to the left
    const double forwards = Real(data + 496);
    double ahead[3];
    for (uint32_t i = 0; i < 3; i++)
        ahead[i] = Single(Real(forward + i * 4) * forwards);
    WriteVector(way, {ahead[0], ahead[1], ahead[2]});
    const double sideways = Real(data + 500);
    for (uint32_t i = 0; i < 3; i++)
        StoreFloat(way + i * 4, Single(Real(left + i * 4) * sideways + ahead[i]));
    Copy(aim, data + 412, 12);
    const double zero = Real(kZero);
    if (True(withHeight))
    {
        // Take only the part of the aim at right angles to the character's up: two cross products in a row
        const Vector sky = ReadVector(up);
        WriteVector(aim, Cross(Cross(sky, ReadVector(aim)), sky));
    }
    else
        StoreFloat(aim + 8, zero);
    // Nothing is left: take it as it is
    if (Normalize(ctx, base, aim) == zero)
        Copy(aim, data + 412, 12);
    return ctx.r3.u32;
})

// Works out forward and up for a unit that walks, so that it leans with the ground.
//   In:  r3 unit {+364 flags, +442 how it moves (1 is walking, probably), +548 the ground's direction}; r4 {+128 forward, +140 where to put
//          up}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82525328, object_axes_from_ground_normal, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t unit = ctx.r3.u32, directions = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, unit), forward = directions + 128, up = directions + 140;
    if (Load8(data + 442) != 1 || (Load16(data + 364) >> 5 & 1) != 0)
    {
        // It doesn't walk: any up that fits to forward
        Call(ctx, base, vector3d_up_perpendicular, forward, up);
        return ctx.r3.u32;
    }
    // Up is where the ground's direction points. The side is at right angles to it and forward
    Copy(up, data + 548, 12);
    const uint32_t side = frame.Address(0);
    WriteVector(side, Cross(ReadVector(up), ReadVector(forward)));
    const double zero = Real(kZero);
    if (Normalize(ctx, base, side) > zero)
    {
        // Forward again, but now along the ground
        WriteVector(forward, Cross(ReadVector(side), ReadVector(up)));
        if (Normalize(ctx, base, forward) != zero)
            return ctx.r3.u32;
    }
    // Forward points straight up or down, so there is no way along the ground: take the unit's own directions
    Call(ctx, base, object_get_orientation, unit, forward, up);
    return ctx.r3.u32;
})

// Finds a direction at right angles to a given one.
//   In:  r3 direction; r4 where to put the other one; r5 a direction that should be at right angles, too, or 0 for the y axis
//   Out: r3 = 1 when it worked, else something the original left there
// (name unconfirmed)
H3_REPLACE_INT(8245BE20, perpendicular_unit_from_reference, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t direction = ctx.r3.u32, out = ctx.r4.u32, wanted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const Vector it = ReadVector(direction), other = ReadVector(wanted != 0 ? wanted : kAxisY);
    if (std::fabs(Sum(other.x, it.x, other.y, it.y, it.z, other.z)) < Real(kRealPointNine))
        WriteVector(out, Cross(it, other));
    else
    {
        // The two point almost the same way: take the x axis instead, pointing backwards
        const double zero = Real(kZero), minusOne = Real(kRealMinusOne);
        const double x = Single(it.x * zero), z = Single(it.z * zero);
        WriteVector(out, {Single(it.y * zero - z), Single(it.z * minusOne - x), Single(ppc::Fnmsub(it.y, minusOne, x))});
    }
    Normalize(ctx, base, out);
    // Is it 1 long now, and at right angles to the first?
    const Vector found = ReadVector(out);
    const double length = Single(std::sqrt(Sum(found.y, found.y, found.x, found.x, found.z, found.z)));
    if (length > Real(kRealUnitLength) && True(Call(ctx, base, vectors_are_perpendicular_units, direction, out)))
        return ctx.r3.u32;
    // No: take the z axis
    Copy(out, kAxisZ, 12);
    return ctx.r3.u32;
})

// Notes which players are near a flock of creatures (within its box, or a little outside).
//   In:  r3 flock {+4 definition, +28 the players near it, one bit each, +48 ticks to wait, +52 to +72 its box: least and most of x, y and z}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8255BE80, flock_players_near_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t flockId = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t flock = TlsElement(ctx, tls::kFlocks, flockId, 76);
    // How far outside still counts? The definition can say it, else it is 3 units
    const double zero = Real(kZero), size = Real(TagData(Load32(flock + 4)) + 24);
    const double most = size > zero ? Single(size + Real(kRealPointTwo)) : Real(kRealThree);
    Store16(flock + 28, 0);
    // Go over all players
    const uint32_t search = frame.Address(20), position = frame.Address(0);
    BeginTableSearch(search, TlsSlot(ctx, tls::kPlayers));
    for (uint32_t number = 0;; number++)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(16), player);
        if (player == 0)
            break;
        const uint32_t unit = Load32(player + 40);
        if (unit == kNone)
            continue;
        Call(ctx, base, object_get_origin, unit, position);
        // How far outside of the box is the player, along each axis? 0 when between the two sides
        double outside[3];
        for (uint32_t i = 0; i < 3; i++)
        {
            const double at = Real(position + i * 4), least = Real(flock + 52 + i * 8), largest = Real(flock + 56 + i * 8);
            outside[i] = at > largest ? Single(at - largest) : at < least ? Single(least - at) : zero;
        }
        // Compare the squares: that saves a square root
        if (Sum(outside[1], outside[1], outside[2], outside[2], outside[0], outside[0]) < Single(most * most))
            Store16(flock + 28, Load16(flock + 28) | objects::ShiftBit(number));
    }
    // One tick less to wait
    const int32_t wait = Short(flock + 48);
    if (wait > 0)
        Store16(flock + 48, wait - 1);
    return 0;
})

// Notes how far away the nearest player is from a clump (a group of actors near each other).
//   In:  r3 clump {+4 its middle, +20 the distance, 0 when there is no player}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(825559A8, clump_nearest_player_distance_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t clumpId = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // A very large number, so that the first one is nearer
    double nearest = Real(kLargest);
    bool isFound = false;
    const uint32_t search = frame.Address(20), position = frame.Address(0);
    BeginTableSearch(search, TlsSlot(ctx, tls::kPlayers));
    const uint32_t clump = TlsElement(ctx, tls::kClumps, clumpId, 264);
    // Go over all players
    for (;;)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(16), player);
        if (player == 0)
            break;
        const uint32_t unit = Load32(player + 40);
        if (unit == kNone)
            continue;
        Call(ctx, base, object_get_origin, unit, position);
        // By Pythagoras
        const double x = Single(Real(clump + 4) - Real(position)), y = Single(Real(clump + 8) - Real(position + 4)),
                     z = Single(Real(clump + 12) - Real(position + 8));
        const double distance = Single(std::sqrt(Sum(z, z, x, x, y, y)));
        if (distance < nearest)
        {
            nearest = distance;
            isFound = true;
        }
    }
    StoreFloat(clump + 20, isFound ? nearest : Real(kZero));
    return 0;
})

// Turns the matrix of a biped that is in a long jump around its middle and not around its feet: up to the middle, turned, and down again along its
// own up.
//   In:  r3 biped {+108 up, +160 physics body, +1218 how it is supported}; r4 matrix
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8238E760, motor_leap_turn_matrix_back, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t biped = ctx.r3.u32, matrix = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, biped), up = data + 108, place = matrix + 40;
    // It has no body in the physics, or isn't in the air
    if (Load32(data + 160) == kNone || Load8(data + 1218) != 1)
        return ctx.r3.u32;
    // How high is its middle? The definition says it
    const double height = Real(TagData(Load32(data)) + 920);
    Call(ctx, base, matrix4x3_from_axis_matrix, up, matrix, matrix);
    // Go up by that. Only z changes; x and y get 0 added, as in the original
    const double nothing = Single(height * Real(kZero));
    StoreFloat(place, Single(nothing + Real(place)));
    StoreFloat(place + 4, Single(Real(place + 4) + nothing));
    StoreFloat(place + 8, Single(Real(place + 8) + height));
    // And then back along the biped's own up
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(place + i, Single(Real(up + i) * -height + Real(place + i)));
    return ctx.r3.u32;
})

// Makes a vector 1 long without changing its direction. One without a length stays as it is.
//   In:  r3 vector
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8219E8C8, vector3d_normalize_in_place, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vector = ctx.r3.u32;
    const Vector it = ReadVector(vector);
    const double squared = Sum(it.y, it.y, it.x, it.x, it.z, it.z);
    if (squared == Real(kZero))
        return vector;
    // Dividing once and multiplying three times is faster than dividing three times
    const double scale = Single(Real(kOne) / Single(std::sqrt(squared)));
    WriteVector(vector, {Single(it.x * scale), Single(it.y * scale), Single(it.z * scale)});
    return vector;
})

// Unpacks a direction that was squeezed into 32 bits: 10 bits for x, 11 for y and 11 for z.
//   In:  r3 the packed one; r4 where to put it
//   Out: f1 = its length before it was made one long
// (name unconfirmed)
H3_REPLACE_FLOAT(82335DC0, packed_normal_unpack_normalize, {
    constexpr uint32_t kScales = 0x82000F50;  // four factors: 1 / 511, 1 / 1023, 1 / 1023 and 0
    const uint32_t packed = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t word = Load32(packed), numbers = frame.Address(0) + 16;
    Store32(frame.Address(0), word);
    // Moving the bits up and down again takes out one number and fills the rest with its sign. The fourth is only a leftover
    const int32_t parts[4] = {int32_t(word << 22) >> 22, int32_t(word << 11) >> 21, int32_t(word) >> 21, int32_t(word)};
    // From whole numbers (-511 to 511, -1023 to 1023) to -1 to 1
    for (uint32_t i = 0; i < 4; i++)
        StoreFloat(numbers + i * 4, Single(double(float(parts[i])) * Real(kScales + i * 4)));
    Copy(out, numbers, 12);
    return Normalize(ctx, base, out);
})
