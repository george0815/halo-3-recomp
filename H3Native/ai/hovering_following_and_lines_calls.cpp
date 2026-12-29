// How AI characters hover and move aside in vehicles, how fast they go behind each other, and how they find a way along the lines on a map.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B9DD8, actor_path_step_passed);
H3_GAME_FUNCTION(820BB3B0, actor_get_driving_speed);
H3_GAME_FUNCTION(820BB720, vehicle_get_speed_behind_others);
H3_GAME_FUNCTION(820BBBD0, vector_to_basis_local);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820C7CE0, path_line_record_initialize);
H3_GAME_FUNCTION(820C7D90, actor_path_request_set_actor);
H3_GAME_FUNCTION(820C92D8, way_find_obstacle);
H3_GAME_FUNCTION(820D0528, actor_test_way_for_objects);
H3_GAME_FUNCTION(820D0840, points_group_by_distance);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(82196B98, avoidance_add_object);
H3_GAME_FUNCTION(8219C938, vector2d_angle_between_doubled);
H3_GAME_FUNCTION(82504C30, actor_set_flag_2616_bit_11);
H3_GAME_FUNCTION(825174E0, actor_jump_to_point);
H3_GAME_FUNCTION(82518688, actor_get_turn_to_pass_place);
H3_GAME_FUNCTION(8256B5C8, vehicle_check_turn);
H3_GAME_FUNCTION(8256CFB0, actor_steer_toward);
H3_GAME_FUNCTION(8256D068, actor_move_by_direction);
H3_GAME_FUNCTION(8256E9F8, flight_way_point_is_in_sight);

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

    constexpr uint32_t kForwardVector = 0x8203AACC, kMinusOne = 0x82032938, kPointNine = 0x820265BC, kTwenty = 0x82032900;
    constexpr uint32_t kUsualSpeed = 0x820397E4, kUsualGain = 0x82021C3C;               // 6, 4.02
    constexpr uint32_t kHasWay = 1 << 0, kKeepsFacing = 1 << 1, kWasBlocked = 1 << 9;   // bits of an actor
    constexpr uint32_t kNoneShort = 0xFFFF;

    // Makes a vector one long, and returns how long it was
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }
    // A number, but not below the first and not above the second limit
    double Limit(double value, double least, double most)
    {
        if (!(value > least))
            value = least;
        return value < most ? value : most;
    }
    // The square of the distance between two points
    double DistanceSquare(uint32_t a, uint32_t b)
    {
        const double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(x * x + Single(z * z + Single(y * y)));
    }
    double Distance(uint32_t a, uint32_t b) { return Single(std::sqrt(DistanceSquare(a, b))); }
    // A time in seconds as a number of game steps, rounded
    int32_t ToSteps(PPCContext& ctx, double seconds)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return int32_t(ppc::Fctiwz(Single(perSecond * seconds + Real(kHalf))));
    }
}

