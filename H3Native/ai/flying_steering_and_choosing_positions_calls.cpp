// How an AI character flies and steers a vehicle through the air: in which direction to go, how to keep away from walls, how far to turn in
// one tick, and how much to push. And how a character that fights chooses the place where it wants to be.
//
// actor_fly_update asks actor_fly_avoid_walls for the way around walls and actor_fly_turn_toward for the new direction.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B9DD8, actor_path_step_passed);
H3_GAME_FUNCTION(820BA100, actor_fly_avoid_walls);
H3_GAME_FUNCTION(820BACC8, actor_move_along_direction);
H3_GAME_FUNCTION(820BAE18, actor_fly_turn_toward);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820BB3B0, actor_get_driving_speed);
H3_GAME_FUNCTION(820BBBD0, vector_to_basis_local);
H3_GAME_FUNCTION(820BBCF0, basis_from_forward_with_up_fallback);
H3_GAME_FUNCTION(820C4F50, actor_squad_area_contains_firing_position);
H3_GAME_FUNCTION(820C78E0, actor_get_stance);
H3_GAME_FUNCTION(820C80F0, actor_prop_set_next_look);
H3_GAME_FUNCTION(820CB558, actor_get_task_stage);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CC5B0, creature_find_way_and_tell);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211AE50, place_choice_note_situation);
H3_GAME_FUNCTION(8211BBC8, actor_find_firing_places);
H3_GAME_FUNCTION(8211D200, actor_get_combat_ranges);
H3_GAME_FUNCTION(8211D998, actor_recently_used_point);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82504C30, actor_set_flag_2616_bit_11);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82510E20, scenario_path_get_direction);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82562630, area_find_value);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kForward = 0x8203AACC;       // the directions (1, 0, 0), (0, 1, 0) and (0, 0, 1)
    constexpr uint32_t kLeft = 0x8203AAD8;
    constexpr uint32_t kUp = 0x8203AAE4;
    constexpr uint32_t kDown = 0x8203AB18;
    constexpr uint32_t kThousandth = 0x8203AA78, kTenth = 0x82022DBC, kTwo = 0x820242D8;
    constexpr uint32_t kFullTurn = 0x820249C8;  // 6.2831855: angles are in radians: 2 pi
    constexpr uint32_t kQuarterTurn = 0x82000A90;  // 1.5707964
    constexpr uint32_t kDegree = 0x82024FD4;  // 0.017453292: a degree in radians

    // How a character uses a vehicle (properties of a kind of character and a kind of vehicle) {.., +32 bits, +36 at which distance it aims for the
    // end itself, or how wide it is, +44 where it slows down, +48 how narrow it turns, .., +64 most degrees up or down, +68 most degrees to turn
    // in a tick, +72 how strongly it turns, .., +84 how far it avoids walls, +88 how far it looks for walls, +92 least speed, +96 at which angle
    // to the way it goes ahead, .., +104 how much it pushes, .., +124 how much of the last push stays, +128 +132 against sliding}
    constexpr uint32_t kSlowsDownAt = 44;
    // What an actor remembers about flying
    constexpr uint32_t kIsTurning = 2140, kStays = 2141, kLastMode = 2142, kYaw = 2144, kNewYaw = 2148, kPitch = 2152, kNewPitch = 2156, kPush = 2164,
                       kLastPush = 2176, kHasStartPlace = 2580, kStartPlace = 2584;
    constexpr uint32_t kVehicle = 904, kFacing = 940;  // in an actor

    using namespace h3::native::cseries::vectors;
    // from + direction * by, rounded only once
    Vector Along(const Vector& from, const Vector& direction, double by)
    {
        return {Single(direction.x * by + from.x), Single(direction.y * by + from.y), Single(direction.z * by + from.z)};
    }
    // a * partOfA + b * (1 - partOfA), with the second part already worked out
    Vector Blend(const Vector& a, double partOfA, const Vector& b, double partOfB)
    {
        const auto One = [&](double x, double y) { return Single(Single(partOfA * x) + Single(partOfB * y)); };
        return {One(a.x, b.x), One(a.y, b.y), One(a.z, b.z)};
    }
    // How far one goes in the direction of the other, added in the order y, x, z
    double DotYXZ(const Vector& a, const Vector& b)
    {
        double sum = Single(a.y * b.y);
        sum = Single(a.x * b.x + sum);
        return Single(a.z * b.z + sum);
    }

    double Clamp(double value, double low, double high)
    {
        const double atLeast = value > low ? value : low;
        return atLeast < high ? atLeast : high;
    }
    // Every so many seconds something repeats: how much of the present round is over, 0 to 1
    double PartOfRound(const PPCContext& ctx, double seconds)
    {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const double ticks = Single(Single(double(Short(time + 4))) * seconds);
        const int32_t round = objects::TruncateToInt32(Single(ticks + Real(kHalf))), now = int32_t(Load32(time + 12));
        const int32_t rest = round != 0 ? now % round : now;
        return Single(Single(double(rest)) / Single(double(round)));
    }
}

