// How AI characters drive: they choose a turn to the left or the right, forwards or backwards, look whether something is in the way, and set
// the throttle. And how they fly.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/string_names.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B9DD8, actor_path_step_passed);
H3_GAME_FUNCTION(820BA100, actor_fly_avoid_walls);
H3_GAME_FUNCTION(820BAE18, actor_fly_turn_toward);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820BB3B0, actor_get_driving_speed);
H3_GAME_FUNCTION(820C78E0, actor_get_stance);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CA9F8, actor_turn_direction_get);
H3_GAME_FUNCTION(820D0528, actor_test_way_for_objects);
H3_GAME_FUNCTION(820D0840, points_group_by_distance);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(82518118, actor_get_way_direction);
H3_GAME_FUNCTION(82518688, actor_get_turn_to_pass_place);
H3_GAME_FUNCTION(8251B830, ai_surface_reached_get);
H3_GAME_FUNCTION(8252A068, surface_matrix_get);
H3_GAME_FUNCTION(8256AF20, movement_rate_compute);
H3_GAME_FUNCTION(8256B020, vehicle_list_turns);
H3_GAME_FUNCTION(8256B5C8, vehicle_check_turn);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kPi = 0x82024F00, kFullCircle = 0x820249C8, kMinusOne = 0x82032938, kSmall = 0x8202490C;  // the last: 0.0001
    constexpr uint32_t kTenth = 0x82022DBC, kThousandth = 0x8203AA78, kTwentieth = 0x82022838, kTwo = 0x820242D8, kThree = 0x820242D4;
    constexpr uint32_t kFour = 0x8202A1A4, kMostOf = 0x82022510, k45Degrees = 0x8202974C;                        // 0.8; the cosine
    constexpr uint32_t kTurnSize = 52, kNoneShort = 0xFFFF;
    constexpr uint32_t kHasWay = 1 << 0, kWasBlocked = 1 << 9;                         // bits of an actor
    constexpr uint32_t kObstacles = 84;                                                // offset of an argument on the stack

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
    // The angle that belongs to a cosine, which is kept between -1 and 1
    double ClampTo1(double value)
    {
        if (!(value > Real(kMinusOne)))
            return Real(kMinusOne);
        return value < Real(kOne) ? value : Real(kOne);
    }
    double AngleOf(PPCContext& ctx, uint8_t* base, double cosine)
    {
        ctx.f1.f64 = ClampTo1(cosine);
        Call(ctx, base, game_acos);
        return Single(ctx.f1.f64);
    }
    // Makes a vector one long, and returns how long it was
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }
    double Normalize2(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector2d_normalize, vector);
        return ctx.f1.f64;
    }
    // The same for two numbers
    void MakeUnit(double& x, double& y)
    {
        const double length = Single(std::sqrt(Single(y * y + Single(x * x))));
        if (std::fabs(length) < Real(kSmall))
            return;
        const double scale = Single(Real(kOne) / length);
        x = Single(scale * x);
        y = Single(y * scale);
    }
    double Distance2(double x, double y) { return Single(std::sqrt(Single(y * y + Single(x * x)))); }
    // How much of one vector goes along another
    double Along(uint32_t vector, uint32_t direction)
    {
        const double y = Single(Real(vector + 4) * Real(direction + 4));
        const double z = Single(Real(vector + 8) * Real(direction + 8) + y);
        return Single(Real(vector) * Real(direction) + z);
    }
    void SetScaled(uint32_t to, uint32_t vector, double scale)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(to + i, Single(Real(vector + i) * scale));
    }
}