// Moves a vehicle that can go into each direction, whatever way it looks, to its next point.
//   In:  r3 handle: the actor: {.., +940 forward, .., +1720 bits, .., +2140 to +2152 steering and throttle now and before, +2156 whether it
//          goes ahead}
//        r4 vehicle: its vehicle
//        r5 way: the way to the point
//        r6 facingTo: where to put where it looks
//        r7 throttleTo: where to put the throttle, a vector
//        r8 step: which step of this time (0 is the first)
//   Out: r3 = 1 if it has arrived
// (name unconfirmed)
H3_REPLACE_INT(8256D170, actor_hover, {
    constexpr uint32_t kIsTurning = 1 << 10;
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, way = ctx.r5.u32, facingTo = ctx.r6.u32, throttleTo = ctx.r7.u32;
    const uint32_t step = ctx.r8.u32, actor = Actor(ctx, handle), data = Data(ctx, vehicle);
    Store32(ctx.r1.u32 + 52, throttleTo);  // as the original does
    Store32(ctx.r1.u32 + 44, facingTo);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5600);
    const uint32_t facing = frame.Address(48), wantsOther = frame.Address(61), hasOtherAt = frame.Address(62);
    const uint32_t vector = frame.Address(64), forward = frame.Address(80), toPoint = frame.Address(96), local = frame.Address(120);
    const uint32_t origin = frame.Address(136), other = frame.Address(152), side = frame.Address(168), settings = frame.Address(192);
    const uint32_t obstacleList = frame.Address(256), turn = settings, path = actor + 1836;
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(data));
    bool isHeld = false;
    Store8(hasOtherAt, 0);
    Store8(wantsOther, 1);
    Store32(actor + 1720, Load32(actor + 1720) & ~kWasBlocked);
    // A new time: what was "now" is "before"
    if (int16_t(step) == 0)
    {
        Store32(actor + 2140, Load32(actor + 2148));
        Store32(actor + 2144, Load32(actor + 2152));
    }
    if (Load8(data + 154) == 1 && Load8(data + 1099) != 0)
    {
        isHeld = true;
        Store32(actor + 1720, Load32(actor + 1720) & ~kHasWay);
    }

    // Where does it look, and where is the point?
    Call(ctx, base, object_get_origin, vehicle, origin);
    Copy(forward, actor + 940, 8);
    StoreFloat(forward + 8, zero);
    if (Normalize(ctx, base, forward) == zero)
        Copy(forward, kForwardVector, 12);
    if (Load8(actor + 1567) != 0)
        Store32(actor + 1720, Load32(actor + 1720) | kIsTurning);
    Copy(toPoint, way, 8);
    StoreFloat(toPoint + 8, zero);
    const double distance = Normalize(ctx, base, toPoint);
    if (distance == zero)
        Store32(actor + 1720, Load32(actor + 1720) & ~kHasWay);
    const double forwardX = Real(forward), minusForwardY = -Real(forward + 4);
    StoreFloat(side, minusForwardY);
    StoreFloat(side + 4, forwardX);
    StoreFloat(side + 8, zero);
    Copy(facing, forward, 12);
    const uint32_t old[3] = { Load32(forward), Load32(forward + 4), Load32(forward + 8) };
    uint32_t throttle[3] = { Load32(kZeroVector), Load32(kZeroVector + 4), Load32(kZeroVector + 8) };

    const auto Finish = [&](uint32_t result) {
        Copy(facingTo, facing, 12);
        for (uint32_t i = 0; i < 3; ++i)
            Store32(throttleTo + i * 4, throttle[i]);
        if ((Load32(actor + 1720) & kHasWay) == 0)
            Call(ctx, base, actor_set_flag_2616_bit_11, handle, 0u);
        if (isHeld)
            Store32(Actor(ctx, handle) + 2616, Load32(Actor(ctx, handle) + 2616) | 2);
        return result;
    };
    // Without these it can't drive, and without a way it needs no throttle
    if (properties == 0)
    {
        StoreFloat(actor + 2152, zero);
        return Finish(0);
    }
    const uint32_t bits = Load32(actor + 1720);
    if ((bits & kHasWay) == 0)
    {
        StoreFloat(actor + 2152, zero);
        Call(ctx, base, actor_move_by_direction, handle, vehicle, forward, facing);
        return Finish(0);
    }

    // Has it arrived?
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(local + i, Single(Real(data + 120 + i) * Real(properties + 100) + Real(origin + i)));
    ctx.f1.f64 = distance;
    if (True(Call(ctx, base, actor_path_step_passed, handle, vehicle, local, ctx.r6.u32, 0u, wantsOther, hasOtherAt, other)))
    {
        StoreFloat(actor + 2152, zero);
        Call(ctx, base, actor_move_by_direction, handle, vehicle, forward, facing);
        return Finish(1);
    }
    bool hasOther = Load8(hasOtherAt) != 0;
    if (hasOther)
    {
        StoreFloat(other + 8, zero);
        if (Normalize(ctx, base, other) == zero)
            hasOther = false;
    }

    // Does it look to the point while it goes there (ahead), or to something else?
    const double pointX = Real(toPoint), pointY = Real(toPoint + 4);
    bool keepsFacing = (bits & kKeepsFacing) != 0;
    if (keepsFacing && (Load32(properties + 32) & 2) != 0)
        if (Single(Real(actor + 2072) * pointY + Single(pointX * Real(actor + 2068))) > Real(kHalf))
            keepsFacing = false;
    bool isAhead = !keepsFacing && !(distance < Real(properties + 84));
    if (isAhead)
        Copy(facing, distance == zero ? actor + 940 : toPoint, 12);
    else
    {
        Copy(vector, toPoint, 12);
        if (keepsFacing)
            Copy(facing, actor + 2068, 12);
        else if ((Load16(actor + 1726) >> 1 & 1) != 0)
            Copy(facing, actor + 1768, 12);
        else if (Short(actor + 1512) < 3
            || !True(Call(ctx, base, actor_get_direction_to_goal, actor + 1516, handle, 1u, 0u, facing, 0u, 0u))) for (uint32_t i
            = 0; i < 3; ++i) Store32(facing + i * 4, old[i]);
        StoreFloat(facing + 8, zero);
        if (Normalize(ctx, base, facing) == zero)
            Copy(facing, actor + 940, 12);
        if (distance == zero)
            Copy(vector, facing, 12);
        Call(ctx, base, vector_to_basis_local, handle, 0u, vector, forward, local);
    }

    // If its path has a certain kind of point next, it gets told about it
    const uint32_t again = Actor(ctx, handle);
    const auto PathPoint = [&] { return path + uint32_t(int32_t(int8_t(Load8(path + 63)))) * 28 + 64; };
    if (Load8(again + 1836) != 0 && Load16(again + 1828) == 1 && Load16(PathPoint()) == 1)
    {
        Call(ctx, base, ai_point_get_world_position, PathPoint() + 12, vector);
        Call(ctx, base, actor_jump_to_point, handle, vector, 1u);
    }

    // What is near?
    uint32_t obstacles = obstacleList;
    for (uint32_t i = 0; i < 10; i += 2)
        Store16(obstacleList + i, 0);
    if (Load8(actor + 1620) != 0)
        obstacles = 0;
    else if (isAhead)
    {
        Call(ctx, base, actor_get_pathfinding_settings, handle, settings);
        Store32(frame.Address(36), vehicle);
        Store32(frame.Address(20), way);
        Store32(frame.Address(28), 0);
        Store32(frame.Address(44), kNone);
        Store32(frame.Address(4), 0);
        ctx.f1.f64 = Real(kTwenty);
        constexpr uint32_t kAbilities = h3::native::obstacles::kIgnoresSmall | h3::native::obstacles::kFollows;
        Call(ctx, base, actor_test_way_for_objects, handle, kAbilities, 2u, 1u, settings, obstacleList, 0u, origin);
        ctx.f1.f64 = Real(properties + 36);
        Call(ctx, base, points_group_by_distance, obstacleList);
    }

    // If it can't turn there well, it goes there without turning
    if (isAhead)
    {
        Call(ctx, base, actor_update_own_location, handle);
        if (Load8(actor + 917) != 0 && True(Call(ctx, base, pathfinding_sector_reference_valid, actor + 936)))
        {
            Call(ctx, base, vector2d_angle_between_doubled, forward, toPoint);
            StoreFloat(turn + 4, ctx.f1.f64);
            StoreFloat(turn + 8, one);
            Store32(frame.Address(4), obstacles);
            Store8(turn, Single(pointY * forwardX + Single(pointX * minusForwardY)) > zero ? 1 : 0);
            Store8(turn + 1, 0);
            Store8(turn + 48, 1);
            ctx.f1.f64 = Real(properties + 48);
            Call(ctx, base, vehicle_check_turn, handle, turn, data, properties, origin, forward, side);
            if (Real(turn + 8) < Real(kPointNine))
            {
                isAhead = false;
                Call(ctx, base, vector_to_basis_local, handle, 0u, toPoint, forward, local);
                Call(ctx, base, actor_set_flag_2616_bit_11, handle, 0u);
            }
        }
    }

    // Turn
    ctx.f1.f64 = zero;
    if (hasOther && isAhead)
        Call(ctx, base, actor_get_turn_to_pass_place, handle, vehicle, Load8(wantsOther) == 0 ? 1u : 0u, origin, PathPoint() + 12, other,
            obstacles);
    Call(ctx, base, actor_steer_toward, handle, vehicle, 0u, forward, facing, facing);

    // And accelerate
    Copy(vector, isAhead ? kForwardVector : local, 12);
    Store8(frame.Address(7), isAhead ? 0 : 1);
    ctx.f1.f64 = distance;
    Call(ctx, base, actor_get_driving_speed, handle, vehicle, origin, toPoint, facing, forward, hasOther ? other : 0u);
    const double wanted = ctx.f1.f64, speedZ = Single(Real(data + 128) * Real(facing + 8));
    const double speed = Single(Real(data + 120) * Real(facing) + Single(Real(data + 124) * Real(facing + 4) + speedZ));
    double most = Real(properties + 128), gain = Real(kUsualGain);
    if (most > zero)
        gain = Real(properties + 132);
    else
        most = Real(kUsualSpeed);
    if (Real(data + 992) > zero)
    {
        // It is faster with a boost
        Call(ctx, base, unit_get_boost, vehicle);
        const double boost = Single(Real(TagData(Load32(data)) + 720) - one);
        most = Single(Single(ctx.f1.f64 * boost + one) * most);
    }
    // Push as much as is wanted, and more while it is slower than that
    double push = Single(Single(wanted - Single(speed / most)) * gain + wanted);
    double kept = zero;
    if (push > zero)
    {
        // Not more at once than the vehicle allows
        if (const double change = Real(properties + 120); change > zero)
        {
            const double before = Real(actor + 2144), more = Single(push - before);
            push = Single(before + (more < change ? more : change));
        }
        if (push > zero)
            kept = push;
    }
    StoreFloat(actor + 2152, kept);
    push = Limit(push, -Real(properties + 104), Real(properties + 104));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(vector + i, Limit(Single(Real(vector + i) * push), Real(kMinusOne), one));
    Store16(actor + 2156, isAhead ? 1 : 0);
    for (uint32_t i = 0; i < 3; ++i)
        throttle[i] = Load32(vector + i * 4);
    return Finish(0);
})

