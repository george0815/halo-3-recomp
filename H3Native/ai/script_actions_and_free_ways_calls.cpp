// Functions of the AI: actions of command scripts that hit, throw or wait, and testing whether a way is free.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "types/motor_names.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8251DCE8, actor_plan_grenade);
H3_GAME_FUNCTION(8256E590, flight_way_points_collect);
H3_GAME_FUNCTION(8256E7F0, way_is_free_of_obstacles);
H3_GAME_FUNCTION(8256EE00, path_make_along_lines);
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
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kReach = 0x82022DB8;  // 0.4: how near an actor must be to hit
    constexpr uint32_t kTooShort = 0x82022DBC;  // 0.1: the shortest way that counts
    constexpr uint32_t kAhead = 0x82026484;  // 1.5: how far ahead of the place it goes
    constexpr uint32_t kNoPosition = 0x8272D274;  // the handle of no position
    constexpr uint32_t kAnyPosition = 0x8272D278;  // the handle for a place that isn't a position

    // What carries an object in the end, such as the vehicle of somebody who sits in its gun. An object that nothing carries is its own answer
    uint32_t OutermostCarrier(PPCContext& ctx, uint32_t object)
    {
        uint32_t carrier = kNone;
        while (object != kNone)
        {
            carrier = object;
            object = Load32(Data(ctx, object) + 16);
        }
        return carrier;
    }

    // How wide an object is. For a body its tag has a number of its own; for all others the ball around it counts
    double RadiusOf(PPCContext& ctx, uint32_t object)
    {
        constexpr uint32_t kBallRadius = 44, kType = 154, kBodyRadius = 920;
        const uint32_t data = Data(ctx, object);
        return Byte(data + kType) == h3::native::game::object::kBiped ? Real(TagData(Load32(data)) + kBodyRadius) : Real(data + kBallRadius);
    }
}

// Goes on with the order to hit something: the actor looks at it, and strikes when it is near enough.
//   In:  r3 actorHandle: the actor
//        r5 the order: {.., +8 (1 byte) whether it strikes, or only looks}
//        r6 memory: what the action remembers: {.., +8 the object}
//   Out: r3 = 1 when it is over, 2 as long as it goes on
// (name unconfirmed)
H3_REPLACE_INT(82565FB0, script_action_melee_continue, {
    constexpr uint32_t kIsOver = 1, kGoesOn = 2;
    constexpr uint32_t kSleeps = 7, kHasOwnGoal = 1568, kLooksInto = 1576, kPlace = 856;  // of an actor
    // {the action, .., +6 it is meant for now, +8 the direction}
    constexpr uint32_t kRequestSize = 52;
    const uint32_t memory = ctx.r6.u32, order = ctx.r5.u32, actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t object = Load32(memory + 8);
    if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) == 0)
        return kIsOver;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + kSleeps) != 0)
        return kGoesOn;
    // The direction to the target, without the height, and how far away it is
    const uint32_t direction = frame.Address(0), target = frame.Address(16), request = frame.Address(32);
    Call(ctx, base, object_get_origin, object, target);
    StoreFloat(direction, Single(Real(target) - Real(actor + kPlace)));
    StoreFloat(direction + 4, Single(Real(target + 4) - Real(actor + kPlace + 4)));
    StoreFloat(direction + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize, direction);
    const double distance = ctx.f1.f64;
    // Look there
    Store8(actor + kHasOwnGoal, 1);
    Copy(actor + kLooksInto, direction, 12);
    // It can only strike with a body that nothing carries
    const uint32_t unit = Load32(actor + 20);
    if (Load8(order + 8) == 0 || unit == kNone || Load32(Data(ctx, unit) + 16) != kNone)
        return kGoesOn;
    // Near enough? Somebody in a vehicle can be reached at the vehicle's side
    const double toOwnSide = Single(distance - RadiusOf(ctx, unit));
    if (Single(toOwnSide - RadiusOf(ctx, OutermostCarrier(ctx, Load32(memory + 8)))) < Real(kReach))
    {
        SetToZero(request, kRequestSize);
        Store32(request, h3::native::actions::kMeleeAi);
        Store8(request + 6, 1);
        Copy(request + 8, direction, 8);
        Call(ctx, base, object_submit_action, Load32(actor + 20), request);
    }
    return kGoesOn;
})