// Finds the place where a character stands behind a cover, relative to the marks for that in the game's animations.
//   In:  r3 actor, or -1; r4 where the cover is {+12 to what it is relative}; r5 its sector; r6 the place; r7 its direction; r8 which
//        cover: 1 to the left, 2 to the right, 3 low; r9 whether it stands in the open; r10 where to put the place, or 0. On the stack: +84
//        where to put its sector, or 0
//   Out: r3 = 1 if it can stand there
// (name unconfirmed)
H3_REPLACE_INT(8256AD78, cover_find_standing_place, {
    const uint32_t handle = ctx.r3.u32, cover = ctx.r4.u32, sector = ctx.r5.u32, place = ctx.r6.u32, direction = ctx.r7.u32;
    const uint32_t kind = ctx.r8.u32, to = ctx.r10.u32, sectorTo = Load32(ctx.r1.u32 + 84);
    const bool isOpen = True(ctx.r9.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    if (sectorTo != 0)
        Store32(sectorTo, Load32(kUsualPathSettings));
    uint32_t name = 0;
    // The mark for it, in the animations
    switch (int16_t(kind))
    {
    case 1: name = isOpen ? names::kCornerOpenLeft : names::kCornerCoverLeft; break;
    case 2: name = isOpen ? names::kCornerOpenRight : names::kCornerCoverRight; break;
    case 3: name = isOpen ? names::kBunkerOpen : names::kBunkerCover; break;
    default: return 0;
    }
    // Where is that mark, when it stands at this place? (Without an actor: right at the place)
    const uint32_t foundSector = frame.Address(0), found = frame.Address(8), matrix = frame.Address(32);
    if (handle == kNone)
        Copy(found, place, 8);
    else
    {
        if (!True(Call(ctx, base, surface_matrix_get, Load32(Actor(ctx, handle) + 20), name, names::kEnter, place, direction, matrix)))
            return 0;
        Copy(found, matrix + 40, 8);
    }
    StoreFloat(found + 8, Real(place + 8));
    // Is it possible to get there?
    if (!True(Call(ctx, base, ai_surface_reached_get, cover, sector, found, foundSector)))
        return 0;
    // Give it back, with the ground that it belongs to
    if (to != 0)
    {
        Copy(to, found, 12);
        Store16(to + 12, Load16(cover + 12));
        Store16(to + 14, kNoneShort);
    }
    if (sectorTo != 0)
        Store32(sectorTo, Load32(foundSector));
    return 1;
})

// Lists the turns that would bring a vehicle to its next point: on a circle to the left or to the right, forwards or backwards.
//   In:  r3 actor; r4 vehicle; r5 how it drives {+52 how near the point is too near}; r6 where it is; r7 forward; r8 to its left; r9 handed
//        on; f1 radius of the circle. On the stack: +84 way to the point; +92 where to put the turns, 52 bytes each {+0 to the right, +1
//        looks away from the point at the end, +4 angle, +8 how good, +12 direction at the end, +24 number}
//   Out: r3 = how many turns
// (name unconfirmed)
H3_REPLACE_INT(8256B020, vehicle_list_turns, {
    constexpr uint32_t kQuarterTurn = 0x82000A90, kMinusQuarterTurn = 0x82000A18;        // half of pi
    constexpr uint32_t kAlittleOver = 0x820588A8, kAlittleUnder = 0x82000984;            // a full circle and 0.001; -0.001
    constexpr uint32_t kLastAngle = 0x82058898, kMinusLastAngle = 0x820588A0;            // half of pi, as doubles
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, properties = ctx.r5.u32, position = ctx.r6.u32, forward = ctx.r7.u32;
    const uint32_t side = ctx.r8.u32, wanted = ctx.r9.u32, way = Load32(ctx.r1.u32 + 84), turns = Load32(ctx.r1.u32 + 92);
    const double radius = ctx.f1.f64;
    Store32(ctx.r1.u32 + 60, side);  // as the original does
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t data = Data(ctx, vehicle), circles = frame.Address(48);
    const double zero = Real(kZero), one = Real(kOne), pi = Real(kPi), fullCircle = Real(kFullCircle);
    const double forwardX = Real(forward), forwardY = Real(forward + 4), sideX = Real(side), sideY = Real(side + 4);
    double wayX = Real(way), wayY = Real(way + 4);
    const double pointX = Single(Real(position) + wayX), pointY = Single(wayY + Real(position + 4));
    MakeUnit(wayX, wayY);
    // The middles of the two circles
    StoreFloat(circles, Single(sideX * -radius + Real(position)));
    StoreFloat(circles + 8, Single(sideX * radius + Real(position)));
    StoreFloat(circles + 4, Single(sideY * -radius + Real(position + 4)));
    StoreFloat(circles + 12, Single(sideY * radius + Real(position + 4)));
    const bool isAhead = !(Single(forwardX * wayX + Single(forwardY * wayY)) < zero);
    const double speed = Single(Real(data + 124) * forwardY + Single(forwardX * Real(data + 120)));

    uint32_t count = 0;
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t isRight = i, circle = circles + i * 8;
        double x = Single(pointX - Real(circle)), y = Single(pointY - Real(circle + 4));
        const double distance = Distance2(x, y);
        if (distance < Real(properties + 52))
        {
            // The point is inside the circle: turn a quarter to get away
            const auto AddQuarter = [&](uint32_t angle, double cosine, double sine, bool roundsSineFirst) {
                const uint32_t turn = turns + count * kTurnSize;
                StoreFloat(turn + 4, Real(angle));
                const double endY = roundsSineFirst ? Single(cosine * forwardY + Single(forwardX * sine))
                                                  : Single(forwardX * sine + Single(cosine * forwardY));
                StoreFloat(turn + 16, endY);
                StoreFloat(turn + 12, Single(forwardX * cosine - Single(sine * forwardY)));
                StoreFloat(turn + 8, one);
                Store16(turn + 24, count);
                Store8(turn, isRight);
                Store8(turn + 1, 0);
                ++count;
            };
            const double last = ppc::LoadDouble(kLastAngle), minusLast = ppc::LoadDouble(kMinusLastAngle);
            double cosine = Cosine(ctx, base, last), sine = Sine(ctx, base, isRight != 0 ? last : minusLast);
            AddQuarter(kQuarterTurn, cosine, sine, false);
            cosine = Cosine(ctx, base, minusLast);
            sine = Sine(ctx, base, isRight != 0 ? minusLast : last);
            AddQuarter(kMinusQuarterTurn, cosine, sine, isRight == 0);
            continue;
        }

        // It leaves the circle where a straight line touches it that leads to the point. There are two such lines
        MakeUnit(x, y);
        uint32_t lines = 1;
        double half = zero;
        if (radius < distance)
        {
            lines = 2;
            half = AngleOf(ctx, base, Single(radius / distance));
        }
        double angle = AngleOf(ctx, base, Single(sideY * y + Single(sideX * x)));
        if (isRight == 0)
        {
            if (!isAhead)
                angle = Single(fullCircle - angle);
        }
        else
            angle = isAhead ? Single(pi - angle) : Single(angle + pi);
        angle = !(angle > zero) ? zero : angle < fullCircle ? angle : fullCircle;
        double angles[2] = { Single(angle + half), Single(angle - half) };
        // Both between 0 and a full circle
        if (angles[0] > Real(kAlittleOver))
            angles[0] = Single(angles[0] - fullCircle);
        if (angles[1] < Real(kAlittleUnder))
            angles[1] = Single(angles[1] + fullCircle);
        for (uint32_t line = 0; line < lines; ++line)
        {
            // One can drive there forwards, or backwards the other way around the circle
            const double forwards = angles[line] < zero ? zero : angles[line], backwards = Single(forwards - fullCircle);
            const double turned = isRight != 0 ? backwards : -backwards;
            const double cosine = Cosine(ctx, base, turned), sine = Sine(ctx, base, turned);
            const double endX = Single(forwardX * cosine - Single(sine * forwardY));
            const double endY = Single(cosine * forwardY + Single(forwardX * sine));
            // Does it look to the point when it leaves the circle?
            const bool looksThere = Single(endY * wayY + Single(endX * wayX)) > zero;
            for (const bool isForwards : { true, false })
            {
                const uint32_t turn = turns + count * kTurnSize;
                StoreFloat(turn + 4, isForwards ? forwards : backwards);
                Store8(turn, isRight);
                StoreFloat(turn + 12, endX);
                StoreFloat(turn + 16, endY);
                Store16(turn + 24, count);
                Store8(turn + 1, looksThere == isForwards ? 0 : 1);
                // How good is this turn? (Writes +8)
                Store32(frame.Address(4), wanted);
                ctx.f1.f64 = distance;
                ctx.f2.f64 = speed;
                Call(ctx, base, movement_rate_compute, handle, vehicle, properties, turn);
                ++count;
            }
        }
    }
    return count;
})