// How fast a character may go on: slower if it follows another one that is near.
//   In:  r3 handle: the actor
//        r4 onlyLimits: 1 for only the limits, without a look for others
//        r5 lineArgument: handed on
//        r6 way: handed on
//        f1 lookAhead: how far ahead it looks
//   Out: f1 = a part of the full speed
// (name unconfirmed)
H3_REPLACE_FLOAT(8256DB00, actor_get_speed_behind_others_on_foot, {
    constexpr uint32_t kOneAndAFifth = 0x8202B128, kOneAndAHalf = 0x82026484, kPointThree = 0x82022518, kFour = 0x8202A1A4;
    constexpr uint32_t kFollows = h3::native::obstacles::kFollows, kIsCareful = 1u << 28, kIsSlow = 1 << 17;
    const uint32_t handle = ctx.r3.u32, onlyLimits = ctx.r4.u32, lineArgument = ctx.r5.u32, way = ctx.r6.u32, actor = Actor(ctx, handle);
    const double lookAhead = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5440);
    const uint32_t kindFound = frame.Address(32), found = frame.Address(40), settings = frame.Address(48), record = frame.Address(80);
    const uint32_t obstacles = frame.Address(176);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    // An actor: {.., +834 nobody holds it up, .., +1569 and +1588 a speed that was set, .., +2128 whom it follows, +2132 until when, +2136
    // since when it waits}
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));

    // Looks whether one of its own squad, or the one that it follows already, is in its way
    const auto FindOneAhead = [&] {
        const uint32_t squad = Load32(actor + 108);
        if (squad == kNone || Load32(actor + 904) != kNone)
            return;
        Call(ctx, base, actor_get_pathfinding_settings, handle, settings);
        ctx.f1.f64 = Real(kFour);
        const uint32_t own = Load32(actor + 20), seat = Load32(actor + 1748);
        // Test the way ahead, 4 long, against the others of the squad
        Call(ctx, base, path_line_record_initialize, record, actor + 856, ctx.r5.u32, kFollows, settings, actor + 2056, own, seat);
        Call(ctx, base, actor_path_request_set_actor, handle, 0u, lineArgument, 2u, 1u, record);
        for (uint32_t i = 0; i < 10; i += 2)
            Store16(obstacles + i, 0);
        const auto Add = [&](uint32_t object) { Call(ctx, base, avoidance_add_object, handle, object, record, 2u, 1u, 0u, obstacles); };
        uint32_t next = Load32(TlsElement(ctx, kActorSquads, squad, 264) + 32);
        while (next != kNone)
        {
            const uint32_t member = Actor(ctx, next), body = Load32(member + 20);
            next = Load32(member + 112);
            if (member != actor && body != kNone && body != Load32(actor + 2128))
                Add(body);
        }
        if (Load32(actor + 2128) != kNone)
            Add(Load32(actor + 2128));
        if (Short(obstacles + 2) <= 0)
            return;
        Store16(kindFound, 0);
        Call(ctx, base, actor_update_own_location, handle);
        Store32(frame.Address(12), found);
        Store32(frame.Address(20), kindFound);
        ctx.f1.f64 = Real(movement + 4);
        ctx.f2.f64 = lookAhead;
        const uint32_t kinds = Load32(kUsualPathSettings);
        if (!True(Call(ctx, base, way_find_obstacle, handle, obstacles, 2u, 1u, actor + 920, kinds, way)))
            return;
        if ((Load16(kindFound) & kFollows) == 0)
            return;
        Store32(actor + 2128, Load32(found));
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        Store16(actor + 2132, ToWhole(Single(perSecond + half)));
    };

    double speed = one;
    if (!True(onlyLimits))
    {
        FindOneAhead();
        // How it keeps its distance: from its kind, or from the kind on which that is based
        uint32_t keeping = 0;
        for (uint32_t kind = Load32(actor + 92); kind != kNone; kind = Load32(TagData(kind) + 16))
        {
            if (int32_t(Load32(TagData(kind) + 180)) > 0)
            {
                keeping = Load32(TagData(kind) + 184);
                break;
            }
        }
        // Once it stands, it waits a moment, so that it doesn't start and stop all the time
        const double wait = keeping != 0 && Real(keeping + 20) > zero ? Real(keeping + 20) : half;
        const auto Stop = [&] {
            Store32(actor + 1720, Load32(actor + 1720) & ~kHasWay);
            speed = zero;
        };
        const uint32_t since = Load32(actor + 2136), now = Load32(TlsSlot(ctx, kGameTime) + 12);
        if (Load8(actor + 834) == 0)
        {
            if (since != kNone && int32_t(now - since) < ToSteps(ctx, wait))
                Stop();  // it still waits
            else if (Load32(actor + 2128) == kNone)
                Store32(actor + 2136, kNone);
            else
            {
                const auto Setting = [&](uint32_t offset, uint32_t usual) { return Real(keeping != 0 ? keeping + offset : usual); };
                const double stopsBelow = Setting(since != kNone ? 16 : 12, since != kNone ? kHalf : kPointThree);
                ctx.f1.f64 = Real(movement + 4);
                ctx.f2.f64 = Setting(0, kOneAndAFifth);
                ctx.f3.f64 = Setting(4, kOneAndAHalf);
                ctx.f4.f64 = Setting(8, kHalf);
                Store32(frame.Address(12), 0);
                Store32(frame.Address(4), 0);
                const uint32_t body = Load32(actor + 20);
                Call(ctx, base, vehicle_get_speed_behind_others, handle, body, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, way);
                speed = ctx.f1.f64;
                const uint32_t before = Load32(actor + 2136);
                // So slow that it is better to stand still
                if (speed < stopsBelow)
                {
                    Stop();
                    if (before == kNone)
                        Store32(actor + 2136, Load32(TlsSlot(ctx, kGameTime) + 12));
                }
                else
                    Store32(actor + 2136, kNone);
            }
        }
        else
            Store32(actor + 2136, kNone);
    }
    if (!(speed < one))
        speed = one;

    // Limits
    double most = one;
    if (Load8(actor + 1569) == 0)
    {
        if (Load8(actor + 1624) == 0)
        {
            if (Load8(actor + 1629) == 0 && (Load32(actor + 1720) & kIsCareful) != 0 && Load32(actor + 2596) - 138 <= 2)
                most = half;
        }
        else
            Store32(actor + 2616, Load32(actor + 2616) | kIsSlow);
    }
    else
        most = Real(actor + 1588);
    const double ofKind = Real(movement + 32);
    return Single(speed * (ofKind > zero && most > ofKind ? ofKind : most));
})

