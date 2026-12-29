// How a swarm chooses a body to bring back, how a character changes its form, and two steps of the search for a path: the way around things.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"

#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820C94A0, path_find_obstacle);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D0980, circle_tangent_directions);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(82200CF8, bits_clear_first);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8250B430, actor_request_morph);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(82528238, creature_second_list_iterator_next);
H3_GAME_FUNCTION(825501D8, body_find_infection_place);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82570BE0, prop_reference_can_be_reanimated);
H3_GAME_FUNCTION(82575D28, heap_sift_down);
H3_GAME_FUNCTION(82575E38, path_search_add_step);
H3_GAME_FUNCTION(82576438, path_search_try_corner);
H3_GAME_FUNCTION(82576740, path_search_go_around);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kNoneShort = 0xFFFF;
    constexpr uint32_t kNoPlace = 0x8272D274;                           // the place that means none

    // The square of the distance between two points
    double DistanceSquare(uint32_t a, uint32_t b)
    {
        const double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(x * x + Single(z * z + Single(y * y)));
    }

    // The search for a path {+0 radius of who goes, +4 who goes, +8 circles around things, +12 where to, +24 its sector, +28 the object
    // there, +30 the last step or -1, +32 the nearest step so far, +36 its distance, +40 and +42 which plane it uses, +44 .., +48
    // steps, 56 bytes each, +3632 how many steps wait, +3634 their numbers}. A step: {+0 point, +12 sector, +16 direction, +24 how
    // far, +28 object that it goes around, +30 circle, +32 on which side, +40 length, +44 step before, +46 how many follow, +48 how
    // many of these failed, +50 why, +52 has failed}
    constexpr uint32_t kSteps = 48, kStepSize = 56, kCircleSize = 20;
    // For each plane: which number of a vector comes first, second and third
    constexpr uint32_t kToPlane = 0x8203AB54, kFromPlane = 0x8203AB30;
    constexpr uint32_t kNoSector = 0xFFFFFFFF, kNoSectorShort = 0xFFFF;

    uint32_t PlaneOrder(uint32_t table, uint32_t search)
    {
        return table + uint32_t(Short(search + 40) * 2 + int32_t(uint32_t(Load8(search + 42)))) * 6;
    }
    // Puts the three numbers of a vector into another order
    void Reorder(uint32_t to, uint32_t from, uint32_t order)
    {
        uint32_t values[3];
        for (uint32_t i = 0; i < 3; ++i)
            values[i] = Load32(from + uint32_t(Short(order + i * 2)) * 4);
        for (uint32_t i = 0; i < 3; ++i)
            Store32(to + i * 4, values[i]);
    }
    // The object of a circle, or -1
    int32_t CircleObject(uint32_t search, int32_t circle)
    {
        return circle == -1 ? -1 : Short(Load32(search + 8) + uint32_t(circle) * kCircleSize + 14);
    }
    uint32_t Word(uint32_t bits, int32_t which) { return bits + uint32_t(which >> 5) * 4; }
    uint32_t Bit(int32_t which) { return 1u << (which & 31); }
}