// Goes on with the order to throw a grenade: plans the throw, and then waits until it is over.
//   In:  r3 actorHandle: the actor
//        r4 unit: its body
//        r6 memory: what the action remembers: {.., +2 (2 bytes) the ticks that are left}
//        r7 scriptHandle: the script with its orders: {.., +353 (1 byte) the throw is planned, +354 (2 bytes) how to throw, +356 where to}
//   Out: r3 = 2 as long as it goes on, 0 when it is over
// (name unconfirmed)
H3_REPLACE_INT(82566388, script_action_grenade_continue, {
    constexpr uint32_t kScriptSize = 392, kIsPlanned = 353, kHow = 354, kWhereTo = 356, kTicksLeft = 2, kWithoutTest = 2, kGoesOn = 2;
    constexpr uint32_t kTicksToThrow = 2496;  // of an actor: it is about to throw
    const uint32_t scriptHandle = ctx.r7.u32, memory = ctx.r6.u32, unit = ctx.r4.u32, actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, kScriptSize), actor = Actor(ctx, actorHandle);
    if (Load8(script + kIsPlanned) != 0)
    {
        // As long as it is about to throw, or the arm moves, wait another second. After that the order is over at once
        const bool throws = Short(actor + kTicksToThrow) > 0
            || True(Call(ctx, base, unit_does_action, Load32(actor + 20), h3::native::actions::kGrenade));
        Store16(memory + kTicksLeft, throws ? Load16(TlsSlot(ctx, kGameTime) + 4) : 0);
    }
    else if (!True(Call(ctx, base, unit_has_active_stimulus, unit)))
    {
        // The body has nothing else to do now: find out how to throw. If it can't hit from here, it tries again next time
        if (True(Call(ctx, base, actor_plan_grenade, actorHandle, SignedShort(script + kHow), script + kWhereTo, kNone, kNone, kWithoutTest)))
            Store8(script + kIsPlanned, 1);
    }
    return Load16(memory + kTicksLeft) != 0 ? kGoesOn : 0;
})

// Tells whether a unit is still busy with its piece of equipment, for the order of a script.
//   In:  r4 the unit
//   Out: r3 = 2 as long as it goes on, 0 when it is over
// (name unconfirmed)
H3_REPLACE_INT(825664F8, script_action_uses_equipment, {
    const uint32_t unit = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isPlaying = Call(ctx, base, unit_does_action, unit, uint32_t(h3::native::actions::kEquipment));
    return True(isPlaying) ? 2 : 0;
})

// Tells whether an actor still strikes, for the order of a script.
//   In:  r3 the actor
//   Out: r3 = 2 as long as it goes on, 0 when it is over
// (name unconfirmed)
H3_REPLACE_INT(82567668, script_action_is_striking, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isPlaying = Call(ctx, base, unit_does_action, Load32(Actor(ctx, actorHandle) + 20), uint32_t(h3::native::actions::kMeleeAi));
    return True(isPlaying) ? 2 : 0;
})

// Tells whether an actor still smashes something, for the order of a script.
//   In:  r3 the actor
//   Out: r3 = 2 as long as it goes on, 0 when it is over
// (name unconfirmed)
H3_REPLACE_INT(825676C0, script_action_is_smashing, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isPlaying = Call(ctx, base, unit_does_action, Load32(Actor(ctx, actorHandle) + 20), uint32_t(h3::native::actions::kSmash));
    return True(isPlaying) ? 2 : 0;
})