// Looks whether a vehicle can make a turn: whether the ground is there for its left side, its middle and its right side, and whether
// others are in the way. If not it makes the turn shorter and worse.
//   In:  r3 actor; r4 the turn {+0 to the right, +4 angle, +8 how good}; r6 how the vehicle drives {+36 half of its width, +44 ..}; r7
//        where it is; r8 forward; r9 to its left; f1 radius. On the stack: +84 a list of obstacles or 0 {+2 how many, then 20 bytes for
//        each: +4 object, +8 where, +16 radius}
//   Out: r3 = 1 if it can make the whole turn
// (name unconfirmed)
H3_REPLACE_INT(8256B5C8, vehicle_check_turn, {
    constexpr uint32_t kStepsPerAngle = 0x82058918, kStep = 0x82029244;                         // 4 / pi, pi / 4
    constexpr uint32_t kSeventyPercent = 0x820226CC, kTwoThirds = 0x82058BD0, kThird = 0x820340AC;
    const uint32_t handle = ctx.r3.u32, turn = ctx.r4.u32, properties = ctx.r6.u32, position = ctx.r7.u32, forward = ctx.r8.u32;
    const uint32_t side = ctx.r9.u32, actor = Actor(ctx, handle), obstacles = Load32(ctx.r1.u32 + kObstacles);
    const double radius = ctx.f1.f64;
    StoreFloat(ctx.r1.u32 + 76, radius);  // as the original does
    Store32(ctx.r1.u32 + 60, forward);
    Store32(ctx.r1.u32 + 68, side);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 656);
    // (A script may switch the check off)
    if (Load8(actor + 1568) != 0)
        return 1;
    const auto IsRight = [&] { return Load8(turn) != 0; };
    const double zero = Real(kZero), one = Real(kOne), pi = Real(kPi), half = Real(properties + 36);
    const double toMiddle = IsRight() ? radius : -radius;
    const double middleX = Single(Real(side) * toMiddle + Real(position)), middleY = Single(Real(side + 4) * toMiddle + Real(position + 4));
    uint32_t result = 1;

    // The same where the game looks for ground: relative to what the actor stands on
    const uint32_t left = frame.Address(16), way = frame.Address(32), here = frame.Address(64), outer = frame.Address(80);
    const uint32_t inner = frame.Address(96), nearAt = frame.Address(112), right = frame.Address(120), outerNext = frame.Address(136);
    const uint32_t nearWay = frame.Address(176), outerHit = frame.Address(224), innerHit = frame.Address(272), hereHit = frame.Address(320);
    const uint32_t innerNext = left, hereNext = right, own = actor + 920;
    Call(ctx, base, actor_update_own_location, handle);
    Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(actor + 932)), side, left);
    const double leftX = Real(left), leftY = Real(left + 4);
    const double ownMiddleX = Single(leftX * (IsRight() ? radius : -radius) + Real(own));
    const double ownMiddleY = Single(leftY * (IsRight() ? radius : -radius) + Real(own + 4));
    SetScaled(right, left, Real(kMinusOne));
    bool isNear = false;
    if (True(Call(ctx, base, actor_get_way_direction, handle, nearAt, nearWay)))
        isNear = Real(nearAt) < Single(Real(properties + 44) * Real(properties + 44));
    uint32_t hereSector = Load32(actor + 936);
    if (hereSector == kNone)
        return 1;
    // How far does the ground go from here into a direction? The result has {+16 last sector, +24 how far}
    const auto FindGround = [&](uint32_t from, uint32_t sector, uint32_t direction, double far, uint32_t to) {
        ctx.f1.f64 = far;
        return True(Call(ctx, base, ai_sector_path_test, from, sector, Load32(kUsualPathSettings), direction, ctx.r7.u32, 0u, to));
    };
    const double look = Single(half * Real(kSeventyPercent));
    FindGround(own, Load32(actor + 936), left, look, outerHit);
    uint32_t outerSector = Load32(outerHit + 16);
    FindGround(own, hereSector, right, look, innerHit);
    uint32_t innerSector = Load32(innerHit + 16);
    const double toOuter = Real(outerHit + 24), toInner = Real(innerHit + 24);
    // How far the three lines are from the middle of the circle
    double hereRadius = radius, outerRadius = Single(toOuter + radius), innerRadius = Single(radius - toInner);
    if (IsRight())
    {
        hereRadius = -radius;
        outerRadius = -Single(radius - toOuter);
        innerRadius = -Single(toInner + radius);
    }
    const double hereX = Single(leftX * hereRadius), hereY = Single(hereRadius * leftY);
    const double outerX = Single(leftX * outerRadius), outerY = Single(outerRadius * leftY);
    const double innerX = Single(leftX * innerRadius), innerY = Single(innerRadius * leftY);
    Copy(here, own, 12);
    for (const bool isOuter : { true, false })
    {
        const uint32_t to = isOuter ? outer : inner;
        const double far = isOuter ? toOuter : -toInner;
        StoreFloat(to, Single(leftX * far + Real(own)));
        StoreFloat(to + 4, Single(far * leftY + Real(own + 4)));
        StoreFloat(to + 8, Real(own + 8));
    }

    // Go along the turn in steps of 45 degrees
    ctx.f1.f64 = Single(std::fabs(Real(turn + 4)) * Real(kStepsPerAngle));
    Call(ctx, base, game_ceil);
    const int32_t steps = int16_t(ToWhole(Single(ctx.f1.f64)));
    bool isOuterBlocked = false, isInnerBlocked = false, isTooNarrow = false;
    for (int32_t step = 1; step <= steps; ++step)
    {
        double angle = Single(Single(double(Real(turn + 4) < zero ? -step : step)) * Real(kStep));
        if (step == steps)
            angle = Real(turn + 4);
        if (!IsRight())
            angle = Single(angle * Real(kMinusOne));
        const double sine = Sine(ctx, base, angle), cosine = Cosine(ctx, base, angle);
        // Where the three lines are after this step
        const auto SetNext = [&](uint32_t to, double x, double y) {
            StoreFloat(to, Single(Single(x * cosine - Single(y * sine)) + ownMiddleX));
            StoreFloat(to + 4, Single(Single(y * cosine + Single(x * sine)) + ownMiddleY));
            StoreFloat(to + 8, Real(own + 8));
        };
        if (!isOuterBlocked)
            SetNext(outerNext, outerX, outerY);
        SetNext(hereNext, hereX, hereY);
        if (!isInnerBlocked)
            SetNext(innerNext, innerX, innerY);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(hereNext + i) - Real(here + i)));
        const double length = Single(Normalize(ctx, base, way) + half);
        if (isNear && Along(way, nearWay) > Real(k45Degrees))
            break;  // it goes to its point now

        // Is something in the way on one side?
        const auto CheckSide = [&](uint32_t from, uint32_t next, uint32_t& sector, uint32_t hit) {
            const double x = Single(Real(from) - Real(next)), y = Single(Real(from + 4) - Real(next + 4));
            const double z = Single(Real(from + 8) - Real(next + 8));
            const double far = Single(Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) + half);
            if (!FindGround(from, sector, way, far, hit))
            {
                FindGround(from, sector, way, Single(far - half), hit);
                sector = Load32(hit + 16);
                return false;
            }
            const double part = Single(Single(Single(double(step - 1)) * Real(kTwoThirds)) / Single(double(steps)));
            result = 0;
            // The later it is, the less bad: between a third and all of the turn's worth
            StoreFloat(turn + 8, Single(Single(part + Real(kThird)) * Real(turn + 8)));
            if (step == 1 && Real(hit + 24) < Single(half * Real(kMostOf)))
                isTooNarrow = true;
            return true;
        };
        if (!isOuterBlocked)
            isOuterBlocked = CheckSide(outer, outerNext, outerSector, outerHit);
        const bool isBlocked = FindGround(here, hereSector, way, length, hereHit);
        if (!isBlocked)
        {
            FindGround(here, hereSector, way, Single(length - half), hereHit);
            hereSector = Load32(hereHit + 16);
        }
        if (!isInnerBlocked)
            isInnerBlocked = CheckSide(inner, innerNext, innerSector, innerHit);
        if (isTooNarrow || isBlocked || (isOuterBlocked && isInnerBlocked))
        {
            // It can turn only up to here
            StoreFloat(turn + 4, IsRight() ? angle : -angle);
            StoreFloat(turn + 8, Single(Single(Single(double(step - 1)) / Single(double(steps))) * Real(turn + 8)));
            return 0;
        }
        // On to the next step
        Copy(here, hereNext, 12);
        Copy(outer, outerNext, 12);
        Copy(inner, innerNext, 12);
    }
    if (obstacles == 0)
        return result;

    // Others who aren't enemies: how far would it run into them?
    const auto Overlap = [&](uint32_t obstacle) {
        const uint32_t data = Data(ctx, Load32(obstacle + 4));
        const double none = -one, x = Real(obstacle + 8), y = Real(obstacle + 12), size = Real(obstacle + 16);
        // Into enemies it may run
        if (Load8(data + 154) == 0 && Load32(data + 364) != kNone)
        {
            const uint32_t other = uint32_t(Short(Actor(ctx, Load32(data + 364)) + 32));
            if (True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), other)))
                return none;
        }
        const double nearest = Single(Single(radius - half) - size), farthest = Single(Single(size + half) + radius);
        const double distance = Distance2(Single(middleX - x), Single(middleY - y));
        if (!(distance < farthest) || !(distance > nearest))
            return none;
        // Where on the circle is it? If the turn gets as far as that, only the width counts
        double toX = Single(x - middleX), toY = Single(y - middleY);
        MakeUnit(toX, toY);
        const bool isAhead = !(Single(Real(forward + 4) * toY + Single(Real(forward) * toX)) < zero);
        double angle = AngleOf(ctx, base, Single(toY * Real(side + 4) + Single(toX * Real(side))));
        if (IsRight())
            angle = isAhead ? Single(pi - angle) : Single(angle + pi);
        else if (!isAhead)
            angle = Single(Real(kFullCircle) - angle);
        const double turned = Real(turn + 4);
        if (turned > zero ? turned > angle : Single(turned + Real(kFullCircle)) < angle)
            return distance < radius ? Single(distance - nearest) : Single(farthest - distance);
        // It ends the turn before that. How near is it then?
        const double end = IsRight() ? Single(turned + pi) : -turned;
        const double cosine = Cosine(ctx, base, end), sine = Sine(ctx, base, end);
        const double endX = Single(Real(side) * cosine - Single(Real(side + 4) * sine));
        const double endY = Single(Real(side + 4) * cosine + Single(Real(side) * sine));
        const double awayX = Single(Single(Single(endX * radius) + middleX) - x);
        const double awayY = Single(Single(Single(endY * radius) + middleY) - y);
        const double overlap = Single(Single(size + half) - Distance2(awayX, awayY));
        return overlap > zero ? overlap : none;
    };
    // The one that it would run into the most makes the turn worse; beyond half of the vehicle's width it can't be used
    double worst = zero;
    bool isAny = false;
    for (int32_t i = 0; i < Short(obstacles + 2); ++i)
    {
        const double overlap = Overlap(obstacles + 12 + uint32_t(i) * 20);
        if (overlap == -one)
            continue;
        const double part = Single(overlap / half);
        if (!isAny || worst < part)
        {
            isAny = true;
            worst = part;
        }
    }
    if (!isAny)
        return result;
    StoreFloat(turn + 8, worst > one ? zero : Single(Single(one - worst) * Real(turn + 8)));
    return 0;
})