// The impulse "infect": lets the nearest creature of a swarm go to the nearest dead body that it can bring back.
//   In:  r3 the actor of the swarm {+24 swarm, +100 first thing that it knows, +856 where it is}
//   Out: r3 = -1
// (name from the game's own list of behaviors: "infect")
H3_REPLACE_INT(82570CB0, impulse_infect, {
    constexpr uint32_t kIsTaken = 1 << 5, kIsHeld = 1 << 5;
    constexpr int32_t kMostBodies = 25;
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t way = frame.Address(0), origin = frame.Address(8), iterator = frame.Address(24), matrix = frame.Address(32);
    const uint32_t globals = TlsSlot(ctx, tls::kAiGlobals);
    // Not while there are more than 25 bodies already, or too soon after the last time
    if (Load8(globals + 1) == 0 || Short(globals + 1010) > kMostBodies)
        return kNone;
    if (int32_t(Load32(globals + 964)) >= int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)))
        return kNone;

    // The nearest body
    const uint32_t actor = Actor(ctx, handle);
    double nearest = Real(kLargest);
    uint32_t body = kNone, bodyWay = 0;
    for (uint32_t next = Load32(actor + 100); next != kNone;)
    {
        const uint32_t which = next, prop = TlsElement(ctx, kProps, which, 60);
        next = Load32(prop + 36);
        // Not those that can't be used, that somebody is on the way to, or that have no room for it
        if (!True(Call(ctx, base, prop_reference_can_be_reanimated, which)))
            continue;
        if ((Load16(TlsElement(ctx, kTargets, Load32(prop + 12), 196) + 48) & kIsTaken) != 0)
            continue;
        if (!True(Call(ctx, base, body_find_infection_place, Load32(prop + 16), matrix, way)))
            continue;
        if (const double square = DistanceSquare(matrix + 96, actor + 856); square < nearest)
        {
            bodyWay = Load8(way);
            nearest = square;
            body = which;
        }
    }
    if (body == kNone)
        return kNone;

    // The creature that is nearest to it and has nothing to do
    const uint32_t prop = TlsElement(ctx, kProps, body, 60), target = TlsElement(ctx, kTargets, Load32(prop + 12), 196);
    Store32(iterator, Load32(TlsElement(ctx, tls::kSwarms, Load32(actor + 24), 52) + 24));
    Store32(iterator + 4, kNone);
    Call(ctx, base, object_get_origin, Load32(prop + 16), origin);
    const double x = Real(origin), y = Real(origin + 4), z = Real(origin + 8);
    // What a creature of a swarm does {.., +80 the body that it goes to, +84 how}, or 0 if it isn't one of a swarm
    const auto State = [&](uint32_t data) { return Load32(data + 368) == 0 ? data + uint32_t(Short(data + 374)) : 0; };
    double best = Real(kLargest);
    uint32_t creature = kNone;
    for (;;)
    {
        const uint32_t data = Call(ctx, base, creature_second_list_iterator_next, iterator);
        if (data == 0)
            break;
        const uint32_t state = State(data);
        // It sits on nothing, has no body to go to yet, and isn't held
        if (state == 0 || Load32(data + 16) != kNone || Load32(state + 80) != kNone || Load8(data + 442) != 1)
            continue;
        if ((Load16(data + 364) & kIsHeld) != 0)
            continue;
        const uint32_t object = Load32(iterator + 4);
        Call(ctx, base, object_get_origin, object, origin);
        const double toX = Single(x - Real(origin)), toY = Single(y - Real(origin + 4)), toZ = Single(z - Real(origin + 8));
        if (const double square = Single(toX * toX + Single(toZ * toZ + Single(toY * toY))); square < best)
        {
            best = square;
            creature = object;
        }
    }
    if (creature == kNone)
        return kNone;
    const uint32_t state = State(Data(ctx, creature));
    // Send it there, and mark the body, so that no other one goes there
    Store32(state + 80, body);
    Store16(state + 84, bodyWay == 0 ? 4 : 3);
    Store16(target + 48, Load16(target + 48) | kIsTaken);
    return kNone;
})

