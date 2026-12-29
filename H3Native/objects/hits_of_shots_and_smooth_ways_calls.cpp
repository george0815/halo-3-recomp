// What happens when a projectile hits something, and bodies that go smoothly to the place where they should be.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820F4290, point_get_ground_material);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F52C8, object_get_timer_block_index);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F82A8, quaternion_from_vectors);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(82127D60, vector3d_project);
H3_GAME_FUNCTION(821F6CA8, direction_randomize);
H3_GAME_FUNCTION(8222BF40, breakable_surface_give_damage);
H3_GAME_FUNCTION(822F4910, smooth_step_get_length);
H3_GAME_FUNCTION(822F4AC8, push_limit_speed);
H3_GAME_FUNCTION(822F4D98, point_follow_smoothly);
H3_GAME_FUNCTION(82342588, effect_create_at_object);
H3_GAME_FUNCTION(82342748, object_reset_real_448);
H3_GAME_FUNCTION(823430B0, projectile_do_damage);
H3_GAME_FUNCTION(82344468, object_definition_find_global_material);
H3_GAME_FUNCTION(82344510, projectile_stick);
H3_GAME_FUNCTION(82344840, object_get_material_effects);
H3_GAME_FUNCTION(82344EA0, projectile_stick_to_wall);
H3_GAME_FUNCTION(823AB458, weapon_tell_projectile_hit);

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

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kThird = 0x820008D8;  // 0.33333334: 0.333
    constexpr uint32_t kNearlyStill = 0x820009B4;  // 0.09: 0.3 units a second, squared
    constexpr uint32_t kQuarterTurn = 0x82000A90;  // 1.5707964: pi / 2
    constexpr uint32_t kPerQuarterTurn = 0x82000AD0;  // 0.63661975: 2 / pi
    constexpr uint32_t kPerRandom = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kIsGround = 0x82022518;  // 0.3: a surface that is not steeper is the ground
    constexpr uint32_t kFastestEnd = 0x82022BC4;  // 3.5
    constexpr uint32_t kFarthest = 0x82024264;  // 5
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kTiny = 0x8202490C;  // 0.0001
    constexpr uint32_t kOneAndHalf = 0x82026484;  // 1.5
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kLoudEnough = 0x82033BC0;  // 0.25
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kUpwards = 0x8203AAE4;  // the direction 0, 0, 1
    constexpr uint32_t kEndPull = 0x82058A08;  // -1.5
    constexpr uint32_t kLastTarget = 0x8273D21C;  // the object that this projectile has hurt last
    constexpr uint32_t kAnyMaterial = 0x827832DC;  // the number of the material that is used if none fits
    constexpr uint32_t kFastestTurn = 0x8279D440;  // 18.85: three turns in a second

    constexpr uint32_t kForwards = 0x8203AACC;   // the direction 1, 0, 0
    constexpr uint32_t kDownwards = 0x8203AB18;  // the direction 0, 0, -1
}