// Decides where a flying character, or one that steers a flying vehicle, goes in this tick: which way it looks and how it pushes itself.
//   In:  r3 the actor; r4 its body or vehicle; r5 the way that is left to go; r6 where to put in which direction it looks; r7 where to put how it
//        pushes (ahead, left, up, each -1 to 1); r8 0 in the first call for a tick
//   Out: r3 = 1 when it has come past this point of its way
// (name unconfirmed)
H3_REPLACE_INT(820B8F80, actor_fly_update, {
    // Ways to fly: 2 straight to the end, 3 on, in the direction in which it looks, until there is room to turn
    constexpr uint32_t kStraight = 2, kAhead = 3;
    constexpr uint32_t kSlow = 0x820008D0;                              // 0.16, the square of 0.4
    constexpr uint32_t kSevenSeconds = 0x820397E8, kThreeSeconds = 0x820242D4;
    constexpr uint32_t kGentle = 0x8203385C;                            // 0.2
    constexpr uint32_t kMostNear = 0x820265BC;                          // 0.9
    constexpr uint32_t kLowest = 0x820254E4, kFour = 0x8202A1A4, kMinusOne = 0x82032938;
    constexpr uint32_t kSameDirection = 0x82000C70, kHalfWhole = 0x82000CE0, kThreeQuarters = 0x82058BC8;  // of twice the usual precision
    constexpr uint32_t kMostlySame = 0x820018E8;                        // 0.85
    constexpr uint32_t kIsFlying = 1, kGoesStraight = 2, kIsBlocked = 0x200;  // bits at +1720
    const uint32_t handle = ctx.r3.u32, bodyHandle = ctx.r4.u32, wayAt = ctx.r5.u32, facingOut = ctx.r6.u32, pushOut = ctx.r7.u32,
                   callNumber = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    const uint32_t actor = Actor(ctx, handle), body = Data(ctx, bodyHandle);
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(body));
    Store32(actor + 1720, Load32(actor + 1720) & ~kIsBlocked);
    const uint32_t isLast = frame.Address(16), goesOn = frame.Address(17), speedAt = frame.Address(20), nearAt = frame.Address(24),
                   ahead2D = frame.Address(24), facing2D = frame.Address(40), work = frame.Address(56), facing = frame.Address(72),
                   push = frame.Address(88), place = frame.Address(104), away = frame.Address(120), way = frame.Address(136);
    const double zero = Real(kZero), one = Real(kOne);
    Store8(isLast, 0);

    // What was new in the last tick is the old now
    if (int16_t(callNumber) == 0)
    {
        StoreFloat(actor + kYaw, Real(actor + kNewYaw));
        StoreFloat(actor + kPitch, Real(actor + kNewPitch));
        Copy(actor + kLastPush, actor + kPush, 12);
    }
    if (Load32(actor + kVehicle) == kNone)
        Store32(actor + 2596, Call(ctx, base, actor_get_stance, handle));
    // Without a better idea: look where it looks, and don't push
    Copy(facing, actor + kFacing, 12);
    Copy(push, kZeroVector, 12);
    Copy(away, kZeroVector, 12);
    Call(ctx, base, object_get_origin, bodyHandle, place);
    Copy(way, wayAt, 12);
    Call(ctx, base, vector3d_normalize, way);
    const double distance = ctx.f1.f64;

    const auto Finish = [&](uint32_t hasPassed) {
        Store8(actor + 1628, 0);
        Store8(actor + 1629, 0);
        Copy(actor + kPush, push, 12);
        Copy(facingOut, facing, 12);
        Copy(pushOut, push, 12);
        return hasPassed;
    };
    if (properties == 0)
    {
        // This character can't use such a vehicle
        Store8(actor + kIsTurning, 0);
        return Finish(0);
    }

    if ((Load32(actor + 1720) & kIsFlying) == 0)
    {
        // It has no way to go: it hovers. When it is slow, it drifts around its place in a pattern that repeats, and away from the ground
        Call(ctx, base, object_get_velocities, bodyHandle, way, 0u);
        const Vector speed = ReadVector(way);
        Store8(actor + kIsTurning, 0);
        Store8(actor + kStays, 1);
        if (DotYXZ(speed, speed) < Real(kSlow))
        {
            Copy(away, kZeroVector, 12);
            Copy(way, kDown, 12);
            StoreFloat(speedAt, zero);
            StoreFloat(nearAt, zero);
            Call(ctx, base, actor_fly_avoid_walls, handle, bodyHandle, way, way, away, speedAt, nearAt, 0u);
            const double firstRound = PartOfRound(ctx, Real(kSevenSeconds)), secondRound = PartOfRound(ctx, Real(kThreeSeconds));
            // The nearer the ground, the smaller is the area in which it drifts: up to 2 units
            const double most = Single(Single(one - Clamp(Real(nearAt), zero, Real(kMostNear))) * Real(kTwo));
            if (Load8(actor + kHasStartPlace) == 0)
            {
                Store8(actor + kHasStartPlace, 1);
                Copy(actor + kStartPlace, place, 12);
            }
            const Vector start = ReadVector(actor + kStartPlace), here = ReadVector(place);
            WriteVector(way, {Single(start.x - here.x), Single(start.y - here.y), Single(start.z - here.z)});
            Call(ctx, base, vector3d_normalize, way);
            const double off = Clamp(ctx.f1.f64, zero, most);
            // Two circles of different length give a pattern that doesn't look regular
            const double turn = Real(kFullTurn);
            ctx.f1.f64 = Single(firstRound * turn);
            Call(ctx, base, math_cosine);
            const double x = Single(ctx.f1.f64);
            StoreFloat(work, x);
            ctx.f1.f64 = Single(secondRound * turn);
            Call(ctx, base, math_cosine);
            StoreFloat(work + 8, Real(way + 8));
            StoreFloat(work + 4, Single(ctx.f1.f64));
            Call(ctx, base, vector3d_normalize, work);
            // The further it is from its place, the more it goes back there
            const double back = Single(off / most);
            WriteVector(work, Blend(ReadVector(way), back, ReadVector(work), Single(one - back)));
            Call(ctx, base, vector3d_normalize, work);
            Call(ctx, base, vector_to_basis_local, handle, 1u, work, facing, push);
            const double gentle = Real(kGentle);
            const Vector full = ReadVector(push);
            WriteVector(push, {Single(full.x * gentle), Single(full.y * gentle), Single(full.z * gentle)});
            if (Real(push + 8) < gentle)
                StoreFloat(push + 8, zero);
        }
        Call(ctx, base, actor_move_along_direction, handle, bodyHandle, actor + kFacing, 0u, facing);
        return Finish(0);
    }

    Store8(actor + kHasStartPlace, 0);
    ctx.f1.f64 = distance;
    if (True(Call(ctx, base, actor_path_step_passed, handle, bodyHandle, place, 0u, 1u, isLast, goesOn, work)))
    {
        // It has reached this point of the way
        constexpr uint32_t kMayEnd = 0x20, kHasEnded = 0x10;
        Store8(actor + kIsTurning, 0);
        Store8(actor + kStays, 1);
        Call(ctx, base, actor_move_along_direction, handle, bodyHandle, actor + kFacing, 0u, facing);
        if (Load8(isLast) == 0 && Load16(actor + 1724) == 3 && (Load16(actor + 1726) & kMayEnd) != 0)
            Store16(actor + 1726, Load16(actor + 1726) | kHasEnded);
        return Finish(1);
    }

    // The way and the direction in which it looks, both seen from above
    Call(ctx, base, actor_update_own_location, handle);
    const Vector toGo = ReadVector(wayAt), here = ReadVector(place);
    const double endX = Single(toGo.x + here.x), endY = Single(toGo.y + here.y);
    Copy(work, wayAt, 8);
    Call(ctx, base, vector2d_normalize, work);
    const double flatDistance = ctx.f1.f64;
    Copy(facing2D, actor + kFacing, 8);
    Call(ctx, base, vector2d_normalize, facing2D);
    const double facingX = Real(facing2D), facingY = Real(facing2D + 4), wayX = Real(work), wayY = Real(work + 4);
    const double slowsDownAt = Real(properties + kSlowsDownAt), isNear = Single(slowsDownAt * ppc::LoadDouble(kHalfWhole));
    // 1 straight to it, 0 at a right angle, -1 away from it
    const auto SameDirection = [&] { return Single(wayY * facingY + Single(wayX * facingX)); };
    const double turnsNear = Real(properties + 36) > zero ? Real(properties + 36) : Real(body + 44);
    StoreFloat(speedAt, one);
    constexpr uint32_t kGoesThrough = 4, kMayNotTurn = 2;  // bits at +1726: doesn't stop at the end; ..
    const auto GoesThrough = [&] { return (Load16(actor + 1726) & kGoesThrough) != 0; };

    // Can it fly straight to the end, or does it have to go on a while first, because it can't turn so quickly?
    const auto CanGoStraight = [&] {
        if (Load8(actor + kIsTurning) != 0)
            return !(SameDirection() < ppc::LoadDouble(kSameDirection)) && (GoesThrough() || !(flatDistance < isNear));
        // The circle that it would fly when it turned toward the end. If the end is inside, it can't be reached that way
        const bool isOnLeft = Single(toGo.y * facingX + Single(toGo.x * -facingY)) > zero;
        const double radius = Real(properties + 48), side = isOnLeft ? radius : -radius;
        const double middleX = Single(side * -facingY + here.x), middleY = Single(side * facingX + here.y);
        const double offX = Single(endX - middleX), offY = Single(endY - middleY);
        const double off = Single(std::sqrt(Single(offY * offY + Single(offX * offX))));
        if (off < radius && !(Load16(actor + kLastMode) == kStraight && GoesThrough()))
            return false;
        if (!GoesThrough() && flatDistance < isNear)
            return false;
        ctx.f1.f64 = Real(properties + 96);
        const double same = SameDirection();
        Call(ctx, base, math_cosine);
        return same > Single(ctx.f1.f64);
    };
    // 1 far from the end, less when it comes near it
    const auto SlowDown = [&] {
        const double part = Single(Single(slowsDownAt - flatDistance) / Single(slowsDownAt - isNear));
        return part < one ? part : one;
    };
    const bool canGoStraight = CanGoStraight();
    Copy(facing, wayAt, 12);
    uint32_t mode = kAhead;
    if (!(flatDistance < Real(properties + 84)) && canGoStraight && (Load16(actor + 1726) & kMayNotTurn) == 0 &&
        (Load32(actor + 1720) & kGoesStraight) == 0)
    {
        const uint32_t isFree = Call(ctx, base, actor_fly_avoid_walls, handle, bodyHandle, facing, wayAt, away, speedAt, nearAt, 1u);
        const double half = Real(kHalf);
        Store8(actor + kStays, 0);
        if (True(isFree))
        {
            mode = kStraight;
            if (!GoesThrough() && flatDistance < slowsDownAt)
                StoreFloat(facing + 8, Single(Single(one - SlowDown()) * Real(facing + 8)));  // near the end it flies more level
            Call(ctx, base, vector3d_normalize, facing);
            if (ctx.f1.f64 > zero && std::fabs(Real(facing + 8)) > half)
            {
                // Not steeper than 30 degrees: the height is limited to a half, and the rest is made longer to fit
                const double flat = Single(std::sqrt(ppc::LoadDouble(kThreeQuarters)));
                Call(ctx, base, vector2d_normalize, facing);
                if (ctx.f1.f64 > zero)
                {
                    StoreFloat(facing, Single(Real(facing) * flat));
                    StoreFloat(facing + 4, Single(Real(facing + 4) * flat));
                    StoreFloat(facing + 8, Clamp(Real(facing + 8), Real(kLowest), half));
                }
            }
        }
        else
            Store8(actor + kIsTurning, 1);  // something is in the way
        Call(ctx, base, vector3d_normalize, facing);
        if (ctx.f1.f64 == zero)
            Copy(facing, actor + kFacing, 12);
    }
    else
    {
        Store8(actor + kStays, 0);
        Store8(actor + kIsTurning, 1);
        if (flatDistance < turnsNear)
            Copy(facing, actor + kFacing, 12);  // too near to turn: it goes on until there is more room
        Call(ctx, base, actor_fly_avoid_walls, handle, bodyHandle, facing, wayAt, away, speedAt, nearAt, 0u);
    }
    const double half = Real(kHalf);

    double turns = zero;  // how quickly it turns
    if (mode == kStraight)
    {
        turns = Real(actor + 1616);  // a script may have set it
        if (turns == zero)
        {
            // The nearer the end is, and the further to the side, the quicker it must turn
            const double square = Single(flatDistance * flatDistance), least = Real(kThousandth);
            const double ratio = Single(Real(properties + kSlowsDownAt) * half);
            const double isClose = Single(Single(Single(ratio * ratio) / (square > least ? square : least)) * half);
            const double same = SameDirection();
            const double isAside = Single(Single(one - (same > zero ? same : zero)) * half);
            turns = Single(Single(isAside * isClose) * Real(kFour));
        }
        turns = Clamp(turns, Real(properties + 92), one);
        if (!(turns > Real(nearAt)))
            turns = Real(nearAt);  // and near a wall quicker, too
    }
    // From here on the place where the nearness was is used for this direction
    Copy(ahead2D, facing, 12);
    if (mode == kAhead)
        Call(ctx, base, actor_move_along_direction, handle, bodyHandle, actor + kFacing, facing, facing);
    else
    {
        ctx.f1.f64 = turns;
        Call(ctx, base, actor_fly_turn_toward, handle, bodyHandle, facing, 0u, actor + kFacing, facing);
    }
    StoreFloat(actor + 2160, turns);

    // How much does it push? As seen from the direction in which it looks now
    const double strength = Real(properties + 104);
    Call(ctx, base, vector2d_normalize, ahead2D);
    ctx.f1.f64 = distance;
    Store8(frame.Address(7), mode == kStraight ? 0 : 1);  // the ninth value goes on the stack
    Call(ctx, base, actor_get_driving_speed, handle, bodyHandle, place, work, ahead2D, facing2D, 0u);
    double speed = Single(ctx.f1.f64 * strength);
    Call(ctx, base, vector_to_basis_local, handle, 1u, way, facing, push);
    Vector pushes = ReadVector(push);
    if (mode == kStraight)
    {
        constexpr uint32_t kPushesAnywhere = 4;  // bit: it can fly to the side, too
        Store8(actor + kIsTurning, 0);
        if ((Load32(properties + 32) & kPushesAnywhere) == 0)
            pushes = {one, zero, flatDistance < slowsDownAt ? Single(SlowDown() * pushes.z) : zero};
    }
    if (speed > Real(speedAt))
        speed = Real(speedAt);
    pushes = {Single(pushes.x * speed), Single(pushes.y * speed), Single(speed * pushes.z)};
    if (Real(properties + 128) > zero)
    {
        // Against sliding: compares its real speed in each direction with what it wants, and adds the root of the difference
        constexpr uint32_t kSpeed = 120;  // in the body
        Call(ctx, base, basis_from_forward_with_up_fallback, facing, kUp, facing2D, place, work);
        const Vector moves = ReadVector(body + kSpeed), looks = ReadVector(facing), left = ReadVector(place), up = ReadVector(work);
        const double share = Single(one / Real(properties + 128)), correction = Real(properties + 132);
        const double isAhead =
            Single(moves.x * looks.x + Single(moves.z * looks.z + Single(moves.y * looks.y)));
        const double isLeft = Single(moves.x * left.x + Single(moves.y * left.y + Single(moves.z * left.z)));
        const double isUp = Single(up.x * moves.x + Single(moves.y * up.y + Single(moves.z * up.z)));
        const auto Correct = [&](double wanted, double real) {
            const double missing = Single(wanted - share * real);
            const double root = Single(Single(std::sqrt(std::fabs(missing))) * (missing < zero ? -1.0 : 1.0));
            return Single(root * correction + wanted);
        };
        pushes = {Correct(pushes.x, isAhead), Correct(pushes.y, isLeft), Correct(pushes.z, isUp)};
    }
    // Away from walls, too, and not too sudden: a part of the last push stays
    const Vector fromWalls = ReadVector(away);
    const Vector sum = {Single(fromWalls.x + pushes.x), Single(fromWalls.y + pushes.y), Single(fromWalls.z + pushes.z)};
    const double stays = Real(properties + 124), least = Real(kMinusOne);
    const Vector smooth = Blend(ReadVector(actor + kLastPush), stays, sum, Single(one - stays));
    WriteVector(push, {Clamp(smooth.x, least, one), Clamp(smooth.y, least, one), Clamp(smooth.z, least, one)});

    if (Load8(actor + 1623) != 0 && (Load32(actor + 1720) & kIsFlying) != 0 && !True(Call(ctx, base, unit_has_active_stimulus, bodyHandle))
        && distance > zero)
    {
        // It has to hurry: once it moves in the right direction, it may use its boost (probably)
        Call(ctx, base, object_get_velocities, Load32(actor + 20), away, 0u);
        Call(ctx, base, vector3d_normalize, away);
        if (ctx.f1.f64 > zero)
        {
            const Vector moves = ReadVector(away), to = ReadVector(way);
            const double same = Single(moves.x * to.x + Single(to.y * moves.y + Single(to.z * moves.z)));
            if (same > Real(kMostlySame))
                Call(ctx, base, actor_set_flag_2616_bit_11, handle, 1u);
        }
    }
    Store16(actor + kLastMode, mode);
    return Finish(0);
})