// The behavior "stealth stalk": a character that can change its form looks for a place near its enemy, and changes when it can't get there
// for three seconds.
//   In:  r3 actor {+20 its body, +60 it is time to think, +92 its kind, +1196 its enemy, +1488 its place}; r4 what the behavior remembers
//        {+36 where the enemy was, +50 how long it can't get near}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "stealth_stalk")
H3_REPLACE_INT(82572580, behavior_stealth_stalk_decide, {
    constexpr uint32_t kThree = 0x820242D4, kTen = 0x82022850, kTwelve = 0x8202B100, kFifty = 0x82033B90;
    constexpr uint32_t kSettings = 0x8315FBC8, kMayMorph = 1 << 6;
    const uint32_t handle = ctx.r3.u32, memory = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6208);
    const uint32_t morph = Call(ctx, base, character_get_morph_properties, Load32(actor + 92));
    const uint32_t enemy = TlsElement(ctx, kProps, Load32(actor + 1196), 60), enemyPlace = memory + 36, tooFar = memory + 50;
    const auto IsOnPath = [&] { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; };

    // Hurt at its place: it doesn't want to stay there
    if (Load32(actor + 20) != kNone && !IsOnPath() && Load32(actor + 1488) != Load32(kNoPlace))
        if (Real(Data(ctx, Load32(actor + 20)) + 260) > Real(kZero))
        {
            Call(ctx, base, actor_recent_value_add, handle, Load32(actor + 1488), 0u);
            Call(ctx, base, actor_set_firing_position, handle, Load32(kNoPlace), ctx.r5.u32, kNone, 0u, 1u);
        }

    // Look for a place near the enemy
    if (Load8(actor + 60) != 0)
    {
        const uint32_t isFar = frame.Address(0), rating = frame.Address(4), bufferAt = frame.Address(8), found = frame.Address(16);
        const uint32_t request = frame.Address(160);
        Call(ctx, base, memory_fill, request, 0u, 5924u);
        Store16(request, 0);
        Store16(request + 1982, 6);
        StoreFloat(request + 2256, Real(morph != 0 ? morph + 184 : kThree));
        StoreFloat(request + 2260, Real(morph != 0 ? morph + 188 : kTen));
        StoreFloat(request + 2264, Real(morph != 0 ? morph + 192 : kTwelve));
        Store8(request + 92, 1);
        StoreFloat(request + 28, Real(kFifty));
        // Where the enemy was seen last
        if (Load16(actor + 1828) == 2)
            Copy(enemyPlace, Call(ctx, base, prop_reference_position, enemy) + 40, 12);
        for (const uint32_t offset : { 85u, 1900u, 1901u, 1860u })
            Store8(request + offset, 1);
        Copy(request + 1904, enemyPlace, 12);
        // It is on its way to a place: that one gets more points
        if (IsOnPath() && Load16(actor + 1724) == 3 && Load32(actor + 1728) != Load32(kNoPlace))
        {
            Store8(request + 1932, 1);
            Store32(request + 1934, Load32(actor + 1728));
        }
        const uint32_t buffer = Call(ctx, base, shared_buffer_take);
        Store32(bufferAt, buffer);
        const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, handle, request, found, rating, buffer, isFar);
        if (place != Load32(kNoPlace))
            Call(ctx, base, actor_set_firing_position, handle, place, found, Load32(rating), Load8(isFar) != 0 ? buffer : 0u, 1u);
        Call(ctx, base, shared_buffer_release, bufferAt);
    }
    if ((Load32(kSettings) & kMayMorph) == 0)
        return 1;

    // Count how long it stands without a way
    if (!IsOnPath() && True(Call(ctx, base, pathfinding_sector_reference_valid, actor + 936)))
        Store16(tooFar, Load16(tooFar) + 1);
    else if (Short(tooFar) > 0)
        Store16(tooFar, Short(tooFar) < 2 ? 0 : uint32_t(Short(tooFar) - 2));
    const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
    // Not for three seconds yet, or it has no other form
    if (Short(tooFar) <= int32_t(ppc::Fctiwz(Single(perSecond * Real(kThree) + Real(kHalf)))) || morph == 0)
        return 1;
    // Which form depends on how far away the enemy is
    if (!True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        Call(ctx, base, actor_request_morph, handle, Real(enemy + 52) > Real(morph + 176) ? 0u : 1u, 0u, 0u, 0u);
    return 1;
})