// Drives a vehicle on wheels or the like to its next point.
//   In:  r3 actor {+940 forward, +1720 bits, +2140 the turn that it makes, 52 bytes, +2160 the angle where it looked before, +2168
//        throttle}; r4 vehicle; r5 way to the point; r6 where to put how it steers; r7 where to put the throttle; r8 which step of this
//        time (0 is the first)
//   Out: r3 = 0, 1 if it has arrived, 2 if it can't get there
// (name unconfirmed)
H3_REPLACE_INT(8256C178, actor_drive, {
    constexpr uint32_t kForward = 0x8203AACC, kAlmostAhead = 0x82058C10, kALittleMore = 0x820224F4;  // 0.93, 1.1
    constexpr uint32_t kUsualSpeed = 0x820397E4, kUsualGain = 0x82021C3C;  // 6, 4.02
    constexpr uint32_t kArrived = 1, kIsBlocked = 2;
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, way = ctx.r5.u32, steeringTo = ctx.r6.u32, throttleTo = ctx.r7.u32;
    const uint32_t step = ctx.r8.u32, actor = Actor(ctx, handle), data = Data(ctx, vehicle);
    Store32(ctx.r1.u32 + 52, throttleTo);  // as the original does
    Store32(ctx.r1.u32 + 44, steeringTo);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5936);
    const uint32_t wanted = frame.Address(48), wantsOther = frame.Address(49), forward = frame.Address(56), origin = frame.Address(72);
    const uint32_t vector = frame.Address(88), toPoint = frame.Address(104), other = frame.Address(120), settings = frame.Address(144);
    const uint32_t turns = frame.Address(176), obstacleList = frame.Address(592), turn = actor + 2140;
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(data));
    const double zero = Real(kZero), one = Real(kOne);
    Store8(wanted, 0);
    Store8(wantsOther, 0);
    // Remember throttle and steering of the time before
    if (int16_t(step) == 0)
    {
        Store32(actor + 2172, Load32(actor + 2168));
        Store32(actor + 2176, Load32(actor + 2184));
    }
    Store32(actor + 1720, Load32(actor + 1720) & ~kWasBlocked);
    Copy(forward, actor + 940, 8);
    StoreFloat(forward + 8, zero);
    Normalize(ctx, base, forward);
    Call(ctx, base, vector2d_angle_between, kForward, forward);
    const double angleNow = ctx.f1.f64;
    const auto Finish = [&](uint32_t result) {
        StoreFloat(actor + 2160, angleNow);
        return result;
    };
    if ((Load32(actor + 1720) & kHasWay) == 0 || properties == 0)
    {
        StoreFloat(actor + 2168, zero);
        Store8(actor + 2188, 0);
        return Finish(0);
    }

    // Has it arrived?
    Call(ctx, base, object_get_origin, vehicle, origin);
    Copy(toPoint, way, 8);
    StoreFloat(toPoint + 8, zero);
    const double distance = Normalize(ctx, base, toPoint), radius = Real(properties + 48);
    Call(ctx, base, actor_update_own_location, handle);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(vector + i, Single(Real(data + 120 + i) * Real(properties + 100) + Real(origin + i)));
    ctx.f1.f64 = distance;
    if (True(Call(ctx, base, actor_path_step_passed, handle, vehicle, vector, ctx.r6.u32, 0u, wantsOther, wanted, other)))
        return Finish(kArrived);
    if (Load8(wanted) != 0)
    {
        StoreFloat(other + 8, zero);
        if (Normalize(ctx, base, other) == zero)
            Store8(wanted, 0);
    }
    const bool hasOther = Load8(wanted) != 0;
    const double forwardX = Real(forward), forwardY = Real(forward + 4);
    StoreFloat(vector, -forwardY);  // to its left
    StoreFloat(vector + 4, forwardX);
    StoreFloat(vector + 8, zero);

    // What is near?
    uint32_t obstacles = 0;
    if (Load8(actor + 1620) == 0)
    {
        obstacles = obstacleList;
        Call(ctx, base, actor_get_pathfinding_settings, handle, settings);
        for (uint32_t i = 0; i < 10; i += 2)
            Store16(obstacles + i, 0);
        Store32(frame.Address(36), vehicle);
        Store32(frame.Address(44), kNone);
        Store32(frame.Address(28), 0);
        Store32(frame.Address(20), toPoint);
        Store32(frame.Address(4), 0);
        ctx.f1.f64 = Single(radius * Real(kThree));
        constexpr uint32_t kAbilities = h3::native::obstacles::kIgnoresSmall | h3::native::obstacles::kFollows;
        Call(ctx, base, actor_test_way_for_objects, handle, kAbilities, 2u, 1u, settings, obstacles, 0u, origin);
        ctx.f1.f64 = Real(properties + 36);
        Call(ctx, base, points_group_by_distance, obstacles);
    }

    // Does it need a new turn?
    const auto NeedsNewTurn = [&] {
        if (Load8(actor + 60) != 0 || Load8(turn + 48) == 0)
            return true;
        const double endX = Real(turn + 12), endY = Real(turn + 16), ahead = Single(endY * forwardY + Single(endX * forwardX));
        if (!(ahead > zero))
            return false;
        if (ahead > Real(kAlmostAhead))
            return true;
        const bool isLeft = Single(endY * forwardX + Single(-forwardY * endX)) > zero, isRight = Load8(turn) != 0;
        const double angle = Real(turn + 4);
        return angle > zero ? isLeft != isRight : angle < zero ? isLeft == isRight : false;
    };
    bool isFound = true;
    if (NeedsNewTurn())
    {
        Store32(frame.Address(4), way);
        Store32(frame.Address(12), turns);
        // All turns that lead there, 8 at the most
        Store16(frame.Address(22), 8);
        ctx.f1.f64 = radius;
        const uint32_t otherWay = hasOther ? other : 0;
        const int32_t count = int16_t(Call(ctx, base, vehicle_list_turns, handle, vehicle, properties, origin, forward, vector, otherWay));
        const auto Good = [&](int32_t which) { return turns + uint32_t(which) * kTurnSize + 8; };
        if (std::fabs(Real(turn + 4)) > Real(kTenth))
        {
            // It would like to go on with the turn that it has begun
            const uint32_t good = Good(Short(turn + 24));
            StoreFloat(good, Single(Real(good) * Real(kALittleMore)));
        }
        // Take the best one that is possible
        isFound = false;
        int32_t first = -1, best = -1;
        uint32_t tried = 0;
        do
        {
            // The best that is left
            double most = zero;
            best = -1;
            for (int32_t i = 0; i < count; ++i)
                if (Real(Good(i)) > most)
                {
                    most = Real(Good(i));
                    best = i;
                }
            if (best == -1)
                break;
            if (first == -1)
                first = best;
            const uint32_t bit = ShiftBit(uint32_t(best));
            // It has been made shorter already, and is still the best: take it if it is good for anything
            if ((uint32_t(int32_t(int16_t(tried))) & bit) != 0)
            {
                if (!(Real(Good(best)) > zero))
                    break;
                isFound = true;
            }
            Store32(frame.Address(4), obstacles);
            ctx.f1.f64 = radius;
            const uint32_t candidate = turns + uint32_t(best) * kTurnSize;
            if (True(Call(ctx, base, vehicle_check_turn, handle, candidate, data, properties, origin, forward, vector)))
                isFound = true;
            else
                tried |= bit;
        } while (!isFound);
        if (!isFound)
            best = first;
        if (best != -1)
        {
            const uint32_t chosen = turns + uint32_t(best) * kTurnSize;
            // Begin this turn
            Store8(turn + 48, 1);
            Store32(turn + 8, Load32(chosen + 8));
            Store8(turn, Load8(chosen));
            Store8(turn + 1, Load8(chosen + 1));
            Store16(turn + 24, Load16(chosen + 24));
            Copy(turn + 12, chosen + 12, 8);
            Store32(turn + 4, Load32(chosen + 4));
        }
    }
    else
    {
        // A part of the turn is done
        const double done = Single(angleNow - Real(actor + 2160)), angle = Real(turn + 4);
        StoreFloat(turn + 4, Load8(turn) != 0 ? Single(angle - done) : Single(done + angle));
    }
    if (!isFound)
    {
        Store32(actor + 1720, Load32(actor + 1720) & ~(kHasWay | kWasBlocked));
        return Finish(kIsBlocked);
    }

    // Steer
    double bias = zero;
    if (Load8(wanted) != 0 && Real(turn + 4) > zero && Load8(turn + 1) == 0)
    {
        const uint32_t path = actor + 1836, point = path + uint32_t(int32_t(int8_t(Load8(path + 63)))) * 28 + 76;
        Call(ctx, base, actor_get_turn_to_pass_place, handle, vehicle, Load8(wantsOther) == 0 ? 1u : 0u, origin, point, other, obstacles);
        bias = ctx.f1.f64;
    }
    const double angle = Load8(turn) != 0 ? Real(turn + 4) : -Real(turn + 4);
    double strength = one;
    if (Short(actor + 770) <= 3)
    {
        // Gently if the point is far away and the vehicle looks there already
        const double least = Real(properties + 92), half = Real(kHalf);
        const double farther = distance > Real(kThousandth) ? distance : Real(kThousandth);
        const double byDistance = Single(Single(Real(properties + 44) / Single(farther * Real(kTwo))) * half);
        const double ahead = Single(Real(turn + 16) * forwardY + Single(Real(turn + 12) * forwardX));
        const double byAngle = Single(Single(one - (ahead > zero ? ahead : zero)) * half);
        const double part = Single((byDistance > byAngle ? byDistance : byAngle) * Real(kTwo));
        strength = Single(Single(one - least) * part + least);
        strength = !(strength > Real(kTwentieth)) ? Real(kTwentieth) : strength < one ? strength : one;
    }
    StoreFloat(actor + 2180, strength);
    Store32(frame.Address(4), steeringTo);
    ctx.f1.f64 = angle;
    ctx.f2.f64 = bias;
    ctx.f3.f64 = strength;
    ctx.f4.f64 = Real(actor + 2176);
    Call(ctx, base, actor_turn_direction_get, handle, vehicle, forward, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, actor + 2184);

    // And accelerate
    double wantedThrottle = Real(kMinusOne);
    if (!(Real(turn + 4) < zero))
    {
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = distance;
        const uint32_t otherWay = Load8(wanted) != 0 ? other : 0;
        Call(ctx, base, actor_get_driving_speed, handle, vehicle, origin, toPoint, steeringTo, forward, otherWay);
        wantedThrottle = ctx.f1.f64;
    }
    // How fast is it along its own direction, as a part of its usual speed?
    const double speedZ = Single(Real(data + 128) * Real(forward + 8));
    const double speed = Single(Real(data + 120) * forwardX + Single(Real(data + 124) * forwardY + speedZ));
    const bool hasSpeed = Real(properties + 128) > zero;
    double part = Single(speed / Real(hasSpeed ? properties + 128 : kUsualSpeed));
    if (part > one)
        part = one;
    // The more it is too slow, the more throttle; but it doesn't grow faster than the tag allows
    double throttle = Single(Single(wantedThrottle - part) * Real(hasSpeed ? properties + 132 : kUsualGain) + wantedThrottle);
    if (const double most = Real(properties + 120); throttle > zero && most > zero)
    {
        const double before = Real(actor + 2172), more = Single(throttle - before);
        throttle = Single(before + (more < most ? more : most));
    }
    StoreFloat(actor + 2168, throttle > zero ? throttle : zero);
    // At most as much as the vehicle, or a script, allows
    double limit = Real(properties + 104);
    if (Load8(actor + 1631) != 0 && Real(actor + 1632) != zero)
        limit = Real(actor + 1632);
    if (throttle > limit)
        throttle = limit;
    else if (throttle < -limit)
        throttle = -limit;
    if (throttle > one)
        throttle = one;
    else if (throttle < Real(kMinusOne))
        throttle = Real(kMinusOne);
    StoreFloat(throttleTo, throttle);
    return Finish(0);
})