// Plans the next step with which a body gets smoothly to the place where it should be, with a speed that grows and shrinks evenly: first
// steps that get longer, then steps of the same length, and at the end shorter ones.
//   In:  r3 way: what is known about it {+0 bits, .., +12 how many ticks it may still take, .., +40 how fast the goal moves in this
//          direction, +44 the new place, +56 the direction, +68 a pull, +80 how far it is, +84 how long a step gets, +88 how many steps
//          are left, +92 ticks since the beginning, +96 how many it may take, +100 the last step, +104 the steps before it}
//        r4 body: {+0 bits: 4 it is there, .., +12 its speed}
//        r7 hasGoal: (bool) the goal may have changed: look for the way again. More on the stack: the speed so far, and where the body
//          is
//        r8 pull: a force that pulls it
//        r9 goal: where it should be
//        r10 facing: the direction so far
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F50E0, smooth_way_plan_step, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kIsWide = 1, kIsPulled = 2, kHasWay = 4, kIsClose = 8, kSlowsDown = 0x40, kIsDone = 0x80 };  // bits of the way
    enum { kTicks = 12, kGoalSpeed = 40, kNewPlace = 44, kDirection = 56, kPull = 68, kDistance = 80, kLength = 84, kStepsLeft = 88,
           kTicksSince = 92, kMostTicks = 96, kLastStep = 100, kEndStep = 104 };
    constexpr int32_t kMostWait = 30;
    const uint32_t way = ctx.r3.u32, body = ctx.r4.u32, pull = ctx.r8.u32, goal = ctx.r9.u32, facing = ctx.r10.u32;
    const bool hasGoal = True(ctx.r7.u32);
    const uint32_t place = Load32(ctx.r1.u32 + 92), oldSpeed = Load32(ctx.r1.u32 + 84), speed = body + 12;
    GuestFrame frame(ctx, base, 272);
    const double zero = Real(kZero), half = Real(kHalf);
    const auto Whole = [&](double number) { return ToWhole(Single(number + half)); };
    const auto ToFloat = [](uint32_t number) { return ToReal(number); };
    const auto Positive = [&](double number) { return number > zero ? number : zero; };
    uint32_t leftover = way;
    Copy(speed, oldSpeed, 12);

    if (hasGoal)
    {
        // Where does it go next, and how far is it?
        const uint32_t isNear = frame.Address(32), distanceAt = frame.Address(40), ticksAt = frame.Address(48), direction = frame.Address(56),
                       newPlace = frame.Address(72);
        Store32(frame.Address(4), direction);
        Store32(frame.Address(12), distanceAt);
        Store32(frame.Address(20), ticksAt);
        Store32(frame.Address(28), isNear);
        const uint32_t result = Call(ctx, base, point_follow_smoothly, way, place, facing, 0u, goal, pull, 0u, newPlace);
        const uint32_t bits = Load32(way);
        const auto NoteWay = [&] {
            Copy(way + kNewPlace, newPlace, 12);
            Copy(way + kDirection, direction, 12);
            Copy(way + kPull, pull, 12);
            StoreFloat(way + kDistance, Real(distanceAt));
        };
        // It takes at least two ticks, six if a wide way is needed
        const auto TicksFor = [&](uint32_t bitsNow, double distance) {
            const uint32_t ticks = Whole(Single(ToFloat((bitsNow & kIsWide) != 0 ? 6 : 2) + distance));
            return int32_t(ticks) > kMostWait ? uint32_t(kMostWait) : ticks;
        };
        const auto StepFor = [&](uint32_t ticks, uint32_t bitsNow) {
            ctx.f1.f64 = Real(distanceAt);
            Call(ctx, base, smooth_step_get_length, ticks, Load32(way + kTicks), bitsNow & kIsWide);
            return ctx.f1.f64;
        };
        const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        if ((bits & kHasWay) == 0)
        {
            // A new way: it begins without speed
            const uint32_t bitsNow = Load8(isNear) != 0 ? bits | kIsClose : bits & ~uint32_t(kIsClose);
            Store32(way, bitsNow);
            const double goalSpeed = Single(Real(pull) * x + Single(Real(pull + 4) * y + Single(Real(pull + 8) * z)));
            leftover = Load32(direction + 8);
            NoteWay();
            StoreFloat(way + kGoalSpeed, goalSpeed);
            Store32(way + kStepsLeft, 0);
            Store32(way + kTicksSince, 0);
            Store32(way + kMostTicks, TicksFor(bitsNow, Real(ticksAt)));
            StoreFloat(way + kLength, StepFor(leftover, bitsNow));
            Copy(speed, kZeroVector, 12);
            Store32(way, Load32(way) | kHasWay);
        }
        else
        {
            const double oldX = Real(way + kDirection), oldY = Real(way + kDirection + 4), oldZ = Real(way + kDirection + 8);
            const double one = Real(kOne), minusOne = Real(kMinusOne);
            const double cosine = Single(oldX * x + Single(oldY * y + Single(oldZ * z)));
            ctx.f1.f64 = cosine > minusOne ? (cosine < one ? cosine : one) : minusOne;
            Call(ctx, base, arc_cosine_clamped);
            const double turned = ctx.f1.f64, seconds = Real(TlsSlot(ctx, kGameTime) + 8), distance = Real(distanceAt);
            if (Load8(isNear) != 0)
                Store32(way, Load32(way) | kIsClose);
            if (distance < Real(kFarthest) && Single(turned / seconds) < Real(kFastestTurn))
            {
                // The goal has moved a bit: turn the speed, too
                const double along = Positive(Single(Real(speed) * oldX + Single(Real(speed + 8) * oldZ + Single(Real(speed + 4) * oldY))));
                const double old[3] = { oldX, oldY, oldZ }, now[3] = { x, y, z };
                for (uint32_t i = 0; i < 3; ++i)
                {
                    StoreFloat(speed + i * 4, Single(old[i] * -along + Real(speed + i * 4)));
                    StoreFloat(speed + i * 4, Single(now[i] * along + Real(speed + i * 4)));
                }
                NoteWay();
                const uint32_t bitsNow = Load32(way);
                leftover = way + kPull;
                if ((bitsNow & kSlowsDown) == 0)
                {
                    // It is farther than before: longer steps, and more time
                    const uint32_t ticks = TicksFor(bitsNow, distance);
                    const double length = StepFor(ticks, bitsNow), before = Real(way + kLength);
                    StoreFloat(way + kLength, before > length ? before : length);
                    const uint32_t most = Load32(way + kMostTicks);
                    Store32(way + kMostTicks, int32_t(most) <= int32_t(ticks) ? ticks : most);
                    leftover = ticks;
                }
            }
            else
            {
                // Quite another direction: give this way up
                Store32(way, Load32(way) & ~uint32_t(kHasWay));
                leftover = result;
            }
        }
    }

    if (const uint32_t bits = Load32(way); (bits & kHasWay) != 0)
    {
        const double length = Real(way + kLength), three = Real(kThree), two = Real(kTwo), third = Real(kThird);
        const double seconds = Real(TlsSlot(ctx, kGameTime) + 8);
        const double x = Real(way + kDirection), y = Real(way + kDirection + 4), z = Real(way + kDirection + 8);
        // How far it would go in this tick, and which part of that is in the right direction
        const uint32_t step = frame.Address(72);
        const double stepX = Single(Real(speed) * seconds), stepY = Single(Real(speed + 4) * seconds), stepZ = Single(Real(speed + 8) * seconds);
        StoreFloat(step, stepX);
        StoreFloat(step + 4, stepY);
        StoreFloat(step + 8, stepZ);
        const double along = Single(x * stepX + Single(z * stepZ + Single(y * stepY)));
        // How far it goes until it stands still, from the full speed, from this one, and when it gets a third faster before
        const double stopsFromFull = Positive(Single(Single(length * two) * zero + Single(Single(length * three) * half)));
        const double stopsFromThis = Positive(Single(Single(along * two + Single(along * three)) * half));
        const double faster = Single(length * third), fasterNow = Single(along + faster);
        const double stopsFromFaster = Positive(Single(Single(fasterNow * three + Single(fasterNow + along)) * half));
        // The pull helps or hinders
        const double pullX = Single(Real(way + kPull) * seconds), pullY = Single(Real(way + kPull + 4) * seconds),
                     pullZ = Single(Real(way + kPull + 8) * seconds);
        const double against = -Single(pullX * x + Single(z * pullZ + Single(y * pullY)));
        const double room = against > zero || (bits & (kIsWide | kIsPulled)) != 0 ? Single(against * Real(kOneAndHalf)) : zero;

        double newX = stepX, newY = stepY, newZ = stepZ;
        const double distance = Real(way + kDistance);
        const uint32_t ticks = Load32(way + kTicksSince);
        if (length < Real(kThousandth))
        {
            Store32(way + kStepsLeft, 0);
            Store32(way, bits | kSlowsDown | kIsDone);
        }
        else if ((bits & kSlowsDown) == 0 && distance > Single(stopsFromThis + room) && ToFloat(Load32(way + kMostTicks) - ticks) > three)
        {
            if (ToFloat(ticks) < three && distance > Single(stopsFromFaster + room))
            {
                // Get faster in the first three ticks
                const double missing = Single(length - along), more = missing > faster ? faster : missing;
                const double middle = Single(Single(Single(more + along) + length) * half);
                ctx.f1.f64 = Single(Single(distance - Single(middle * Single(three - ToFloat(ticks)) + stopsFromFull)) / length);
                Call(ctx, base, game_floor);
                const uint32_t ticksNow = Load32(way + kTicksSince), steps = Whole(Single(ctx.f1.f64));
                Store32(way + kStepsLeft, ToWhole(Single(Single(ToFloat(steps) + Single(three - ToFloat(ticksNow))) + two)));
                newX = Single(x * more + stepX);
                newY = Single(y * more + stepY);
                newZ = Single(z * more + stepZ);
            }
            else
            {
                // Go on as fast as now
                ctx.f1.f64 = Single(Single(distance - stopsFromFull) / length);
                Call(ctx, base, game_floor);
                Store32(way + kStepsLeft, ToWhole(Single(ToFloat(Whole(Single(ctx.f1.f64))) + two)));
            }
        }
        else
        {
            // The end: shorter steps, all by the same amount, down to a last one
            const uint32_t direction = frame.Address(56);
            Copy(direction, step, 12);
            Call(ctx, base, vector3d_normalize, direction);
            leftover = direction;
            const double stepLength = ctx.f1.f64;
            if ((bits & kSlowsDown) == 0)
            {
                const double goalSpeed = Single(Real(way + kGoalSpeed) * Real(kOneAndHalf)), fastest = Real(kFastestEnd);
                const double endSpeed = goalSpeed > zero ? (goalSpeed < fastest ? goalSpeed : fastest) : zero;
                const double byPull = Single(against * Real(kEndPull));
                double last = byPull < zero ? zero : byPull;
                Store32(way, bits | kSlowsDown);
                const double bySpeed = Single(seconds * endSpeed);
                if (!(bySpeed > last))
                    last = bySpeed;
                StoreFloat(way + kLastStep, last);
                const double shorter = Single(Single(stepLength - last) * third);
                StoreFloat(way + kEndStep, shorter);
                if (!(shorter > Real(kTiny)))
                    Store32(way, bits | kSlowsDown | kIsDone);
            }
            const uint32_t bitsNow = Load32(way);
            const double last = Real(way + kLastStep), shorter = Real(way + kEndStep);
            double back = 0;
            bool isShorter = false;
            if ((bitsNow & kIsDone) == 0)
            {
                if (stepLength < last || Single(stepLength - shorter) < last)
                {
                    Store32(way + kStepsLeft, 0);
                    Store32(way, bitsNow | kIsDone);
                    isShorter = !(stepLength < last);
                    if (isShorter)
                        back = -Single(stepLength - last);
                }
                else
                {
                    ctx.f1.f64 = Single(Single(stepLength / shorter) - half);
                    Call(ctx, base, game_floor);
                    Store32(way + kStepsLeft, Whole(Single(ctx.f1.f64)));
                    isShorter = true;
                    back = -shorter;
                }
            }
            else
                Store32(way + kStepsLeft, 0);
            // (Also when it is shorter by 0: a step of -0 becomes 0 by that)
            if (isShorter)
            {
                newX = Single(Real(direction) * back + stepX);
                newY = Single(Real(direction + 4) * back + stepY);
                newZ = Single(Real(direction + 8) * back + stepZ);
            }
        }
        const double ticksPerSecond = ToFloat(SignedShort(TlsSlot(ctx, kGameTime) + 4));
        StoreFloat(speed, Single(ticksPerSecond * newX));
        StoreFloat(speed + 4, Single(newY * ticksPerSecond));
        StoreFloat(speed + 8, Single(newZ * ticksPerSecond));
    }

    // Count the time. Is it there, or did it take too long?
    const uint32_t ticks = Load32(way + kTicksSince) + 1, timeLeft = Load32(way + kTicks);
    Store32(way + kTicksSince, ticks);
    if (int32_t(timeLeft) > 0)
        Store32(way + kTicks, timeLeft == 1 ? kNone : timeLeft - 1);
    const uint32_t bits = Load32(way);
    const bool isThere = Real(way + kDistance) > Real(kFarthest) || (bits & kHasWay) == 0 || (bits & kIsDone) != 0
        || int32_t(Load32(way + kStepsLeft)) <= 0 || int32_t(ticks) >= int32_t(Load32(way + kMostTicks) + 6);
    const uint32_t bodyBits = Load32(body);
    Store32(body, isThere ? bodyBits | 4 : bodyBits & ~4u);
    return isThere ? Call(ctx, base, push_limit_speed, way, speed) : leftover;
})