// The search for a path meets something: adds the steps that go around it, on both sides. If something else is in the way there, it goes
// around that too.
//   In:  r3 search; r4 number of the step; r5 number of the circle around the thing
//   Out: r3 = how many steps were added
// (name unconfirmed)
H3_REPLACE_INT(82576740, path_search_go_around, {
    constexpr uint32_t kBothSides = 3;
    const uint32_t search = ctx.r3.u32, stepNumber = ctx.r4.u32 & 0xFFFF, firstCircle = ctx.r5.u32 & 0xFFFF;
    const uint32_t step = search + uint32_t(int32_t(int16_t(stepNumber))) * kStepSize + kSteps;
    Store16(ctx.r1.u32 + 30, stepNumber);  // as the original does
    Store16(ctx.r1.u32 + 38, firstCircle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1520);
    const uint32_t straight = frame.Address(80), direction = frame.Address(96), distanceAt = frame.Address(108);
    const uint32_t corner = frame.Address(112);
    const uint32_t hit = frame.Address(128), from = frame.Address(152), from2 = frame.Address(168), directions = frame.Address(192);
    const uint32_t others = frame.Address(200), sectorHit = frame.Address(208), known = frame.Address(256), waiting = frame.Address(288);
    const int32_t first = int16_t(firstCircle), firstObject = CircleObject(search, first);
    // A bit for each circle that it has already dealt with
    Call(ctx, base, bits_clear_first, known, uint32_t(Short(Load32(search + 8) + 2)));
    Store32(Word(known, first), Load32(Word(known, first)) | Bit(first));

    // The list of circles to go around {number, on which sides}. If the step goes around the same thing already, it keeps its side
    Store16(waiting, firstCircle);
    const bool isSame = firstObject == Short(step + 28) && firstObject != -1;
    Store16(waiting + 2, isSame ? 1u << (Load8(step + 32) != 0 ? 1 : 0) : kBothSides);
    int32_t count = 1;
    int32_t added = 0;
    do
    {
        count = int16_t(count - 1);
        const uint32_t circleNumber = Load16(waiting + uint32_t(count) * 4), sides = Load16(waiting + uint32_t(count) * 4 + 2);
        const int32_t circle = int16_t(circleNumber), object = CircleObject(search, circle);

        // The two lines that touch the circle
        ctx.f1.f64 = Real(search);
        const uint32_t circles = Load32(search + 8);
        Call(ctx, base, circle_tangent_directions, circles, circleNumber, step, uint32_t(circle), directions, others, distanceAt);
        const double radius = Real(search);
        double distance = Real(distanceAt);
        if (distance < radius)
        {
            distance = radius;
            StoreFloat(distanceAt, distance);
        }
        const uint32_t circleData = Load32(search + 8) + uint32_t(circle) * kCircleSize;
        const double far = Single(Single(Real(circleData + 28) + radius) + distance);
        for (int32_t side = 0; side < 2; ++side)
        {
            if ((sides & (1u << side)) == 0)
                continue;
            const uint32_t line = directions + uint32_t(side) * 8, isRight = side > 0 ? 1 : 0;
            const auto SetDirection = [&](uint32_t to) {
                Copy(to, line, 8);
                StoreFloat(to + 8, Real(kZero));
                Reorder(to, to, PlaneOrder(kToPlane, search));
            };

            // What is on this line?
            SetDirection(direction);
            Reorder(from, step, PlaneOrder(kToPlane, search));
            Store32(frame.Address(4), direction);
            Store8(frame.Address(31), 0);
            Store8(frame.Address(39), 0);
            Store8(frame.Address(47), Load8(search + 44));
            Store32(frame.Address(52), 0);
            Store32(frame.Address(60), hit);
            ctx.f1.f64 = Real(search);
            ctx.f2.f64 = far;
            const uint32_t plane = Load16(search + 40), planeSide = Load8(search + 42), sector = Load32(step + 12);
            const uint32_t kinds = Load32(kUsualPathSettings), who = Load8(search + 4), all = Load32(search + 8);
            const bool isHit = True(Call(ctx, base, path_find_obstacle, who, all, circleNumber, plane, planeSide, from, sector, kinds));
            const double toHit = Real(hit);
            const uint32_t hitSector = Load32(hit + 8), hitCircleNumber = Load16(hit + 14);
            const int32_t hitCircle = int16_t(hitCircleNumber), hitObject = Short(hit + 16);
            if (hitCircle == -1)
            {
                if (isHit && hitSector != kNoSector && hitSector != kNoSectorShort && toHit < distance)
                {
                    // The edge of the ground: go along that
                    const uint32_t turns = Load8(hit + 18) == 0 ? 0 : Load8(hit + 19) == 0 ? 1 : side == 1 ? 1 : 0;
                    Store32(corner + 8, Load32(step + 8));
                    StoreFloat(corner, Single(far * Real(line) + Real(step)));
                    StoreFloat(corner + 4, Single(Real(line + 4) * far + Real(step + 4)));
                    const uint32_t edge = Load16(hit + 12);
                    const uint32_t more = Call(ctx, base, path_search_try_corner, search, stepNumber, corner, edge, hitSector & 0xFFFF, turns,
                        isRight);
                    added = int16_t(uint32_t(added) + more);
                }
            }
            else
            {
                // Another thing: go around it too, if that isn't done yet
                if ((Load32(Word(known, hitCircle)) & Bit(hitCircle)) == 0)
                {
                    const uint32_t entry = waiting + uint32_t(count) * 4;
                    Store16(entry, hitCircleNumber);
                    Store16(entry + 2, hitObject == Short(circleData + 14) ? 1u << side : kBothSides);
                    count = int16_t(count + 1);
                    Store32(Word(known, hitCircle), Load32(Word(known, hitCircle)) | Bit(hitCircle));
                }
            }
            if (toHit < distance || hitObject == object)
                continue;

            // The line is free up to the circle: a new step half way behind it
            SetDirection(straight);
            Reorder(from2, step, PlaneOrder(kToPlane, search));
            const double half = Single(Single(toHit + distance) * Real(kHalf));
            const uint32_t left = uint32_t(Short(PlaneOrder(kToPlane, search))) * 4;  // left in a register
            ctx.f1.f64 = half;
            Call(ctx, base, ai_sector_path_test, from2, Load32(step + 12), Load32(kUsualPathSettings), straight, left, 0u, sectorHit);
            Reorder(sectorHit + 4, sectorHit + 4, PlaneOrder(kFromPlane, search));
            Store16(frame.Address(6), stepNumber);
            ctx.f1.f64 = Single(Single(Real(step + 40) - Real(step + 24)) + half);
            const uint32_t end = Load32(sectorHit + 16), around = uint32_t(object) & 0xFFFF;
            if (int16_t(Call(ctx, base, path_search_add_step, search, sectorHit + 4, end, around, isRight, 0u, firstCircle)) != -1)
                added = int16_t(added + 1);
        }
    } while (count > 0);
    return uint32_t(added);
})