// Looks ahead for walls with four lines: from above, left, below and right of a flying body. If one meets a wall, the way is bent away from it.
//   In:  r3 the actor; r4 its body or vehicle; r5 the direction to fly, changed when r10 is 1; r6 the way to go; r7 where to put a push away from
//        walls; r8 where to put how fast it may go (0 to 1); r9 where to put how near a wall is (0 to 1); r10 1: look along the body itself,
//        0: look along r5. The push is given as seen from the body
//   Out: r3 = 1 when nothing is near
// (name unconfirmed)
H3_REPLACE_INT(820BA100, actor_fly_avoid_walls, {
    constexpr uint32_t kSpeedShare = 0x820226CC, kLeastSpeed = 0x82022518;  // 0.7 and 0.3
    const uint32_t handle = ctx.r3.u32, bodyHandle = ctx.r4.u32, direction = ctx.r5.u32, wayAt = ctx.r6.u32, push = ctx.r7.u32,
                   speedAt = ctx.r8.u32, nearAt = ctx.r9.u32;
    const bool usesBody = True(ctx.r10.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 496);
    const uint32_t up = frame.Address(8), left = frame.Address(24), ahead = frame.Address(40), work = frame.Address(56),
                   turned = frame.Address(72), starts = frame.Address(128), hit = frame.Address(176);
    const uint32_t body = Data(ctx, bodyHandle);
    Store16(hit + 32, kNone);
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(body));
    const double zero = Real(kZero), one = Real(kOne), farthest = Real(kLargest);
    Copy(turned, direction, 12);
    StoreFloat(nearAt, zero);
    // Some don't care for walls
    if (Load8(Actor(ctx, handle) + 830) != 0)
        return 1;
    double reach = Real(properties + 88);
    if (!(reach > zero))
        return 1;

    // Walls behind the end don't matter: look no further than the way goes in this direction
    Copy(up, wayAt, 12);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, up);
    const Vector to = ReadVector(up), looks = ReadVector(direction);
    const Vector far = {Single(looks.x * reach), Single(looks.y * reach), Single(looks.z * reach)};
    const double inDirection = Single(to.y * far.y + Single(far.x * to.x + Single(to.z * far.z)));
    if (reach > inDirection)
        reach = inDirection;
    WriteVector(push, {zero, zero, zero});

    // Three directions at right angles to each other: ahead, left and up
    uint32_t aheadAt = ahead, upAt = up;
    if (usesBody)
    {
        aheadAt = body + 96;
        upAt = body + 108;
        const Vector a = ReadVector(aheadAt), u = ReadVector(upAt);
        WriteVector(left, {Single(a.z * u.y - Single(a.y * u.z)), Single(a.x * u.z - Single(u.x * a.z)), Single(u.x * a.y - Single(a.x * u.y))});
    }
    else
    {
        Copy(ahead, direction, 12);
        Call(ctx, base, vector3d_normalize, ahead);
        if (ctx.f1.f64 == zero)
            Copy(ahead, kForward, 12);
        const Vector a = ReadVector(ahead);
        const double xPart = Single(a.x * zero), zPart = Single(a.z * zero);
        WriteVector(left, {Single(zPart - a.y), Single(a.x - zPart), Single(a.y * zero - xPart)});
        Call(ctx, base, vector3d_normalize, left);
        if (ctx.f1.f64 == zero)
            Copy(left, kLeft, 12);
        WriteVector(up, Cross(a, ReadVector(left)));
        Call(ctx, base, vector3d_normalize, up);
        if (ctx.f1.f64 == zero)
            Copy(up, kUp, 12);
    }

    // The four lines start at the sides of the body, as far out as it is wide
    enum : uint32_t { kAbove, kAtLeft, kBelow, kAtRight, kLines };
    const double width = Real(properties + 36);
    Copy(work, body + 32, 12);
    StoreFloat(speedAt, one);
    const Vector middle = ReadVector(work), leftward = ReadVector(left);
    WriteVector(starts + 12 * kAbove, Along(middle, ReadVector(upAt), width));
    WriteVector(starts + 12 * kAtLeft, Along(middle, leftward, width));
    WriteVector(starts + 12 * kBelow, Along(middle, ReadVector(upAt), -width));
    WriteVector(starts + 12 * kAtRight, Along(middle, leftward, -width));
    const double length = Single(width + reach);
    double nearest = farthest;
    double freeWay[kLines] = {};
    bool isBlocked[kLines] = {};
    bool isFree = true;
    for (uint32_t i = 0; i < kLines; ++i)
    {
        const Vector a = ReadVector(aheadAt);
        WriteVector(work, {Single(a.x * length), Single(length * a.y), Single(a.z * length)});
        if (!True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestFlight)}, 0u, starts + 12 * i, work, bodyHandle, kNone,
            kNone, hit))) continue;
        // How far can it fly there? Less than a tenth is never reckoned with
        double here = Single(length * Real(hit + 4) - width);
        const double tenth = Real(kTenth);
        if (Single(here / reach) < tenth)
        {
            here = Single(reach * tenth);
            isFree = false;
        }
        isBlocked[i] = true;
        freeWay[i] = here;
        if (here < nearest)
            nearest = here;
    }

    // Closer to a wall than a tenth of the way, it doesn't turn at all: the caller has to find something else
    if (isFree)
    {
        const double steepest = Real(properties + 64) > zero ? Single(Real(properties + 64) * Real(kDegree)) : Real(kQuarterTurn);
        // The nearer the wall, the slower
        if (nearest < farthest)
        {
            const double part = Single(Single(one / reach) * nearest);
            StoreFloat(speedAt, Single(part * Real(kSpeedShare) + Real(kLeastSpeed)));
            StoreFloat(nearAt, Single(one - Clamp(part, zero, one)));
        }
        // The nearer the wall, the more it turns away from it, and pushes itself away. The root makes that start early
        double turnsUp = zero, turnsLeft = zero;
        const auto Turn = [&](uint32_t line) {
            const double isNear = Single(one - Single(freeWay[line] / reach));
            const double root = Single(std::sqrt(isNear > zero ? isNear : zero));
            return Vector{Clamp(Single(root * steepest), zero, steepest), root, 0};  // {the angle, the push}
        };
        if (isBlocked[kAbove])
        {
            const Vector turn = Turn(kAbove);
            turnsUp = turn.x;
            StoreFloat(push + 8, Single(Real(push + 8) - turn.y));
        }
        if (isBlocked[kAtLeft])
        {
            const Vector turn = Turn(kAtLeft);
            turnsLeft = -turn.x;
            StoreFloat(push + 4, Single(Real(push + 4) - turn.y));
        }
        if (isBlocked[kBelow])
        {
            const Vector turn = Turn(kBelow);
            turnsUp = Single(turnsUp - turn.x);
            StoreFloat(push + 8, Single(turn.y + Real(push + 8)));
        }
        if (isBlocked[kAtRight])
        {
            const Vector turn = Turn(kAtRight);
            turnsLeft = Single(turn.x + turnsLeft);
            StoreFloat(push + 4, Single(turn.y + Real(push + 4)));
        }
        const auto Rotate = [&](double angle, uint32_t axis) {
            ctx.f1.f64 = angle;
            Call(ctx, base, math_cosine);
            const double cosine = Single(ctx.f1.f64);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_sine);
            ctx.f2.f64 = cosine;
            ctx.f1.f64 = Single(ctx.f1.f64);
            Call(ctx, base, vector3d_rotate_about_axis, turned, axis);
        };
        Rotate(turnsUp, left);
        Rotate(turnsLeft, upAt);
    }
    if (usesBody)
    {
        // The push is already as the body sees it
        Copy(direction, turned, 12);
        return isFree ? 1 : 0;
    }

    // Turns the push from the three directions above into those of the level, and from there into those of the body
    const Vector ahead3 = ReadVector(aheadAt), up3 = ReadVector(upAt), l = ReadVector(left), p = ReadVector(push);
    const Vector a = ReadVector(body + 96), u = ReadVector(body + 108);
    const double x = Single(Single(Single(p.y * l.x) + Single(ahead3.x * p.x)) + Single(up3.x * p.z));
    const double y = Single(Single(Single(l.y * p.y) + Single(p.x * ahead3.y)) + Single(p.z * up3.y));
    const double z = Single(Single(Single(l.z * p.y) + Single(p.x * ahead3.z)) + Single(up3.z * p.z));
    const Vector side = {Single(a.z * u.y - Single(a.y * u.z)), Single(a.x * u.z - Single(u.x * a.z)), Single(u.x * a.y - Single(a.x * u.y))};
    StoreFloat(push + 8, Single(x * u.x + Single(u.z * z + Single(u.y * y))));
    StoreFloat(push, Single(a.x * x + Single(a.z * z + Single(a.y * y))));
    StoreFloat(push + 4, Single(side.y * y + Single(side.x * x + Single(side.z * z))));
    return isFree ? 1 : 0;
})