// Is the straight way between two places free? Doors that open by themselves don't count.
//   In:  r3 from: from where
//        r4 to: to where
//        r5 carrier: the actor's body, or the vehicle in which it sits: it isn't in its own way
//        r6 other: something else that doesn't count
//   Out: r3 = 1 if it is free
// (name unconfirmed)
H3_REPLACE_INT(8256E7F0, way_is_free_of_obstacles, {
    constexpr uint32_t kNotThisBit = 4, kMostDoors = 4;
    constexpr uint32_t kPart = 4, kHitPlace = 8, kHitObject = 60, kIsObject = 4;  // of what the line test gives
    constexpr uint32_t kMachineKind = 400, kDoor = 0;                                            // of a machine's tag
    constexpr uint32_t kPower = 360, kBits = 552, kNeverByItself = 1;                            // of a machine
    const uint32_t other = ctx.r6.u32, carrier = ctx.r5.u32, to = ctx.r4.u32, from = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t line = frame.Address(0), behind = frame.Address(16), hit = frame.Address(32);
    // What can be in the way: the same as for things that fly, except for one kind
    Store64(line, Load64(kLineTestFlight));
    Store32(line + 4, Load32(line + 4) & ~kNotThisBit);
    const uint64_t obstacles = Load64(line);
    Store16(hit + 32, kNone);
    uint32_t start = from, ignored = carrier;
    for (uint32_t i = 0; i < kMostDoors; ++i)
    {
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(line + axis, Single(Real(to + axis) - Real(start + axis)));
        if (!True(Call(ctx, base, collision_test_vector, h3::native::Whole{obstacles}, 0u, start, line, ignored, other, kNone, hit)))
            return 1u;
        const double part = Real(hit + kPart);
        if (!(part < Real(kOne)))
            return 1u;
        // Something stands there, but so near to the end that it doesn't matter
        const double x = Single(Real(to) - Real(start)), y = Single(Real(to + 4) - Real(start + 4)), z = Single(Real(to + 8) - Real(start + 8));
        const double rest = Single(Real(kOne) - part);
        if (Single(Single(y * y + Single(x * x + Single(z * z))) * Single(rest * rest)) < Real(kTooShort))
            return 1u;
        // A door that has power and opens by itself? Then look on from there. Everything else is an obstacle
        if (Load32(hit) != kIsObject)
            return 0u;
        const uint32_t object = Load32(hit + kHitObject), entry = ObjectEntry(ctx, object);
        if (Load8(entry + 3) != h3::native::game::object::kMachine)
            return 0u;
        const uint32_t data = Load32(entry + 12);
        if (Load16(TagData(Load32(data)) + kMachineKind) != kDoor || !(Real(data + kPower) > Real(kZero))
            || (Load32(data + kBits) & kNeverByItself) != 0)
            return 0u;
        Copy(behind, hit + kHitPlace, 12);
        start = behind;
        ignored = object;
    }
    return 1u;
})