// Takes the best waiting step of the search for a path, and goes on from there: to the end, or around what is in the way.
//   In:  r3 search; r4 whether it may stop at the thing that it wants to reach
//   Out: r3 = 1 if the search has to go on
// (name unconfirmed)
H3_REPLACE_INT(82576E08, path_search_take_step, {
    constexpr uint32_t kHeapCount = 3632, kHeap = 3634, kWhyFailed = 3762, kLastStep = 30, kIsRound = 1 << 1;
    constexpr uint32_t kNearEnough = 0x8203385C, kTwoAndAHalf = 0x82022C0C, k45Degrees = 0x8202974C;  // 0.2, 2.5; the cosine
    const uint32_t search = ctx.r3.u32, mayStop = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const auto GoesOn = [&] { return Load16(search + kLastStep) == kNoneShort && Short(search + kHeapCount) > 0 ? 1 : 0; };
    // The waiting steps lie in a heap, the best one on top. Take it out; the last one takes its place and sinks down
    if (Short(search + kHeapCount) <= 0)
        return GoesOn();
    const uint32_t stepNumber = Load16(search + kHeap), count = uint32_t(int32_t(int16_t(Short(search + kHeapCount) - 1)));
    Store16(search + kHeapCount, count);
    Store16(search + kHeap, Load16(search + kHeap + count * 2));
    Call(ctx, base, heap_sift_down, search, 0u);
    if (stepNumber == kNoneShort)
        return GoesOn();

    // What is in its way?
    const uint32_t step = search + uint32_t(int32_t(int16_t(stepNumber))) * kStepSize + kSteps;
    const uint32_t from = frame.Address(64), point = frame.Address(80), hit = frame.Address(96);
    Copy(point, step + 16, 8);
    StoreFloat(point + 8, Real(kZero));
    Reorder(point, point, PlaneOrder(kToPlane, search));
    Reorder(from, step, PlaneOrder(kToPlane, search));
    Store32(frame.Address(60), hit);
    Store8(frame.Address(47), Load8(search + 44));
    Store8(frame.Address(39), mayStop);
    Store32(frame.Address(4), point);
    Store8(frame.Address(31), Short(step + 44) == -1 ? 1 : 0);
    Store32(frame.Address(52), 0);
    ctx.f1.f64 = Real(search);
    ctx.f2.f64 = Real(step + 24);
    const uint32_t plane = Load16(search + 40), planeSide = Load8(search + 42), sector = Load32(step + 12), goal = Load32(search + 24);
    Call(ctx, base, path_find_obstacle, uint32_t(Load8(search + 4)), Load32(search + 8), kNone, plane, planeSide, from, sector, goal);

    const uint32_t hitSector = Load32(hit + 8);
    const double toHit = Real(hit), length = Real(step + 24), radius = Real(search);
    uint32_t circle = Load16(hit + 14), added = 0;
    const auto AddLast = [&](double cost) {
        Store16(frame.Address(6), stepNumber);
        ctx.f1.f64 = cost;
        Store16(search + kLastStep, Call(ctx, base, path_search_add_step, search, point, Load32(search + 24), kNone, 0u, 0u, kNone));
        added = 1;
    };
    // Does it get so near to the thing that it wants to reach, that this is enough?
    const auto IsNearEnough = [&](uint32_t circleData) {
        if (Single(length - toHit) < Single(radius * Real(kTwoAndAHalf)))
            return true;
        if ((Load16(circleData) & kIsRound) == 0)
            return false;
        StoreFloat(from, Single(Real(search + 12) - Real(circleData + 8)));
        StoreFloat(from + 4, Single(Real(search + 16) - Real(circleData + 12)));
        Call(ctx, base, vector2d_normalize, from);
        if (!(ctx.f1.f64 > Real(kZero)))
            return false;
        StoreFloat(point, Single(Real(step) - Real(circleData + 8)));
        StoreFloat(point + 4, Single(Real(step + 4) - Real(circleData + 12)));
        Call(ctx, base, vector2d_normalize, point);
        if (!(ctx.f1.f64 > Real(kZero)))
            return false;
        return Single(Real(point + 4) * Real(from + 4) + Single(Real(point) * Real(from))) > Real(k45Degrees);
    };
    const auto GoAround = [&] { added = Call(ctx, base, path_search_go_around, search, stepNumber, circle); };

    // Now it depends on what it has met
    if (hitSector != kNoSector && hitSector != kNoSectorShort)
    {
        // The edge of the ground
        if (Load8(step + 33) != 0 || Load16(step + 28) != kNoneShort)
        {
            Store32(point + 8, Load32(step + 8));
            StoreFloat(point, Single(length * Real(step + 16) + Real(step)));
            StoreFloat(point + 4, Single(Real(step + 20) * length + Real(step + 4)));
            const uint32_t side = Load8(step + 32), edge = Load16(hit + 12);
            added = Call(ctx, base, path_search_try_corner, search, stepNumber, point, edge, hitSector & 0xFFFF, side, side);
        }
        // No way along the edge: around the thing that it went around before
        if (int16_t(added) == 0 && Load16(step + 30) != kNoneShort)
        {
            circle = Load16(step + 30);
            GoAround();
            circle = Load16(step + 30);
        }
        else
            circle = Load16(hit + 14);
    }
    else if (circle == kNoneShort)
    {
        // Nothing: it has arrived, if that is the right part of the ground
        const bool isThere = Load16(hit + 4) == Load16(search + 24) && Load16(hit + 6) == Load16(search + 26);
        if (isThere || length < Real(kNearEnough))
        {
            Store32(point + 8, Load32(step + 8));
            StoreFloat(point, Single(Real(step + 16) * toHit + Real(step)));
            StoreFloat(point + 4, Single(Real(step + 20) * toHit + Real(step + 4)));
            AddLast(Single(Single(Real(step + 40) - length) + toHit));
        }
    }
    else
    {
        // A thing. Perhaps the one that it wants to reach
        const uint32_t circleData = Load32(search + 8) + uint32_t(int32_t(int16_t(circle))) * kCircleSize + 12;
        const bool isGoal = Load16(hit + 16) == Load16(search + 28);
        if (isGoal && True(mayStop) && IsNearEnough(circleData))
        {
            Store32(point + 8, Load32(step + 8));
            const double x = Single(Real(step + 16) * toHit), y = Single(Real(step + 20) * toHit);
            StoreFloat(point, Single(Real(step) + x));
            StoreFloat(point + 4, Single(Real(step + 4) + y));
            AddLast(Real(step + 40));
        }
        else if (isGoal && Real(step + 24) < Real(search))
            Store16(search + kLastStep, stepNumber);
        else
        {
            // Remember the step that came nearest to it
            if (isGoal && Real(step + 24) < Real(search + 36))
            {
                StoreFloat(search + 36, Real(step + 24));
                Store16(search + 32, stepNumber);
            }
            GoAround();
        }
    }

    // No way from here: tell that to the steps before, as far as all of their ways have failed
    Store16(step + 46, added);
    if (int16_t(added) == 0 && Load16(search + kLastStep) == kNoneShort)
    {
        const uint32_t why = uint32_t(CircleObject(search, int16_t(circle))) & 0xFFFF;
        for (int32_t which = int16_t(stepNumber); which != -1;)
        {
            const uint32_t failed = search + uint32_t(which) * kStepSize + kSteps;
            Store8(failed + 52, 1);
            if (Load16(failed + 50) == kNoneShort && why != kNoneShort)
                Store16(failed + 50, why);
            which = Short(failed + 44);
            if (which == -1)
            {
                Store16(search + kWhyFailed, Load16(failed + 50));
                break;
            }
            const uint32_t before = search + uint32_t(which) * kStepSize + kSteps;
            Store16(before + 48, Load16(before + 48) + 1);
            if (Short(before + 48) < Short(before + 46))
                break;
        }
    }
    return GoesOn();
})