// Flies a vehicle or a flying character to its next point.
//   In:  r3 actor {+940 forward, +1616 how strongly it turns, or 0, +2164 the throttle, +2176 the throttle before}; r4 vehicle; r5 way to
//        the point, may be changed; r6 where to put where it looks; r7 where to put the throttle, a vector; r8 which step of this time
//   Out: r3 = 1 if it has arrived
// (name unconfirmed)
H3_REPLACE_INT(8256CA38, actor_fly, {
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, way = ctx.r5.u32, facingTo = ctx.r6.u32, throttleTo = ctx.r7.u32;
    const uint32_t step = ctx.r8.u32, actor = Actor(ctx, handle), data = Data(ctx, vehicle), forward = actor + 940;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t wanted = frame.Address(16), wantsOther = frame.Address(17), mostThrottle = frame.Address(20), least = frame.Address(24);
    const uint32_t forward2 = frame.Address(40), way2 = frame.Address(48), toPoint = frame.Address(64), push = frame.Address(80);
    const uint32_t origin = frame.Address(96), facing2 = least;
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(data));
    const double zero = Real(kZero), one = Real(kOne);
    Store8(wanted, 0);
    Store32(actor + 1720, Load32(actor + 1720) & ~kWasBlocked);
    // Remember what it did the time before
    if (int16_t(step) == 0)
    {
        Store32(actor + 2144, Load32(actor + 2148));
        Store32(actor + 2152, Load32(actor + 2156));
        Copy(actor + 2176, actor + 2164, 12);
    }
    if (Load32(actor + 904) == kNone)
        Store32(actor + 2596, Call(ctx, base, actor_get_stance, handle));
    uint32_t facing[3] = { Load32(forward), Load32(forward + 4), Load32(forward + 8) };
    uint32_t throttle[3] = { Load32(kZeroVector), Load32(kZeroVector + 4), Load32(kZeroVector + 8) };
    Copy(push, kZeroVector, 12);
    Call(ctx, base, object_get_origin, vehicle, origin);
    Copy(toPoint, way, 12);
    const double distance = Normalize(ctx, base, toPoint);
    bool hasArrived = false;
    if (properties != 0)
    {
        // Without a point it flies ahead
        if ((Load32(actor + 1720) & kHasWay) == 0)
            SetScaled(way, forward, Real(kTwo));
        ctx.f1.f64 = distance;
        hasArrived = True(Call(ctx, base, actor_path_step_passed, handle, vehicle, origin, ctx.r6.u32, 1u, wanted, wantsOther, toPoint));
        if (hasArrived)
            SetScaled(way, forward, Real(kTwo));
        Call(ctx, base, actor_update_own_location, handle);
        Copy(way2, way, 8);
        const double flatDistance = Normalize2(ctx, base, way2);
        Copy(forward2, forward, 8);
        Normalize2(ctx, base, forward2);

        // Keep away from walls
        StoreFloat(mostThrottle, one);
        Copy(toPoint, way, 12);
        Call(ctx, base, actor_fly_avoid_walls, handle, vehicle, toPoint, way, push, mostThrottle, least, 1u);
        if (Normalize(ctx, base, toPoint) == zero)
            Copy(toPoint, forward, 12);

        // Turn, the more strongly the nearer the point is
        double strength = Real(actor + 1616);
        if (strength == zero)
        {
            const double square = Single(flatDistance * flatDistance), divisor = square > Real(kThousandth) ? square : Real(kThousandth);
            const double half = Real(kHalf), radius = Single(Real(properties + 44) * half);
            const double flat = Single(Real(way2 + 4) * Real(forward2 + 4) + Single(Real(way2) * Real(forward2)));
            const double byDistance = Single(Single(Single(radius * radius) / divisor) * half);
            const double byAngle = Single(Single(one - (flat > zero ? flat : zero)) * half);
            strength = Single(Single(byAngle * byDistance) * Real(kFour));
        }
        // As strongly as its tag, or the walls, demand; but never more than fully
        const double lowest = Real(properties + 92) > Real(kTwentieth) ? Real(properties + 92) : Real(kTwentieth);
        strength = strength > lowest ? strength : lowest;
        strength = strength < one ? strength : one;
        if (!(strength > Real(least)))
            strength = Real(least);
        Copy(facing2, toPoint, 12);
        ctx.f1.f64 = strength;
        Call(ctx, base, actor_fly_turn_toward, handle, vehicle, toPoint, ctx.r6.u32, forward, toPoint);
        StoreFloat(actor + 2160, strength);

        // Accelerate
        Normalize2(ctx, base, facing2);
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = distance;
        Call(ctx, base, actor_get_driving_speed, handle, vehicle, origin, way2, facing2, forward2, 0u);
        double ahead = Single(ctx.f1.f64 * Real(properties + 104));
        if (ahead > Real(mostThrottle))
            ahead = Real(mostThrottle);
        const double aside = Single(ahead * zero);
        // Too slow or too fast: correct it, by the root of what is missing
        if (const double most = Real(properties + 128); most > zero)
        {
            const double missing = Single(ahead - Single(Along(data + 120, forward) / most));
            const double more = Single(Single(std::sqrt(std::fabs(missing))) * Real(properties + 132));
            ahead = Single(more * (missing < zero ? -1.0 : 1.0) + ahead);
        }
        // It changes slowly
        const double old = Real(properties + 124), rest = Single(one - old);
        for (uint32_t i = 0; i < 3; ++i)
        {
            const double now = Single(rest * Single(Real(push + i * 4) + (i == 0 ? ahead : aside)));
            StoreFloat(way2 + i * 4, ClampTo1(Single(Single(Real(actor + 2176 + i * 4) * old) + now)));
        }
        for (uint32_t i = 0; i < 3; ++i)
        {
            facing[i] = Load32(toPoint + i * 4);
            throttle[i] = Load32(way2 + i * 4);
        }
        Store16(actor + 2142, kNoneShort);
    }
    for (uint32_t i = 0; i < 3; ++i)
        // Give it back, and remember it for the next time
        Store32(actor + 2164 + i * 4, throttle[i]);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(facingTo + i * 4, facing[i]);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(throttleTo + i * 4, throttle[i]);
    return hasArrived ? 1 : 0;
})
