// Leads the way of an AI character around things that stand about now: other characters, vehicles, crates and dangers.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C9240, actor_point_list_append);
H3_GAME_FUNCTION(820C92D8, way_find_obstacle);
H3_GAME_FUNCTION(820D0228, effects_collect_dangerous_places);
H3_GAME_FUNCTION(820D0528, actor_test_way_for_objects);
H3_GAME_FUNCTION(820D0840, points_group_by_distance);
H3_GAME_FUNCTION(8250B200, ai_direction_from_flags);
H3_GAME_FUNCTION(82577480, path_find_next_place);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace ppc = h3::native::cseries::ppc;
    namespace ground_flags = h3::native::ground_flags;
    namespace obstacles = h3::native::obstacles;
    namespace way_links = h3::native::way_links;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;

    constexpr uint32_t kStepSize = 28, kPlace = 12, kFrame = 24;  // a step of the way
    // a circle to stay out of {bits (obstacles::), +2 group, +4 object, +8 x, +12 y, +16 radius}
    constexpr uint32_t kCircleSize = 20, kFirstCircle = 12;

    // Copies three coordinates in another order, so that "up" is the last of them; `order` is a row {(short), (short), (short)} of a table
    void Reorder(uint32_t to, uint32_t from, uint32_t order)
    {
        uint32_t values[3];
        for (uint32_t i = 0; i < 3; ++i)
            values[i] = Load32(from + uint32_t(int32_t(Short(order + i * 2))) * 4);
        for (uint32_t i = 0; i < 3; ++i)
            Store32(to + i * 4, values[i]);
    }

    int32_t CircleCount(uint32_t circles) { return Short(circles + 2); }
    uint32_t CircleAt(uint32_t circles, int32_t index) { return circles + kFirstCircle + uint32_t(index) * kCircleSize; }
}