// Turns the direction in which a flying character looks toward another one, but not faster and not steeper than it is able to.
//   In:  r3 the actor; r4 its body or vehicle; r5 the direction that it wants; r7 the one that it has; r8 where to put the new one; f1 how quickly it
//        may turn (0 to 1)
//   Out: actor +2148 and +2156, how far it turned to the side and up; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820BAE18, actor_fly_turn_toward, {
    const uint32_t handle = ctx.r3.u32, bodyHandle = ctx.r4.u32, wanted = ctx.r5.u32, present = ctx.r7.u32, out = ctx.r8.u32;
    const double quickness = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t present2D = frame.Address(0), work = frame.Address(8), axis = frame.Address(24);
    const uint32_t actor = Actor(ctx, handle), body = Data(ctx, bodyHandle);
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(body));
    const double zero = Real(kZero);
    // Both directions as seen from above
    Copy(work, wanted, 8);
    StoreFloat(work + 8, zero);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, work);
    const double wantedLength = ctx.f1.f64;
    Copy(present2D, present, 8);
    Copy(axis, present, 8);
    StoreFloat(axis + 8, zero);
    uint32_t result = Call(ctx, base, vector3d_normalize, axis);
    if (ctx.f1.f64 == zero)
        Copy(axis, present, 12);
    bool canTurn = wantedLength > zero;
    if (canTurn)
    {
        result = Call(ctx, base, vector2d_normalize, present2D);
        canTurn = ctx.f1.f64 != zero;
    }
    if (!canTurn)
    {
        // Straight up or down: there is no angle to the side. It goes on as before
        StoreFloat(actor + kNewYaw, zero);
        StoreFloat(actor + kNewPitch, zero);
        Copy(out, actor + kFacing, 12);
        return result;
    }

    // How far is it to turn to the side, and up?
    Call(ctx, base, vector2d_angle_between, present2D, work);
    double yaw = ctx.f1.f64;
    if (Real(properties + 72) > zero)
        yaw = Single(Real(properties + 72) * yaw);
    Call(ctx, base, vector3d_angle_between_any, work, wanted);
    const double wantedPitch = Real(wanted + 8) < zero ? -ctx.f1.f64 : ctx.f1.f64;
    Call(ctx, base, vector3d_angle_between_any, present, axis);
    const double presentPitch = Real(present + 8) < zero ? -ctx.f1.f64 : ctx.f1.f64;
    const double degree = Real(kDegree);
    const double most = Real(properties + 64) > zero ? Single(Real(properties + 64) * degree) : Real(kQuarterTurn);
    yaw = Clamp(yaw, -most, most);
    const double pitch = Clamp(Single(wantedPitch - presentPitch), -most, most);
    // It can only turn a bit faster or slower than in the last tick. To slow down is always possible, to turn faster depends on f1
    const double mostChange = Real(properties + 68) > zero ? Single(Real(properties + 68) * degree) : Real(kFullTurn);
    const auto Change = [&](double before, double wish) {
        const double change = Single(wish - before);
        const double limit = Single(before * change) < zero ? mostChange : Single(mostChange * quickness);
        return Single(before + Clamp(change, -limit, limit));
    };
    const double newYaw = Change(Real(actor + kYaw), yaw), newPitch = Change(Real(actor + kPitch), pitch);

    const auto Rotate = [&](double angle, uint32_t around) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f2.f64 = cosine;
        ctx.f1.f64 = Single(ctx.f1.f64);
        return Call(ctx, base, vector3d_rotate_about_axis, work, around);
    };
    // Turn the present direction to the side
    Copy(work, present, 12);
    Rotate(newYaw, kUp);
    // Up and down is around the right side of the body
    const Vector ahead = ReadVector(body + 96), up = ReadVector(body + 108);
    WriteVector(axis, {Single(up.z * ahead.y - Single(up.y * ahead.z)), Single(up.x * ahead.z - Single(ahead.x * up.z)),
                       Single(ahead.x * up.y - Single(up.x * ahead.y))});
    result = Rotate(newPitch, axis);
    // Remember how far it turned, and give the direction back
    StoreFloat(actor + kNewYaw, newYaw);
    StoreFloat(actor + kNewPitch, newPitch);
    Copy(out, work, 12);
    return result;
})