// Plans the way of an actor that flies: straight if nothing is in the way, otherwise along the flight ways that the level's designers drew.
//   In:  r3 actorHandle: the actor
//        r4 destination: where it wants to go and how: {.., +2 (2 bytes) bits, .., +44 the direction in which it stands at the end, +56 how
//          it arrives, .., +84 what it looks at}
//        r5 from: from where
//        r6 to: to where: {the place, +12 with what it moves, +16 the direction there}
//        r7 position: the firing position at the end, or that there is none
//        r8 known: the points of flight ways that can be reached from there, if they are known already; may be 0
//        r9 ignored: something that is no obstacle
//        r10 way: where to put the way, 204 bytes: {(1 byte each) there is one, +1 it leads right to the end, .., +4 from, +20 to, ..,
//          +62 (1 byte) how many parts, .., +64 the parts, 28 bytes each}
//   Out: r3 = 1 if there is a way
// (name unconfirmed)
H3_REPLACE_INT(8256F510, actor_plan_way, {
    constexpr uint32_t kEndDirection = 44, kHowToArrive = 56, kLooksAt = 84;    // of the destination
    constexpr uint32_t kBacksIntoIt = 3, kMayTurn = 0x10, kTurnsAtTheEnd = 2;   // the first one is a way to arrive, the others are bits
    constexpr uint32_t kWaySize = 204, kIsComplete = 1, kPartCount = 62, kParts = 64, kPartSize = 28;
    constexpr int32_t kMostParts = 4, kMostFailures = 32;
    constexpr uint32_t kFailures = 2012;  // of an actor: how often it has found no way (2 bytes)
    const uint32_t way = ctx.r10.u32, ignored = ctx.r9.u32, known = ctx.r8.u32, position = ctx.r7.u32, to = ctx.r6.u32, from = ctx.r5.u32;
    const uint32_t destination = ctx.r4.u32, actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(ctx.r1.u32 + 52, position);  // where the original keeps it: in the caller's part of the stack
    GuestFrame frame(ctx, base, 448);
    const uint32_t end = frame.Address(0), vector = frame.Address(16), front = frame.Address(32), points = frame.Address(48);
    const uint32_t actor = Actor(ctx, actorHandle), carrier = OutermostCarrier(ctx, Load32(actor + 20));
    Call(ctx, base, memory_fill, way, 0u, kWaySize);
    Copy(end, to, 16);
    // Shall it back into the place? Then it goes to a point first that is 1.5 nearer to what it looks at
    bool comesFromFront = false;
    if (Load32(destination + kHowToArrive) == kBacksIntoIt
        && True(Call(ctx, base, actor_get_direction_to_goal, destination + kLooksAt, actorHandle, 1u, 0u, vector, 0u, 0u)))
    {
        Copy(front, end, 16);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(front + axis, Single(Real(vector + axis) * Real(kAhead) + Real(end + axis)));
        // Instead of that some can turn when they are there
        const uint32_t bits = Load16(destination + 2);
        comesFromFront = (bits & kMayTurn) == 0;
        if (!comesFromFront)
        {
            Store16(destination + 2, bits | kTurnsAtTheEnd);
            Copy(destination + kEndDirection, to + 16, 12);
        }
    }
    Call(ctx, base, ai_point_get_world_position, end, vector);
    // The way: from where to where
    Copy(way + 4, from, 12);
    Store16(way + 16, kNone);
    Store16(way + 18, kNone);
    Copy(way + 20, end, 16);
    Copy(way + 36, kZeroVector, 12);
    Store32(way + 48, Load32(kUsualPathSettings));
    StoreFloat(way + 52, Real(kZero));
    Store8(way + 63, 0);
    // A part of it: {(2 bytes each) -1, its kind, -1, -1, -1, -1, +12 the place at its end, and with what that moves}
    const auto SetPart = [&](uint32_t part, uint32_t place) {
        for (const uint32_t at : {0u, 4u, 6u, 8u, 10u})
            Store16(part + at, kNone);
        Copy(part + 12, place, 16);
    };
    const auto LastPart = [&] { return way + kParts + uint32_t(Byte(way + kPartCount) - 1) * kPartSize; };
    uint32_t isFound = 0;
    if (True(Call(ctx, base, way_is_free_of_obstacles, from, vector, carrier, ignored)))
    {
        // Nothing in between: one part is enough
        SetPart(way + kParts, end);
        Store8(way + kPartCount, 1);
        Store8(way + kIsComplete, 1);
        isFound = 1;
    }
    else if (position != Load32(kNoPosition) && (position & 0x8000) == 0 && position != Load32(kAnyPosition))
    {
        // Look for a way along the lines of the area to which the position belongs
        uint32_t reached = known;
        if (reached == 0)
        {
            reached = points;
            Store16(reached + 240, 0);
            const uint32_t entry = Call(ctx, base, firing_position_get, position);
            Call(ctx, base, flight_way_points_collect, reached, position & 0xFFFF, uint32_t(Load16(entry + 20)));
        }
        isFound = Call(ctx, base, path_make_along_lines, from, carrier, position, reached, way);
        // The last part ends at the position. Let it end where the actor really wants to go
        if (True(isFound) && Load8(way + kIsComplete) != 0 && Byte(way + kPartCount) > 0)
            SetPart(LastPart(), end);
    }
    if (True(isFound) && Load8(way + kIsComplete) != 0 && comesFromFront)
    {
        // Put the point in front of the place before the last part. If there is no room for that, the way ends at this point
        const uint32_t last = LastPart();
        if (const uint32_t count = Load8(way + kPartCount); int8_t(count) < kMostParts)
        {
            Copy(last + kPartSize, last, kPartSize);
            Store8(way + kPartCount, count + 1);
        }
        else
            Store8(way + kIsComplete, 0);
        SetPart(last, front);
        Store16(last + 2, 0);
    }
    Store8(way, isFound);
    // Count how often there was no way. After 32 times it begins anew
    if (!True(isFound))
    {
        const int32_t failures = int16_t(Load16(actor + kFailures) + 1);
        Store16(actor + kFailures, failures > kMostFailures ? 0u : uint32_t(failures));
    }
    return uint32_t(Load8(way));
})