// A projectile has hit something. What it does then depends on the material, the angle and the speed: it goes off, vanishes, flies
// through, sticks or bounces off. This also gives the damage and shows the effects.
//   In:  r3 the projectile
//        r4 hit: {+0 what: 1 and 3 glass, 2 water, 4 an object, .., +8 the place, .., +24 the room, .., +32 (2 bytes) the material, ..,
//          +36 how the surface is turned, .., +60 the object, +64 .., +66 (2 bytes) which part of it, ..}
//        r5 placeOut: gets where the projectile is now
//        r6 velocity: its speed at this moment; is changed
//        r7 flight: its speed on average; is changed when it bounces
//        r9 bounces: how many times it has bounced in this tick, and this one
//        r10 goesOff: gets a byte 1 if it is too slow now and goes off
//   Out: r3 = 1 if it has bounced off
H3_REPLACE_INT(82340E38, projectile_hit, {
    ppc::FlushModeOff flushModeOff(ctx);
    // What a projectile does when it hits something
    enum { kGoesOff = 0, kVanishes = 1, kFliesThrough = 2, kSticks = 3, kBounces = 4, kBouncesAsDud = 5, kFizzles = 6 };
    enum { kGlass = 1, kWater = 2, kGlassToo = 3, kObject = 4 };                                       // what it hits
    enum { kOnlyUnits = 1, kNeverUnits = 2, kNeverLonePlayers = 4 };                                    // rules of a material
    enum { kScalesByDistance = 4, kIsInstant = 5, kHurtsInside = 17, kQuietBounce = 18, kThroughBodies = 19 };  // bits of its tag
    enum { kTimeRuns = 4, kIsStill = 0x10, kHasGoneOff = 0x200, kTimeRunsToo = 0x800, kHitNoted = 0x2000, kHitCarrier = 0x4000,
           kNoMaterial = 0x200000 };                                                                    // bits of its state
    constexpr uint32_t kBits = 352, kFate = 356, kWho = 20, kAnotherConsole = 4, kUnits = 3, kUnitsAndGiants = 0x1003;
    constexpr uint32_t kTimerStarts = 252, kLongestTime = 272, kSlowest = 276, kBegunEffect = 308, kImpactEffect = 476, kObjectImpactEffect = 492,
                       kImpactDamage = 508, kLooksAtWall = 636;                                         // in its tag
    const uint32_t projectile = ctx.r3.u32, hit = ctx.r4.u32, placeOut = ctx.r5.u32, velocity = ctx.r6.u32, flight = ctx.r7.u32,
                   bounces = ctx.r9.u32, goesOff = ctx.r10.u32;
    GuestFrame frame(ctx, base, 896);
    const double one = Real(kOne), zero = Real(kZero);
    const uint32_t data = Data(ctx, projectile), definition = TagData(Load32(data)), state = data + kBits;
    const uint32_t place = hit + 8, normal = hit + 36, room = hit + 24;
    const auto Kind = [&] { return Load32(hit); };
    const auto HitObject = [&] { return Load32(hit + 60); };
    const auto Setting = [&](uint32_t bit) { return ((Load32(definition + 248) >> bit) & 1) != 0; };
    const auto Mark = [&](uint32_t bits) { Store32(state, Load32(state) | bits); };
    const auto TypeBit = [&](uint32_t object) { return ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))); };
    const auto Range = [&](double number) { return number > zero ? (number < one ? number : one) : zero; };
    const auto Random = [&] {
        const uint32_t seed = Load32(TlsSlot(ctx, tls::kRandomState)) * 0x19660D + 0x3C6EF35F;
        Store32(TlsSlot(ctx, tls::kRandomState), seed);
        return Single(Single(double(seed >> 16)) * Real(kPerRandom));
    };
    // It goes off (1) or vanishes (2) at the end of this tick
    const auto Become = [&](int32_t fate) {
        const uint32_t its = Data(ctx, projectile) + kFate;
        if (Byte(its) < fate)
            Store8(its, uint32_t(fate));
    };
    // What carries an object at last: the vehicle, for the driver's weapon
    const auto Outermost = [&](uint32_t object) {
        for (uint32_t carrier = object; carrier != kNone; carrier = Load32(Data(ctx, carrier) + 16))
            object = carrier;
        return object;
    };

    const uint32_t way = frame.Address(24), found = frame.Address(432);
    Copy(way, velocity, 12);
    Call(ctx, base, vector3d_normalize, way);
    const double speed = ctx.f1.f64;
    const uint32_t isOfMapVariant = Call(ctx, base, object_is_map_variant_placed, projectile);
    for (uint32_t i = 0; i < 7; ++i)
        Store32(found + i * 4, kNone);
    if (speed == zero)
        Copy(way, kUpwards, 12);
    uint32_t material = Load16(Call(ctx, base, point_get_ground_material, frame.Address(40), uint32_t(Load16(hit + 32)), place));

    // How much damage it does: some do less the farther they have flown
    double strength = Real(data + 472);
    if (Setting(kScalesByDistance))
    {
        const double x = Single(Real(place) - Real(data + 84)), y = Single(Real(place + 4) - Real(data + 88)),
                     z = Single(Real(place + 8) - Real(data + 92));
        const double flown = Single(Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) + Real(data + 436));
        strength = Range(Single(strength * Single(one - Single(flown / Real(data + 448)))));
    }
    // One that is there at once remembers the first character that it hits, for the display of the one who has fired
    const uint32_t who = Signed8(Load8(TlsSlot(ctx, kGame) + kWho));
    if (who - 4 <= 1 && bounces == 1 && Kind() == kObject && Setting(kIsInstant) && (Load32(state) & kHitNoted) == 0 && HitObject() != kNone)
    {
        const uint32_t object = HitObject(), its = Data(ctx, object), carrier = Load32(its + 16);
        const auto Note = [&](uint32_t target, uint32_t part) {
            Store32(data + 392, target);
            Store32(data + 396, part);
            Copy(data + 400, place, 12);
            Mark(kHitNoted);
        };
        if (Load32(its + 208) == kNone)
        {
            if (carrier != kNone && Load8(ObjectEntry(ctx, carrier) + 3) == 0 && Load32(Data(ctx, carrier) + 208) != kNone)
                Note(carrier, Signed8(Load8(its + 20)));
        }
        else
            Note(object, SignedShort(hit + 66));
    }

    // The damage: {+0 the tag, +4 bits, +8 whose it is, .., +36 and +48 the place, +60 the direction, .., +84 how strong, .., +124 how much of it a
    // shield took, +128 (2 bytes) the material, +130 .., .., +136 (byte) ..}
    const auto MakeDamage = [&](uint32_t damage) {
        Store16(damage + 128, kNone);
        Call(ctx, base, object_placement_data_initialize, damage, Load32(definition + kImpactDamage));
        StoreFloat(damage + 84, strength);
        Store32(damage + 4, Load32(damage + 4) | 8);
        Store8(damage + 136, uint32_t(Load8(definition + 424)) << 2);
        Store16(damage + 130, Load16(data + 500));
        Copy(damage + 36, place, 12);
        Copy(damage + 48, place, 12);
        Copy(damage + 60, velocity, 12);
        Call(ctx, base, vector3d_normalize, damage + 60);
    };
    const auto IsOfAnotherConsole = [&] { return (uint32_t(Load8(Data(ctx, projectile) + 214)) & 2) != 0; };
    double shieldPart = zero;
    if (Kind() == kObject)
    {
        if (Load32(definition + kImpactDamage) != kNone)
        {
            const uint32_t object = HitObject();
            if (Load8(TlsSlot(ctx, kGame) + kWho) == kAnotherConsole || IsOfAnotherConsole())
            {
                // Another console works out the damage. Here, find only whether a shield is hit, which has a material of its own
                if (object != kNone)
                {
                    if (const uint32_t its = Data(ctx, object); (Load32(its + 276) & 4) == 0 && Load32(data + 196) != object)
                    {
                        const double shield = Real(its + 252);
                        uint32_t now = material;
                        if (shield > zero)
                        {
                            if (const uint32_t tag = Load32(TagData(Load32(its)) + 64); tag != kNone)
                            {
                                if (const uint32_t model = TagData(tag); int32_t(Load32(model + 136)) > 0)
                                {
                                    now = Load16(Load32(model + 140) + 220);
                                    shieldPart = shield;
                                }
                            }
                        }
                        material = Load16(Call(ctx, base, object_get_timer_block_index, frame.Address(40), object, now));
                    }
                }
            }
            else if (const uint32_t target = Outermost(object); target != Load32(kLastTarget))
            {
                // Hurt it, but the same one only once
                const uint32_t damage = frame.Address(272);
                MakeDamage(damage);
                Copy(damage + 8, Data(ctx, projectile) + 192, 12);
                Call(ctx, base, object_cause_damage, damage, HitObject(), uint32_t(Load16(hit + 66)), uint32_t(Load16(hit + 64)),
                    uint32_t(Load16(hit + 90)), normal);
                const int32_t its = Short(damage + 128);
                const uint32_t globals = Load32(kGameGlobalsTag);
                if (its >= 0 && its < int32_t(Load32(globals + 380)) && uint32_t(its) * 368 + Load32(globals + 384) != 0)
                    material = Load16(damage + 128);
                shieldPart = Real(damage + 124);
                Store32(kLastTarget, target);
            }
        }
        if (Kind() == kObject && Setting(kHurtsInside))
        {
            ctx.f1.f64 = one;
            Call(ctx, base, projectile_do_damage, projectile, place, 0u, 0u, data + 96, HitObject(), room);
        }
    }
    Store16(data + 358, material);
    const uint32_t bitsBefore = Load32(state);
    Store32(state, Signed16(material) == kNone ? bitsBefore | kNoMaterial : bitsBefore & ~uint32_t(kNoMaterial));
    Copy(data + 360, normal, 12);

    // What does its tag say about this material? {.., +2 (2 bytes) what usually happens, .., +12 what may happen instead, +14 (2 bytes) rules for
    // that, +16 how likely, +20 .. +24 at which angles, +28 .. +32 at which speeds, +36 (2 bytes) what makes effects stronger, +40 and +44 how
    // much the angle and the speed differ at random, +48 how much slower it gets inside, .., +56 along the surface, +60 away from it}
    const uint32_t response = Call(ctx, base, object_definition_find_global_material, definition, material);
    const double againstZ = Single(Real(normal + 8) * Real(velocity + 8));
    double against = -Single(Real(normal) * Real(velocity) + Single(Real(normal + 4) * Real(velocity + 4) + againstZ));
    if (const double noise = Real(response + 44); noise > zero)
        against = -Single(Random() * noise - against);
    Call(ctx, base, vector3d_angle_between_any, way, normal);
    double angle = Single(ctx.f1.f64 - Real(kQuarterTurn));
    if (const double noise = Real(response + 40); noise > zero)
        angle = Single(Single(Random() * Single(noise - -noise) + -noise) + angle);
    const double chance = Real(response + 16);
    bool isSpecial = chance > zero;
    if (const double most = Real(response + 24); most != zero)
        isSpecial = isSpecial && !(angle < Real(response + 20)) && !(angle > most);
    if (const double most = Real(response + 32); most != zero)
        isSpecial = isSpecial && !(speed < Real(response + 28)) && !(speed > most);
    const uint32_t rules = Load16(response + 14);
    if ((rules & kNeverUnits) != 0)
        isSpecial = isSpecial && (Kind() != kObject || (TypeBit(Outermost(HitObject())) & kUnits) == 0);
    if ((rules & kOnlyUnits) != 0)
        isSpecial = isSpecial && Kind() == kObject && (TypeBit(Outermost(HitObject())) & kUnits) != 0;
    if ((rules & kNeverLonePlayers) != 0)
    {
        // It never happens to somebody who plays the campaign alone
        const uint32_t game = TlsSlot(ctx, kGame), object = HitObject();
        if (Load32(game + 16) == 1 && Kind() == kObject && Short(game + 332) <= 1 && object != kNone)
        {
            const uint32_t target = (TypeBit(object) & kUnitsAndGiants) == 0 ? Outermost(object) : object;
            if ((TypeBit(target) & kUnitsAndGiants) != 0 && Load32(Data(ctx, target) + 380) != kNone)
                isSpecial = false;
        }
    }
    if (chance < one)
        isSpecial = isSpecial && Random() < Real(response + 16);
    uint32_t does = Signed16(Load16(response + (isSpecial ? 12 : 2)));

    // Exceptions: in multiplayer some fly through every character, also when they hit what it carries. Only objects can be flown through, and
    // nothing can stick to things that players have placed in a map
    if (Kind() == kObject && Load32(TlsSlot(ctx, kGame) + 16) == 2 && Setting(kThroughBodies))
    {
        const uint32_t object = HitObject(), carrier = Load32(Data(ctx, object) + 16);
        if ((carrier != kNone && (TypeBit(carrier) & 1) != 0) || (TypeBit(object) & 1) != 0)
            does = kFliesThrough;
    }
    if (does == kFliesThrough && Kind() != kObject)
        does = kGoesOff;
    if (True(isOfMapVariant) && does == kSticks && Kind() == kObject)
        does = kBounces;
    bool endsHere = true;
    if (does <= kFizzles)
    {
        if (does == kGoesOff)
            Mark(kHasGoneOff);
        endsHere = does == kGoesOff || does == kVanishes || does == kSticks;
        // Which effects and sounds belong to that: 15 to 20 in the lists of materials
        Call(ctx, base, object_get_material_effects, projectile, place, definition, 15 + std::min(does, 5u), material, 1u, found);
    }

    // Glass breaks
    if (Load8(TlsSlot(ctx, kGame) + kWho) != kAnotherConsole && !IsOfAnotherConsole() && (Kind() == kGlass || Kind() == kGlassToo)
        && (uint32_t(Load8(hit + 88)) & 8) != 0)
    {
        const uint32_t damage = frame.Address(64);
        MakeDamage(damage);
        const uint32_t itsMaterial = Load16(hit + 32);
        Store16(damage + 128, itsMaterial);
        Store32(damage + 132, Call(ctx, base, object_definition_find_global_material, definition, itsMaterial));
        Store32(damage + 32, Load32(room));
        Call(ctx, base, breakable_surface_give_damage, Load32(hit + 72), Load32(hit + 56), uint32_t(Load8(hit + 92)),
            uint32_t(Load8(hit + 89)), damage, Load32(hit + 80));
    }
    Copy(placeOut, place, 12);

    // Now change its speed
    if (does == kFliesThrough)
    {
        if (Kind() == kWater)
        {
            // Into the water or out of it; go on a little behind the surface
            Store32(data + 4, Load32(data + 4) ^ 8);
            Call(ctx, base, object_reset_real_448, projectile);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(placeOut + i, -Single(Real(normal + i) * Real(kThousandth) - Real(placeOut + i)));
        }
        else if (Kind() == kObject)
        {
            const double keeps = Single(one - Real(response + 48));
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(velocity + i, Single(keeps * Real(velocity + i)));
            Store32(data + 376, HitObject());
        }
        else if (Real(definition + kLongestTime) == zero)
            does = kGoesOff;
        else
        {
            Mark(kTimeRuns | kTimeRunsToo | kIsStill);
            does = kSticks;
        }
    }
    if (does == kBouncesAsDud)
        StoreFloat(data + 472, zero);
    if (does == kBounces || does == kBouncesAsDud)
    {
        // The part along the surface stays, the other one turns round; both get smaller
        const uint32_t away = frame.Address(48), along = frame.Address(8);
        Call(ctx, base, vector3d_project, flight, normal, away, along);
        const double keepsAlong = Single(one - Real(response + 56)), keepsAway = Single(one - Real(response + 60));
        for (uint32_t i = 0; i < 12; i += 4)
        {
            const double after = Single(keepsAlong * Real(along + i) - Single(keepsAway * Real(away + i))), before = Real(flight + i);
            StoreFloat(flight + i, after);
            StoreFloat(velocity + i, Single(Single(after - before) + Real(velocity + i)));
        }
        Store8(data + 357, uint32_t(Load8(data + 357)) + 1);
        StoreFloat(data + 440, zero);
        Store32(data + 372, kNone);
    }
    else if (does != kFliesThrough && does != kGoesOff)
        Copy(velocity, kZeroVector, 12);
    // Bounces are never quite the same
    if (const double noise = Real(response + 40); noise > zero)
    {
        ctx.f1.f64 = zero;
        ctx.f2.f64 = noise;
        Call(ctx, base, direction_randomize, TlsSlot(ctx, tls::kRandomState), 0u, 0u, 0u, velocity, 0u, 0u, velocity);
    }
    if (Real(response + 44) != zero)
    {
        Call(ctx, base, vector3d_normalize, velocity);
        if (const double length = ctx.f1.f64; length != zero)
        {
            const double noise = Real(response + 44);
            const double lengthNow = Single(Single(Random() * Single(noise - -noise) + -noise) + length);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(velocity + i, Single(lengthNow * Real(velocity + i)));
        }
    }

    // Is it too slow now?
    const double x = Real(velocity), y = Real(velocity + 4), z = Real(velocity + 8);
    const double squared = Single(z * z + Single(x * x + Single(y * y))), slowest = Real(definition + kSlowest);
    if (does != kSticks && squared < Single(slowest * slowest))
    {
        Become(1);
        Store8(goesOff, 1);
    }
    if (squared < Real(kNearlyStill) && (Real(normal + 8) > Real(kIsGround) || Load8(data + 357) == 3))
    {
        // It lies on the ground, or it has bounced often enough: from now on it stays there
        const uint32_t its = Data(ctx, projectile), carrier = (Load32(its + 172) & 6) != 0 ? Load32(its + 164) : kNone;
        Mark(kIsStill);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(velocity + i, zero);
        if (const uint32_t object = HitObject(); object == kNone || object == projectile)
            Call(ctx, base, object_set_fixed_in_physics, projectile, 1u);
        else
        {
            if (Load32(definition + kLooksAtWall) != 0)
                Call(ctx, base, projectile_stick_to_wall, projectile, place, normal, 0u, 0u, object);
            Call(ctx, base, projectile_stick, projectile, HitObject(), uint32_t(Load16(hit + 66)), place, room);
            if (Load32(definition + kLooksAtWall) == 0 && carrier != kNone && HitObject() == carrier)
                Mark(kHitCarrier);
        }
        // Without a time it goes off at once; else the time may begin now
        const uint32_t starts = SignedShort(definition + kTimerStarts);
        if (Real(definition + kLongestTime) == zero)
            Become(1);
        else
        {
            switch (starts)
            {
            case 1:
                Mark(kTimeRuns);
                break;
            case 2:
                Mark(kIsStill);
                break;
            case 3:
                Mark(kTimeRunsToo);
                break;
            }
        }
    }

    // The effects. What makes them stronger: the damage, or how directly it has hit
    const uint32_t scale = SignedShort(response + 36);
    const double effectStrength = Range(scale == 0 ? strength : scale == 1 ? Range(Single(angle * Real(kPerQuarterTurn))) : one);
    shieldPart = Range(shieldPart);
    const uint32_t direction = frame.Address(8), effect = frame.Address(64), places = frame.Address(464);
    Store32(effect, 0);
    Copy(direction, way, 12);
    const uint32_t isOfMapVariantNow = Call(ctx, base, object_is_map_variant_placed, projectile), stateNow = Load32(state);
    const bool stays = (stateNow & 0x20) == 0 && ((stateNow & kIsStill) != 0 || does == kSticks);
    const uint32_t wayWords[3] = { Load32(way), Load32(way + 4), Load32(way + 8) };
    Copy(way, normal, 12);
    Call(ctx, base, vector3d_normalize_with_fallback, direction, kDownwards);
    Call(ctx, base, vector3d_normalize, way);
    Call(ctx, base, impact_make_effect_places, place, direction, way, places);
    Call(ctx, base, effect_new_data_initialize, effect);
    StoreFloat(effect + 76, effectStrength);
    StoreFloat(effect + 80, shieldPart);
    Store32(effect + 104, hit);
    Store32(effect + 44, 7);
    Store8(effect + 24, uint32_t(Load8(definition + 424)) << 2);
    Store32(effect + 40, places);
    const auto Show = [&](uint32_t tag, uint32_t isOwn) {
        Call(ctx, base, effect_create_at_object, projectile, tag, HitObject(), SignedShort(hit + 66), effect, isOwn);
    };
    // The console that runs the game will tell how it ends for something that players have placed; else show it now
    const bool endsLater = Load8(TlsSlot(ctx, kGame) + kWho) == kAnotherConsole && !IsOfAnotherConsole() && True(isOfMapVariantNow)
        && (does == kGoesOff || does == kSticks);
    if (!endsLater && against > Real(kLoudEnough))
    {
        bool hasShown = stays;
        for (uint32_t i = 3; i < 6; ++i)
        {
            if (const uint32_t tag = Load32(found + i * 4); tag != kNone)
            {
                Show(tag, 0);
                hasShown = true;
            }
        }
        // The projectile's own effect; it may have another one for objects
        if (Signed16(material) != SignedShort(kAnyMaterial) && (endsHere || !Setting(kQuietBounce)))
        {
            uint32_t own = HitObject() != kNone ? Load32(definition + kObjectImpactEffect) : kNone;
            if (own == kNone)
                own = Load32(definition + kImpactEffect);
            if (own != kNone)
            {
                Show(own, 1);
                hasShown = true;
            }
        }
        // The sounds: where they come from {the place, +12 how they are turned (a quaternion), +28 the speed, +40 the room}
        const uint32_t sound = frame.Address(224);
        for (uint32_t i = 0; i < 3; ++i)
        {
            const uint32_t tag = Load32(found + i * 4);
            if (tag == kNone)
                continue;
            for (uint32_t k = 0; k < 3; ++k)
                Store32(way + k * 4, wayWords[k]);
            Copy(sound, place, 12);
            Call(ctx, base, vector3d_normalize_with_fallback, way, kForwards);
            Call(ctx, base, quaternion_from_vectors, sound + 12, kForwards, way);
            Store32(sound + 40, Load32(room));
            Copy(sound + 28, kZeroVector, 12);
            ctx.f1.f64 = one;
            Call(ctx, base, sound_start_at_place, tag, sound);
            hasShown = true;
        }
        if (hasShown && Load8(TlsSlot(ctx, kGame) + kWho) != kAnotherConsole && Load32(data + 208) != kNone && (does == kGoesOff || does == kSticks))
        {
            // Tell the other consoles
            ctx.f1.f64 = effectStrength;
            ctx.f2.f64 = shieldPart;
            Call(ctx, base, weapon_tell_projectile_hit, stays ? 1u : 0u, projectile, 0u, 0u, direction, hit, does == kGoesOff ? 1u : 0u);
        }
    }
    if (const uint32_t begun = Load32(definition + kBegunEffect); !endsLater && begun != kNone)
    {
        if (const uint32_t bits = Load32(state); (bits & 0x20) == 0 && ((bits & kIsStill) != 0 || does == kSticks))
            Show(begun, 1);
    }

    // The end of it
    switch (does)
    {
    case kGoesOff:
        Become(1);
        return 0;
    case kVanishes:
        Become(2);
        return 0;
    case kSticks:
        if (Kind() == kObject && Load32(data + 16) == HitObject())
            return 0;
        if (Load32(definition + kLooksAtWall) != 0)
            Call(ctx, base, projectile_stick_to_wall, projectile, place, normal, 0u, 0u, HitObject());
        Call(ctx, base, projectile_stick, projectile, Kind() == kObject ? HitObject() : kNone, uint32_t(Load16(hit + 66)), placeOut, room);
        return 0;
    case kBounces:
    case kBouncesAsDud:
        return 1;
    case kFizzles:
        Become(2);
        return 1;
    default:
        return 0;
    }
})