// Finds the way of a flying actor to a firing position along the flight ways that the level's makers have drawn: where to enter such a
// way, and where to leave it.
//   In:  r3 from: from where
//        r4 ignored: an object that doesn't count
//        r5 position: the firing position
//        r6 reached: the points of flight ways that can be reached, 8 bytes each: {(2 bytes) number, +2 (2 bytes) which way, .., +6 (2
//          bytes) state, 2 is not possible}; +240 (2 bytes) how many
//        r7 path: the path to fill: {.., +1 (byte) is complete, .., +62 (byte) how many points, +64 the points, 28 bytes each}
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8256EE00, path_make_along_lines, {
    constexpr uint32_t kNoPosition = 0x8272D278, kIsOther = 0x8000, kMostPoints = 4, kImpossible = 2;
    const uint32_t from = ctx.r3.u32, ignored = ctx.r4.u32, position = ctx.r5.u32, reached = ctx.r6.u32, path = ctx.r7.u32;
    Store32(ctx.r1.u32 + 36, position);  // as the original does
    Store32(ctx.r1.u32 + 28, ignored);
    Store32(ctx.r1.u32 + 44, reached);
    Store32(ctx.r1.u32 + 52, path);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    uint32_t scenario = Load32(kScenario);
    const uint32_t group = position & 0xFFFF;
    // The firing position, and the area of the level in which it lies
    if ((position & kIsOther) != 0 || position == Load32(kNoPosition) || int32_t(group) >= int32_t(Load32(scenario + 920)))
        return 0;
    const uint32_t place = Call(ctx, base, firing_position_get, position);
    if (place == 0)
        return 0;
    const uint32_t groupData = Load32(scenario + 924) + group * 64;
    const int32_t areaNumber = Short(place + 20);
    if (areaNumber < 0 || areaNumber >= int32_t(Load32(groupData + 52)))
        return 0;
    uint32_t area = Load32(groupData + 56) + uint32_t(areaNumber) * 108;

    // Bits for points and for lines lie one after the other: with more than 32 points they overwrite each other, as in the original
    const uint32_t pointBits = frame.Address(16), areaAt = frame.Address(20), lineBits = frame.Address(24), target = frame.Address(32);
    Store32(areaAt, area);
    Call(ctx, base, ai_point_get_world_position, place, target);
    Store32(lineBits, 0);
    Store32(lineBits + 4, 0);
    const auto Word = [](uint32_t bits, int32_t which) { return bits + uint32_t(which >> 5) * 4; };
    const auto Bit = [](int32_t which) { return 1u << (which & 31); };
    double shortest = Real(kLargest);
    int32_t bestLine = -1, bestExit = -1, bestEnter = -1;
    uint32_t bestNumber = kNoneShort;

    // Every flight way ("line") that comes through the area of the firing position {+0 line, +2 point}
    for (int32_t i = 0; i < int32_t(Load32(area + 96)); i = int16_t(i + 1))
    {
        const int32_t count = int32_t(Load32(area + 96));
        const uint32_t entries = Load32(area + 100), lines = Load32(scenario + 972);
        const int32_t line = Short(entries + uint32_t(i) * 8);
        if (int32_t(Load32(scenario + 968)) <= 0 || lines == 0 || line < 0 || line >= int32_t(Load32(lines + 60)))
            continue;
        if ((Load32(Word(lineBits, line)) & Bit(line)) != 0)
            continue;
        const int32_t first = Short(entries + uint32_t(i) * 8 + 2);
        const uint32_t lineData = Load32(lines + 64) + uint32_t(line) * 12;  // {+0 how many points, +4 points}
        const auto PointAt = [&](int32_t point) { return Load32(lineData + 4) + uint32_t(point) * 12; };
        Store32(pointBits, 0);
        Store32(Word(lineBits, line), Load32(Word(lineBits, line)) | Bit(line));

        // Which of its points in this area is nearest?
        double nearestSquare = Real(kLargest);
        int32_t nearest = -1, last = first;
        for (int32_t j = i; j < count; j = int16_t(j + 1))
        {
            const uint32_t entry = entries + uint32_t(j) * 8;
            if (Short(entry) != line)
                break;
            last = Short(entry + 2);
            Store32(Word(pointBits, last), Load32(Word(pointBits, last)) | Bit(last));
            if (last < 0 || last >= int32_t(Load32(lineData)))
                continue;
            if (const double square = DistanceSquare(PointAt(last), target); square < nearestSquare)
            {
                nearestSquare = square;
                nearest = last;
            }
        }
        if (nearest == -1)
            continue;
        // Where do the points of this line begin in the list?
        int32_t firstReached = -1;
        for (int32_t j = 0; j < Short(reached + 240); j = int16_t(j + 1))
            if (Short(reached + uint32_t(j) * 8 + 2) == line)
            {
                firstReached = j;
                break;
            }

        // Go along the line into both directions from there, and look where it is best to enter it
        for (int32_t pass = 0; pass < 2; ++pass)
        {
            const int32_t direction = pass == 0 ? 1 : -1;
            int32_t leave = nearest;
            uint32_t leavePoint = PointAt(nearest);
            double rest = Distance(target, leavePoint);
            bool isFound = false;
            for (int32_t point = pass == 0 ? nearest : int16_t(nearest - 1); point >= 0 && point < int32_t(Load32(lineData));
                 point = int16_t(point + direction))
            {
                if (isFound && (pass == 0 ? point > last : point < first))
                    break;
                if ((Load32(Word(pointBits, point)) & Bit(point)) != 0)
                {
                    leave = point;
                    leavePoint = PointAt(point);
                    rest = Distance(target, leavePoint);
                }
                const int32_t which = int16_t(firstReached + point);
                if (which < 0 || which >= Short(reached + 240))
                    continue;
                const uint32_t entry = reached + uint32_t(which) * 8, at = PointAt(point);
                if (Load16(entry + 6) == kImpossible)
                    continue;
                // The whole way: to the line, along it (as a straight way), and from it to the firing position
                const double length = Single(Single(Distance(at, from) + Distance(leavePoint, at)) + rest);
                if (!(length < shortest))
                    continue;
                if (int16_t(Call(ctx, base, flight_way_point_is_in_sight, from, ignored, uint32_t(which), reached)) != 1)
                    continue;
                shortest = length;
                bestLine = line;
                bestExit = leave;
                bestEnter = point;
                bestNumber = Load16(entry);
                isFound = true;
            }
        }
        area = Load32(areaAt);
        scenario = Load32(kScenario);
    }
    if (bestLine == -1 || bestNumber == kNoneShort || bestEnter == -1 || bestExit == -1)
        return 0;

    // Fill the path: the points of the line, then the firing position if there is still room
    const uint32_t lines = int32_t(Load32(scenario + 968)) > 0 ? Load32(scenario + 972) : 0;
    const uint32_t lineData = Load32(lines + 64) + uint32_t(bestLine) * 12;
    const auto SetPoint = [&](uint32_t which, uint32_t at) {
        const uint32_t point = path + 64 + which * 28;
        for (const uint32_t offset : { 0u, 4u, 6u, 8u, 10u, 24u, 26u })
            Store16(point + offset, kNoneShort);
        Copy(point + 12, at, 12);
        Store16(point + 2, 0);
    };
    uint32_t count = 0;
    for (int32_t point = bestEnter; count < kMostPoints; point = int16_t(point + (bestExit > bestEnter ? 1 : -1)))
    {
        SetPoint(count++, Load32(lineData + 4) + uint32_t(point) * 12);
        if (point == bestExit)
            break;
    }
    const bool isComplete = count < kMostPoints;
    if (isComplete)
        SetPoint(count++, target);
    Store8(path + 1, isComplete ? 1 : 0);
    Store8(path + 62, count);
    return 1;
})