// Goes along a way and lays it around everything that is in the way at the moment. Each step can become several; there are four at most in the end.
//   In:  r3 the character, or -1; r4 the search {the character's width, +4 and +8 an object at the start and at the goal, +12 the start {place, +12
//        what it moves with, +16 on which ground}, +32 the goal, +44 which object is there, +52 how large that is, +69 (byte), +71 +72 (bool) that
//        object counts, +76 notes for looking at later, or 0, +0x280BC how it moves {the kinds of links that it uses, +4 at which heights, ..}};
//        r5 (short) how many steps; r6 the steps, 28 bytes each {(short) how it goes on, 0xFFFF: it walks, 6: a jump, +2 (short) bits, +4 the
//        piece of ground, +8 what for a jump, +12 where, +24 (short) what that moves with}; r7 (bool) it must get through: it may also climb over
//        things and destroy them; r8 how many steps come out (short); r9 where to put them; r10 (bool) the way comes to its end, set to 0 if it
//        doesn't any more; on the stack: 9th where to put the first thing that it has to do something about, or 0, 10th what to do (see
//        obstacles in types/way_links.h), 11th where to put 1 if something stands where the goal is, or 0
//   Out: r3 (bool) there is such a way
// (name unconfirmed)
H3_REPLACE_INT(820CF148, path_avoid_obstacles, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kActorSize = 2700, kUpward = 0x8203AAE4;    // {0, 0, 1}
    constexpr uint32_t kFlatFirst = 0x8203AB30, kFlatBack = 0x8203AB54, kOrderSize = 6;  // tables for Reorder: there and back
    constexpr uint32_t kFifth = 0x8203385C, kQuarter = 0x82033BC0, kFour = 0x8202A1A4, kTwenty = 0x82032900;
    constexpr uint32_t kLinkKinds = 0x280BC, kNotesFull = 0x28808, kNotesCount = 0x2880A;
    constexpr uint32_t kNotedCircles = 0x2880C, kNotedCirclesSize = 5132, kNotedSearches = 0x2D83C, kNotedSearchSize = 3764;
    constexpr uint32_t kJump = 6, kBlockedGroup = 3762, kFoundSize = 56;
    constexpr int32_t kMostSteps = 4, kMostFound = 64;
    const uint32_t actor = ctx.r3.u32, search = ctx.r4.u32, steps = ctx.r6.u32, countAt = ctx.r8.u32, out = ctx.r9.u32, isWholeAt = ctx.r10.u32;
    const uint32_t obstacleAt = Load32(ctx.r1.u32 + 84), obstacleBitsAt = Load32(ctx.r1.u32 + 92), isEndBlockedAt = Load32(ctx.r1.u32 + 100);
    const int32_t stepCount = int16_t(ctx.r5.u32);
    const bool mustGetThrough = uint8_t(ctx.r7.u32) != 0, wasWhole = Load8(isWholeAt) != 0;
    GuestFrame frame(ctx, base, 17072);
    const uint32_t flatNow = frame.Address(64), flatTarget = frame.Address(104), toward = frame.Address(120), up = frame.Address(136);
    const uint32_t now = frame.Address(160), local = frame.Address(176), otherLocal = frame.Address(192), flatFound = frame.Address(208);
    const uint32_t direction = frame.Address(224), worldFrom = frame.Address(256), circleMiddle = frame.Address(272), facing = frame.Address(288);
    const uint32_t from = frame.Address(304), goalLocal = frame.Address(320), worldTo = frame.Address(336);
    const uint32_t dangers = frame.Address(352);    // {(short) how many, +4 each: 20 bytes {.., +4 where, +16 radius}}
    const uint32_t usable = frame.Address(1008);  // the circles of things that it can do something about
    const uint32_t foundSteps = frame.Address(6144), ownSearch = frame.Address(7936), ownCircles = frame.Address(11712);
    const uint32_t notes = Load32(search + 76);
    const double zero = Real(kZero), one = Real(kOne), width = Real(search) > Real(kFifth) ? Real(search) : Real(kFifth);
    const auto OutCount = [&] { return int32_t(Short(countAt)); };
    const auto EndEarly = [&] {  // no room for more
        Store8(isWholeAt, 0);
        return 1u;
    };

    // How far does the character look ahead? In a vehicle farther
    double reach = Real(kFour);
    Store16(dangers, 0);
    Call(ctx, base, memory_fill, dangers + 4, 0u, 640u);
    uint32_t data = 0;
    if (actor != kNone)
    {
        data = TlsElement(ctx, kActors, actor, kActorSize);
        if (Load32(data + 904) != kNone)
            reach = Real(kTwenty);
    }
    if (obstacleAt != 0)
        Store32(obstacleAt, kNone);
    if (notes != 0 && Load8(notes + kNotesFull) == 0)
        Store16(notes + kNotesCount, 0);
    if (isEndBlockedAt != 0)
        Store8(isEndBlockedAt, 0);

    // What can it do about things that are in the way? On foot more than in a vehicle, and still more if it is alert or hasn't got through before
    uint32_t abilities = 0;
    if (data != 0)
    {
        abilities = obstacles::kFollows | obstacles::kIgnoresSmall;
        if (Load32(data + 904) == kNone)
        {
            abilities |= obstacles::kLeaps;
            if (Short(data + 770) >= 3 || mustGetThrough)
            {
                // Vaulting, mounting and hoisting: if the search uses such links, and if it can do that at one height at least
                const uint32_t links = Load32(search + kLinkKinds), heights = Load32(search + kLinkKinds + 4);
                constexpr uint32_t kVaults = way_links::kCanVaultStep | way_links::kCanVaultCrouch;
                constexpr uint32_t kMounts = way_links::kCanMountStep | way_links::kCanMountCrouch | way_links::kCanMountStand;
                constexpr uint32_t kHoists = way_links::kCanHoistCrouch | way_links::kCanHoistStand;
                abilities |= obstacles::kSmashes;
                if ((links & 1 << way_links::kVault) != 0 && (heights & kVaults) != 0)
                    abilities |= obstacles::kVaults;
                if ((links & 1 << way_links::kMount) != 0 && (heights & kMounts) != 0)
                    abilities |= obstacles::kMounts;
                if ((links & 1 << way_links::kHoist) != 0 && (heights & kHoists) != 0)
                    abilities |= obstacles::kHoists;
            }
        }
    }
    Call(ctx, base, effects_collect_dangerous_places, dangers);

    int32_t firstNew = 0;  // the first step that came out of the one that is looked at
    uint32_t ground = 0;   // on which ground the way has come to

    // The step of the way that is looked at
    struct
    {
        int32_t index;
        uint32_t step, target;                     // the step and the place where it goes
        uint32_t movesWith, axis, isPositive;      // what the ground there moves with, and where up is: the axis, and whether it points up or down
        uint32_t order, groundFrom;                // for Reorder; the ground on which it begins
        bool isLast, isWalked, isJump;
        uint32_t abilities;                        // what the character can do about things in the way there
        uint32_t circles, places, blockedGroup;    // the circles around that, the notes of the search between them, and the group that was in the way
    } leg;

    // Which of the three axes is up here, and does it point there or the other way?
    const auto FindUp = [&] {
        leg.axis = 2;
        leg.isPositive = 1;
        if (True(Call(ctx, base, pathfinding_sector_reference_valid, leg.step + 4)))
        {
            const uint32_t map = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(leg.step + 4)));
            const uint32_t groundBits = Load16(Load32(map + 4) + uint32_t(int32_t(Short(leg.step + 6))) * 8);
            if ((groundBits & ground_flags::kStep) == 0)
                Call(ctx, base, ai_direction_from_flags, uint32_t(int32_t(int16_t(groundBits))), up);
            else
                Copy(up, kUpward, 12);
            const double x = std::fabs(Real(up)), y = std::fabs(Real(up + 4)), z = std::fabs(Real(up + 8));
            if (z < y || z < x)
                leg.axis = y < x ? 0 : 1;
            leg.isPositive = Real(up + leg.axis * 4) > zero ? 1 : 0;
        }
        leg.order = (leg.axis * 2 + leg.isPositive) * kOrderSize;
    };

    // From where to where does it go, as seen from what the ground moves with, and with "up" as the last number
    const auto FindEnds = [&] {
        Copy(from, leg.index > 0 ? now : search + 12, 16);
        leg.groundFrom = leg.index > 0 ? ground : Load32(search + 28);
        Call(ctx, base, ai_point_get_world_position, from, flatNow);
        Call(ctx, base, reference_frame_point_to_local, leg.movesWith, flatNow, flatNow);
        ground = Load32(leg.step + 4);
        Reorder(flatTarget, leg.target, kFlatFirst + leg.order);
        Reorder(flatNow, flatNow, kFlatFirst + leg.order);
    };

    // Collects the circles around everything that this step has to go around
    const auto CollectCircles = [&] {
        if (notes != 0)
        {
            leg.circles = notes + kNotedCircles + uint32_t(leg.index) * kNotedCirclesSize;
            leg.places = notes + kNotedSearches + uint32_t(leg.index) * kNotedSearchSize;
        }
        Call(ctx, base, marker_points_vector, from, leg.target, toward);
        const double x = Real(toward), y = Real(toward + 4), z = Real(toward + 8);
        const double distance = Single(std::sqrt(Single(x * x + Single(y * y + Single(z * z)))));
        if (!(std::fabs(distance) < Real(kAlmostNothing)))
        {
            const double part = Single(one / distance);
            StoreFloat(toward, Single(part * x));
            StoreFloat(toward + 4, Single(y * part));
            StoreFloat(toward + 8, Single(z * part));
        }
        if (data != 0)
            Copy(facing, data + 940, 12);
        Call(ctx, base, ai_point_get_world_position, from, worldFrom);
        Call(ctx, base, ai_point_get_world_position, leg.target, worldTo);
        for (uint32_t i = 0; i <= 8; i += 2)
        {
            Store16(leg.circles + i, 0);
            Store16(usable + i, 0);
        }

        // Dangerous places that are near ..
        const int32_t dangerCount = Short(dangers);
        for (int32_t i = 0; i < dangerCount; ++i)
        {
            const uint32_t danger = dangers + 4 + uint32_t(i) * kCircleSize, where = danger + 4;
            const double radius = Real(danger + 16), farthest = Single(radius + reach);
            const double dy = Single(Real(worldFrom + 4) - Real(where + 4)), dz = Single(Real(worldFrom + 8) - Real(where + 8));
            const double dx = Single(Real(worldFrom) - Real(where));
            if (Single(dx * dx + Single(dz * dz + Single(dy * dy))) > Single(farthest * farthest))
                continue;
            ctx.f1.f64 = radius;
            Call(ctx, base, actor_point_list_append, leg.circles, kNone, 0u, where);
        }
        // .. then objects ..
        Store32(frame.Address(4), worldTo);
        Store32(frame.Address(20), toward);
        Store32(frame.Address(28), data != 0 ? facing : 0);
        Store32(frame.Address(36), Load32(search + 4));
        Store32(frame.Address(44), Load32(search + 8));
        ctx.f1.f64 = reach;
        Call(ctx, base, actor_test_way_for_objects, actor, leg.abilities, leg.axis, leg.isPositive, search + kLinkKinds, leg.circles, usable,
            worldFrom);
        const auto MakeLocal = [&](uint32_t list, uint32_t point) {
            for (int32_t i = 0; i < CircleCount(list); ++i)
            {
                const uint32_t circle = CircleAt(list, i);
                StoreFloat(point + 8, zero);
                Copy(point, circle + 8, 8);
                Call(ctx, base, reference_frame_point_to_local, leg.movesWith, point, point);
                Copy(circle + 8, point, 8);
            }
        };
        MakeLocal(leg.circles, local);
        MakeLocal(usable, otherLocal);
        // .. and the object at the goal
        if (Load8(search + 72) != 0 && Load8(search + 71) != 0)
        {
            Call(ctx, base, reference_frame_point_to_local, leg.movesWith, search + 32, goalLocal);
            ctx.f1.f64 = Real(search + 52);
            Call(ctx, base, actor_point_list_append, leg.circles, Load32(search + 44), uint32_t(obstacles::kMayBeSkipped), goalLocal);
        }
        ctx.f1.f64 = width;
        Call(ctx, base, points_group_by_distance, leg.circles);
        if (notes != 0 && Load8(notes + kNotesFull) == 0)
            Store16(notes + kNotesCount, Load16(notes + kNotesCount) + 1);
    };

    // Lays the way between the circles
    enum Result { kNoWay, kNoRoom, kGood };
    const auto GoAround = [&] {
        // Look for a way between the circles; the second time without those that may be skipped
        const auto FindPlaces = [&](uint32_t skipsSome) {
            Store32(frame.Address(4), ground);
            Store16(frame.Address(14), leg.axis);
            Store8(frame.Address(23), leg.isPositive);
            Store8(frame.Address(31), leg.isLast ? 1 : 0);
            Store8(frame.Address(39), skipsSome);
            ctx.f1.f64 = width;
            const uint32_t setting = Load8(search + 69);
            return True(Call(ctx, base, path_find_next_place, search, leg.places, setting, leg.circles, 0u, flatNow, leg.groundFrom, flatTarget));
        };
        bool isFound = FindPlaces(0);
        if (!isFound && !mustGetThrough && Short(leg.circles + 4) > 0)
            isFound = FindPlaces(1);
        const bool hasBlocking = Short(leg.circles + 6) > 0 && Load16(leg.places + kBlockedGroup) != 0xFFFF;
        if (!isFound && mustGetThrough && (hasBlocking || Short(leg.circles + 4) > 0))
        {
            // Skip what can be destroyed in the group that was in the way: the character will break through there
            leg.blockedGroup = Load16(leg.places + kBlockedGroup);
            for (int32_t i = 0; i < CircleCount(leg.circles); ++i)
            {
                const uint32_t circle = CircleAt(leg.circles, i), bits = Load16(circle);
                const bool maySkip = Load16(circle + 2) == leg.blockedGroup && (bits & obstacles::kCanDestroy) != 0;
                Store16(circle, maySkip ? bits | obstacles::kMayBeSkipped : bits & ~uint32_t(obstacles::kMayBeSkipped));
            }
            if (leg.index > 0)
            {
                const uint32_t previous = leg.step - kStepSize;
                leg.groundFrom = Load32(previous + 4);
                Reorder(flatNow, previous + kPlace, kFlatFirst + leg.order);
            }
            isFound = FindPlaces(1);
        }
        if (!isFound)
        {
            // No way. Does something stand where the goal is?
            if (leg.index != stepCount - 1 || isEndBlockedAt == 0)
                return kNoWay;
            for (int32_t i = 0; i < CircleCount(leg.circles); ++i)
            {
                if ((Load16(CircleAt(leg.circles, i)) & obstacles::kHoldsGoal) != 0)
                    Store8(isEndBlockedAt, 1);
            }
            return kNoWay;
        }

        // Where does it end: at the target, or at the best place before it?
        const auto PlaceAt = [&](int32_t which) { return leg.places + 48 + uint32_t(which) * kFoundSize; };
        Store16(now + 12, leg.movesWith);
        if (Load8(leg.places + 43) == 0)
        {
            const uint32_t best = PlaceAt(Short(leg.places + 30));
            Copy(flatFound, best, 8);
            Copy(flatFound + 8, flatTarget + 8, 4);
            ground = Load32(best + 12);
            Reorder(now, flatFound, kFlatBack + leg.order);
        }
        else
            Reorder(now, flatTarget, kFlatBack + leg.order);

        // Each place knows the one before it, so they come out backwards
        bool isFull = false;
        int32_t foundCount = 0;
        for (int32_t which = Short(leg.places + 30); which != 0;)
        {
            const uint32_t place = PlaceAt(which), result = foundSteps + uint32_t(foundCount) * kStepSize;
            ++foundCount;
            Store16(result, 0xFFFF);
            Store16(result + 2, 0);
            Copy(result + 4, place + 12, 4);
            Store32(result + 8, kNone);
            Reorder(result + kPlace, place, kFlatBack + leg.order);
            Store16(result + kFrame, leg.movesWith);
            Store16(result + 26, 0xFFFF);
            which = Short(place + 44);
            if (foundCount >= kMostFound)
            {
                isFull = true;
                break;
            }
        }
        int32_t count = OutCount();
        for (int32_t i = foundCount - 1; i >= 0; --i)
        {
            if (count >= kMostSteps)
            {
                isFull = true;
                break;
            }
            Copy(out + uint32_t(count) * kStepSize, foundSteps + uint32_t(i) * kStepSize, kStepSize);
            ++count;
        }
        Store16(countAt, uint32_t(count));
        return isFull ? kNoRoom : kGood;
    };

    // Takes the step as it is. Gives false if somebody stands where a jump ends
    const auto TakeAsItIs = [&] {
        if (leg.isJump)
        {
            for (int32_t i = 0; i < CircleCount(leg.circles); ++i)
            {
                const uint32_t circle = CircleAt(leg.circles, i);
                const double x = Single(Real(circle + 8) - Real(flatTarget)), y = Single(Real(circle + 12) - Real(flatTarget + 4));
                const double distance = Single(std::sqrt(Single(y * y + Single(x * x))));
                if (Single(Single(Real(circle + 16) + width) - distance) > width)
                    return false;
            }
        }
        const int32_t count = OutCount();
        const uint32_t result = out + uint32_t(count) * kStepSize;
        Copy(result, leg.step, kStepSize);
        ground = Load32(result + 4);
        Store16(countAt, uint32_t(count + 1));
        Copy(now, result + kPlace, 16);
        return true;
    };

    // Is there something on the new way that it has to jump over, smash, or so? The caller wants to know the first such thing, and what to do about
    // it
    const auto FindObstacle = [&] {
        if (!leg.isWalked || obstacleAt == 0 || Load32(obstacleAt) != kNone || (CircleCount(usable) <= 0 && leg.blockedGroup == 0xFFFF))
            return;
        if (leg.blockedGroup != 0xFFFF)
        {
            for (int32_t i = 0; i < CircleCount(leg.circles); ++i)
            {
                const uint32_t circle = CircleAt(leg.circles, i);
                if (Load16(circle + 2) != leg.blockedGroup)
                    continue;
                Copy(circleMiddle, circle + 8, 8);
                StoreFloat(circleMiddle + 8, zero);
                ctx.f1.f64 = Real(circle + 16);
                Call(ctx, base, actor_point_list_append, usable, Load32(circle + 4), uint32_t(Load16(circle)), circleMiddle);
            }
        }
        for (int32_t i = firstNew; i < OutCount(); ++i)
        {
            const uint32_t result = out + uint32_t(i) * kStepSize;
            if (Load16(result) != 0xFFFF)
                continue;
            const uint32_t start = i == 0 ? search + 12 : result - kStepSize + kPlace;
            const uint32_t startGround = Load32(i == 0 ? search + 28 : result - kStepSize + 4);
            const double x = Single(Real(result + 12) - Real(start)), y = Single(Real(result + 16) - Real(start + 4));
            double distance = Single(std::sqrt(Single(y * y + Single(x * x))));
            StoreFloat(direction, x);
            StoreFloat(direction + 4, y);
            StoreFloat(direction + 8, zero);
            if (std::fabs(distance) < Real(kAlmostNothing))
                distance = zero;
            else
            {
                const double part = Single(one / distance);
                StoreFloat(direction, Single(part * x));
                StoreFloat(direction + 4, Single(y * part));
            }
            if (leg.isLast && i == OutCount() - 1)
                distance = Single(distance - Real(kQuarter));  // right at the goal it doesn't matter
            if (!(distance > zero))
                continue;
            Store32(frame.Address(20), obstacleBitsAt);
            Store32(frame.Address(12), obstacleAt);
            ctx.f1.f64 = width;
            ctx.f2.f64 = distance;
            if (True(Call(ctx, base, way_find_obstacle, actor, usable, leg.axis, leg.isPositive, start, startGround, direction)))
                break;
        }
    };

    for (int32_t index = 0; index < stepCount; ++index)
    {
        leg = {};
        leg.index = index;
        leg.step = steps + uint32_t(index) * kStepSize;
        leg.target = leg.step + kPlace;
        leg.movesWith = Load16(leg.step + kFrame);
        leg.isLast = index == stepCount - 1 && wasWhole;
        leg.circles = ownCircles;
        leg.places = ownSearch;
        leg.blockedGroup = 0xFFFF;
        leg.isWalked = Load16(leg.step) == 0xFFFF && True(Call(ctx, base, pathfinding_sector_reference_valid, leg.step + 4));
        leg.isJump = !leg.isWalked && Load16(leg.step) == kJump;
        leg.abilities = leg.isJump ? uint32_t(obstacles::kIgnoresSmall) : abilities;
        if (OutCount() >= kMostSteps)
            return EndEarly();
        FindUp();
        FindEnds();
        if (leg.isWalked || leg.isJump)
            CollectCircles();
        if (leg.isWalked && CircleCount(leg.circles) > 0)
        {
            const Result result = GoAround();
            if (result == kNoWay)
                return 0;
            if (result == kNoRoom)
                return EndEarly();
        }
        else if (!TakeAsItIs())
            return 0;
        FindObstacle();
        firstNew = OutCount();
    }
    return 1;
})