// The behavior "guard": a character that fights at its place looks for a better one when there is a reason: its orders changed, its place is
// no longer allowed, or it is a kind that always moves.
//   In:  r3 the actor; r4 what it is about to do {.., +36 look for a new place, +37 the kind is set, +40 what kind of place, +42 how it is
//        ordered to move, +44 the place that it goes to, or none}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "guard")
H3_REPLACE_INT(820BFA40, behavior_guard_decide, {
    constexpr uint32_t kNoPlace = 0x8272D274;                    // where the number is that means no place
    constexpr uint32_t kLooksForPlace = 36, kKindIsSet = 37, kPlaceKind = 40, kOrdered = 42, kGoesTo = 44;
    constexpr uint32_t kPlace = 1488, kWish = 176, kWishSize = 5924;
    constexpr uint32_t kSquadSize = 176;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 75872);  // the list of all places is on the stack, too
    const uint32_t actor = Actor(ctx, handle);
    if (Load8(actor + 7) != 0 || Load8(actor + 916) != 0)
        return 1;
    const uint32_t isEarly = Short(actor + 1178) <= 3 ? 1 : 0;

    // New orders? Those of kind 0 make it look for a place again
    const uint32_t ordered = Call(ctx, base, actor_get_task_stage, handle);
    if (int16_t(ordered) != Short(state + kOrdered))
    {
        Store16(state + kOrdered, ordered);
        if (int16_t(ordered) == 0)
            Store8(state + kLooksForPlace, 1);
    }
    if (Load8(state + kLooksForPlace) == 0)
    {
        // Is the place that it has still one of those where its squad may be?
        const uint32_t place = Load32(actor + kPlace);
        uint32_t looks = 1;
        if (place != Load32(kNoPlace))
            looks = True(Call(ctx, base, actor_squad_area_contains_firing_position, handle, place, isEarly)) ? 0 : 1;
        Store8(state + kLooksForPlace, looks);
    }
    const auto FollowsWay = [&] { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; };
    if (!FollowsWay())
    {
        // Some never stay: those in a certain seat, in certain vehicles, or of a certain kind
        constexpr uint32_t kSeat = 908, kVehicleAlwaysMoves = 0x10, kAlwaysMoves = 0x2000;
        const uint32_t style = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
        uint32_t properties = 0;
        if (const uint32_t vehicle = Load32(actor + kVehicle); vehicle != kNone)
            properties = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(Data(ctx, vehicle)));
        if (Load16(actor + kSeat) == 4 || (properties != 0 && (Load32(properties + 32) & kVehicleAlwaysMoves) != 0) ||
            (style != 0 && (Load32(style) & kAlwaysMoves) != 0))
        {
            Store8(state + kLooksForPlace, 1);
            if (const uint32_t place = Load32(actor + kPlace); place != Load32(kNoPlace))
                Call(ctx, base, actor_recent_value_add, handle, place, 0u);  // so that it doesn't choose the same one again
        }
    }
    if (Load8(actor + 60) == 0)
        return 1;
    if (Load8(state + kKindIsSet) == 0)
        Store16(state + kPlaceKind, Short(actor + 770) >= 2 ? 2 : 255);

    // Writes down what kind of place it wants
    const uint32_t wish = frame.Address(kWish);
    const uint32_t direction = frame.Address(16);
    Call(ctx, base, memory_fill, wish, 0u, kWishSize);
    const uint32_t kind = Load16(state + kPlaceKind);
    const int32_t orders = Short(state + kOrdered);
    Store8(wish + 21, 1);
    Store8(wish + 1980, 1);
    Store8(wish + 2008, isEarly);
    Store16(wish + 1982, kind);
    Store8(wish + 92, 1);
    Store16(wish, 4);  // for what it is wanted; the meaning is unconfirmed
    const bool isOrdered = orders == 1 || orders == 2;
    if (isOrdered && Load32(actor + 48) != kNone)
    {
        // The squad has to go in a direction: ahead (1) or back (2)
        const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(actor + 48), kSquadSize);
        if (True(Call(ctx, base, objective_task_reference_valid, squad)) &&
            True(Call(ctx, base, scenario_path_get_direction, uint32_t(Load16(squad + 96)), uint32_t(Load16(squad + 98)), direction)))
        {
            Store8(wish + 1984, 1);
            Store8(wish + 1985, 1);
            Copy(wish + 1988, direction, 12);
            Store8(wish + 1986, orders == 1 ? 1 : 0);
        }
    }
    Store8(wish + 2269, isOrdered ? 1 : 0);

    // Someone who only has to stay near an enemy: if none of its places is close enough to that one, it runs after them
    if (Load8(state + kLooksForPlace) == 0 && Load8(actor + 822) != 0)
    {
        constexpr uint32_t kHasEnemy = 1816, kEnemyPlace = 1824, kEnemy = 1892;  // in the wish
        constexpr uint32_t kMostPlaces = 512, kPlaceSize = 136;
        const uint32_t rangeAt = frame.Address(4), places = frame.Address(6112);
        Store8(wish + 86, 1);
        Call(ctx, base, place_choice_note_situation, handle, wish);
        if (Load8(wish + kHasEnemy) == 0 || Load32(wish + kEnemy) == kNone)
            return 1;
        StoreFloat(rangeAt, Real(kZero));
        Call(ctx, base, actor_get_combat_ranges, handle, 0u, 0u, rangeAt);
        const int32_t count = int16_t(Call(ctx, base, actor_find_firing_places, handle, places, kMostPlaces, wish));
        if (Load8(wish + kHasEnemy) != 0)
        {
            const double range = Real(rangeAt), square = Single(range * range);
            const Vector enemy = ReadVector(wish + kEnemyPlace);
            for (int32_t i = 0; i < count; ++i)
            {
                const Vector place = ReadVector(places + uint32_t(i) * kPlaceSize + 12);
                const double x = Single(place.x - enemy.x), y = Single(place.y - enemy.y), z = Single(place.z - enemy.z);
                if (Single(y * y + Single(x * x + Single(z * z))) < square)
                    return 1;
            }
        }
        Call(ctx, base, actor_prop_set_next_look, handle, Load32(wish + kEnemy), 1u, 1u);
        return 1;
    }

    // Chooses a place. That needs a lot of memory, of which there are two pieces for everyone
    const uint32_t bufferAt = frame.Address(8), hasNoWayAt = frame.Address(0), costAt = frame.Address(4), chosenAt = frame.Address(32);
    const uint32_t buffer = Call(ctx, base, shared_buffer_take);
    Store32(bufferAt, buffer);
    Store8(hasNoWayAt, 0);
    Store32(costAt, kNone);
    bool isNew = false, goes = true, hasNoWay = false;
    uint32_t place;
    if (Load8(state + kLooksForPlace) == 0)
        place = Load32(actor + kPlace);
    else
    {
        place = Call(ctx, base, actor_choose_position, handle, wish, chosenAt, costAt, buffer, hasNoWayAt);
        Store8(state + kLooksForPlace, 0);
        const uint32_t noPlace = Load32(kNoPlace);
        if (place != noPlace)
        {
            isNew = true;
            if (Load32(actor + kVehicle) == kNone && Load16(state + kOrdered) == 0 && Load8(actor + 822) != 0)
            {
                // Less than 2 units from where it is? Then it isn't worth going there
                const Vector there = ReadVector(chosenAt + 12), here = ReadVector(actor + 856);
                const double x = Single(there.x - here.x), y = Single(there.y - here.y), z = Single(there.z - here.z);
                if (Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) < Real(kTwo))
                {
                    place = noPlace;
                    goes = false;
                }
            }
        }
        hasNoWay = Load8(hasNoWayAt) != 0;
        if (!hasNoWay)
        {
            // Rather go on to the place to which it is on its way, if that is still good and nobody else has taken it
            const auto KeepsOld = [&] {
                const uint32_t old = Load32(state + kGoesTo);
                if (old == noPlace || !True(Call(ctx, base, actor_squad_area_contains_firing_position, handle, old, isEarly)))
                    return false;
                const uint32_t oldNow = Load32(state + kGoesTo);
                if (True(Call(ctx, base, actor_recently_used_point, handle, oldNow)))
                    return false;
                const uint32_t owner = Call(ctx, base, area_find_value, oldNow);
                return owner == kNone || owner == handle;
            };
            if (KeepsOld())
            {
                place = Load32(state + kGoesTo);
                isNew = false;
            }
            else
                Store32(state + kGoesTo, place);
        }
    }

    if (FollowsWay() && Load16(actor + 1724) == 3 && Load32(actor + 1728) == place)
    {
        // It is on its way there already. If that takes too long, it gives up
        constexpr uint32_t kTooManyTries = 32;
        Call(ctx, base, creature_find_way_and_tell, handle, 0u, 0u);
        if (Short(actor + 2012) >= int32_t(kTooManyTries) && place == Load32(state + kGoesTo))
            Store32(state + kGoesTo, Load32(kNoPlace));
    }
    else if (goes)
        Call(ctx, base, actor_set_firing_position, handle, place, isNew ? chosenAt : 0, Load32(costAt), hasNoWay ? buffer : 0, 1u);
    Call(ctx, base, shared_buffer_release, bufferAt);
    return 1;
})
