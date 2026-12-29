// Functions for actors that eject parasites, panic blindly, come out of the ground, and for the sudden rushes of guardians.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "ai/what_actors_know.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A9460, ai_iterator_next);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820B3180, object_root_is_settled);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820C2288, actor_test_danger);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82319108, scenario_object_find_by_id);
H3_GAME_FUNCTION(8232CB90, panic_choose_direction);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(825002B8, ai_place_from_object);
H3_GAME_FUNCTION(82502650, actor_destroy);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(82569C60, actor_eject_parasite);
H3_GAME_FUNCTION(8256FF70, actor_try_throwing_grenade);
H3_GAME_FUNCTION(82571390, actor_can_guardian_surge);
H3_GAME_FUNCTION(82571448, actor_is_surging);

namespace
{
    namespace actions = h3::native::actions;
    namespace behaviors = h3::native::behaviors;
    namespace motor_states = h3::native::motor_states;
    using namespace h3::native::ai::knowledge;
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::ForgetDestination;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kSameWay = 0x82000938;  // 0.97: how well two directions must fit
    constexpr uint32_t kWidestTurn = 0x82000A90;  // 1.5707964: the widest angle if the vehicle names none
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 0.000015259022: makes a random number of 16 bits a part of 1
    constexpr uint32_t kSmallest = 0x82022024;  // -the largest number: -the largest number: a very large negative number
    constexpr uint32_t kEnoughUncover = 0x82022514;  // 0.6: more than this part of the group must look for the enemy
    constexpr uint32_t kDangerTime = 0x82022518;  // 0.3: how far ahead a danger counts
    constexpr uint32_t kFive = 0x82024264;  // 5.0: seconds, or a distance
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kFarthestSwarm = 0x82024448;  // 25.0: a swarm must be nearer than this, squared
    constexpr uint32_t kFastestTurn = 0x820249C8;  // 6.2831855: the fastest turn if the vehicle names none
    constexpr uint32_t kDegreesToTurn = 0x82024FD4;  // 0.017453292: makes degrees the angle that is used
    constexpr uint32_t kUncoverSeconds = 0x82026484;  // 1.5: how many seconds to wait
    constexpr uint32_t kEighthTurn = 0x82029244;  // 0.7853982: the angle between two directions
    constexpr uint32_t kWayFactor = 0x8203385C;  // 0.2: how much a long free way counts
    constexpr uint32_t kUp = 0x8203AAE4;  // the usual direction up
    constexpr uint32_t kNothing = 0x8272D274;  // the handle of nothing

    // In an actor: whether it wants to move, with which set of animations (a string's number), and where to; then where it stands
    constexpr uint32_t kWantsToMove = 1568, kMovesLike = 1572, kMovesTo = 1576, kForward = 940, kEyes = 856;

    // Goes in a direction, with one of the character's sets of animations
    void MoveLike(uint32_t actor, uint32_t animations, uint32_t direction)
    {
        Store8(actor + kWantsToMove, 1);
        Store32(actor + kMovesLike, animations);
        Copy(actor + kMovesTo, direction, 12);
    }

    // Keeps a number between -limit and limit
    double Within(double number, double limit)
    {
        const double lowest = -limit, raised = number > lowest ? number : lowest;
        return raised < limit ? raised : limit;
    }

    // The numbers that a character has for guardians {how long a surge lasts, .., +8 how near an enemy may come, ..}, or 0. If it has none, the
    // character that it was made from may have them
    uint32_t GuardianNumbers(uint32_t character)
    {
        constexpr uint32_t kCount = 336, kNumbers = 340, kParent = 16;
        for (; character != kNone; character = Load32(TagData(character) + kParent))
            if (int32_t(Load32(TagData(character) + kCount)) > 0)
                return Load32(TagData(character) + kNumbers);
        return 0;
    }
}

// An actor remembers a thing in its way for some seconds. There is room for three; the one with the least time left makes room.
//   In:  r3 actorHandle: the actor {.., +1028 three things, 8 bytes each {which object, +4 (2 bytes) how many ticks are left, +6 (2 bytes)
//          marks: 1 only for a short time, 2 in use}}
//        r4 obstacle: the thing
//        r6 isShort: 1 = only for a short time
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82567F30, actor_remember_obstacle, {
    const uint32_t actorHandle = ctx.r3.u32, obstacle = ctx.r4.u32, isShort = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kThings = 1028, kCount = 3, kIsShort = 1, kIsUsed = 2;
    const uint32_t actor = Actor(ctx, actorHandle);
    uint32_t found = 0;
    int32_t leastTime = 0x7FFF;
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t thing = actor + kThings + i * 8;
        // It is known already: begin its time again
        if (Load32(thing) == obstacle)
        {
            found = thing;
            break;
        }
        if ((Load16(thing + 6) & kIsUsed) == 0 && leastTime >= 0)
        {
            // A free place is better than any other
            found = thing;
            leastTime = -1;
        }
        else if (Short(thing + 4) < leastTime)
        {
            found = thing;
            leastTime = Short(thing + 4);
        }
    }
    if (found == 0)
        return actor;
    // Write it down. It is only a question of how long: three seconds or five
    Store32(found, obstacle);
    Store16(found + 4, Ticks(ctx, Real(True(isShort) ? kThree : kFive)));
    Store16(found + 6, True(isShort) ? kIsShort | kIsUsed : kIsUsed);
    return actor;
})

// Begins to eject a parasite, after a time by chance.
//   In:  r4 state: the behavior's state: {.., +36 time left}
//   Out: r3 = 1
H3_REPLACE_INT(82569BB8, behavior_eject_parasite_begin, {
    const uint32_t state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Between 2 and 4 seconds
    const double random = double(NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16);
    Store16(state + 36, Ticks(ctx, Single(Single(Single(random) * Real(kPerRandomStep) + Real(kOne)) * Real(kTwo))));
    return 1;
})

// Makes the parasite that leaves the body of an actor, and gives it to the nearest swarm if it belongs to one.
//   In:  r3 actorHandle: the actor
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82569C60, actor_eject_parasite, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    constexpr uint32_t kParasite = 1144, kInfectionFront = 592, kIsSwarm = 1, kPlaceOfMarker = 96;
    const uint32_t actor = Actor(ctx, actorHandle), unit = Load32(actor + 20);
    const uint32_t parasite = Load32(TagData(Load32(Data(ctx, unit))) + kParasite);
    // Not every body carries one
    if (parasite == kNone)
        return actorHandle;
    const uint32_t general = Call(ctx, base, character_get_general_properties, parasite);
    // Where does it come out? At the marker that the body has for it, or else in its middle
    const uint32_t place = frame.Address(0), marker = frame.Address(48), search = frame.Address(16);
    const uint32_t count = Call(ctx, base, object_markers_get, unit, kInfectionFront, marker, 1u, 0u);
    Copy(place, int16_t(count) > 0 ? marker + kPlaceOfMarker : actor + 844, 12);
    // Small parasites live in swarms: take the nearest swarm that isn't farther away than 5
    uint32_t nearestSwarm = kNone;
    if (general != 0 && (Load32(general) & kIsSwarm) != 0)
    {
        double nearest = Real(kFarthestSwarm);
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        {
            BeginTableSearch(search + 4, TlsSlot(ctx, tls::kSwarms));
            Store32(search + 16, kNone);
        }
        while (const uint32_t swarm = Call(ctx, base, ai_iterator_next, search))
        {
            const double x = Single(Real(place) - Real(swarm + 8)), y = Single(Real(place + 4) - Real(swarm + 12));
            const double z = Single(Real(place + 8) - Real(swarm + 16));
            const double distanceSquared = Single(y * y + Single(x * x + Single(z * z)));
            if (distanceSquared < nearest)
            {
                nearestSwarm = Load32(search + 16);
                nearest = distanceSquared;
            }
        }
    }
    return Call(ctx, base, ai_place_from_object, Load32(actor + 20), nearestSwarm, parasite, 1u, 2u, place);
})

// Tells whether an actor still waits to eject its parasite; when the time is over, it does so and is deleted.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82569E00, behavior_eject_parasite_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t timeLeft = Load16(state + 36) - 1;
    Store16(state + 36, timeLeft);
    if (int16_t(timeLeft) > 0)
        return behaviors::kGoOn;
    // Now: the parasite comes out, and the body that carried it is gone
    Call(ctx, base, actor_eject_parasite, actorHandle);
    Call(ctx, base, actor_destroy, actorHandle, 1u, 1u);
    return behaviors::kIsOver;
})

// What an actor does each moment while it ejects its parasite: it walks ahead, as on patrol.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82569E60, behavior_eject_parasite_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    constexpr uint32_t kPatrol = 137;  // the set of animations "patrol"
    const uint32_t actor = Actor(ctx, actorHandle);
    MoveLike(actor, kPatrol, actor + kForward);
    return ctx.r3.u32;
})

// Makes a list of all machines, crates and Scarabs that the map places, with the objects that were made for them.
//   In:  r3 scenario: the map
//        r5 list: where to put it, 68 bytes each, at most 4000
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8256A108, object_places_collect, {
    const uint32_t scenario = ctx.r3.u32, list = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kSize = 68, kMost = 4000, kIdInMap = 148, kRoom = 28, kItsHandle = 20;
    struct Kind
    {
        uint32_t inMap, number, type;  // where the map has them; the kind in the list; the type of the objects
    };
    constexpr Kind kKinds[] = { { 320, 2, 7 }, { 1512, 3, 10 }, { 416, 4, 12 } };  // machines, crates, giants
    const uint32_t numberAt = frame.Address(0), search = frame.Address(16);
    const double smallest = Real(kSmallest), largest = Real(kLargest);
    int32_t count = 0;
    for (const auto& [inMap, kind, type] : kKinds)
    {
        // An entry for each: {(2 bytes) which kind, +2 (2 bytes) 3, +4 (byte) its object is in a room of the level, +6 (2 bytes) its number,
        // +10 .., +12 its object, +16 .., +28 from where to where it reaches: x, y and z}
        const int32_t first = count;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + inMap)) && count < int32_t(kMost); ++i, ++count)
        {
            const uint32_t entry = list + uint32_t(count) * kSize;
            SetToZero(entry + 52, 16);
            Store16(entry, kind);
            Store16(entry + 2, 3);
            Store8(entry + 4, 0);
            Store16(entry + 6, i);
            Store16(entry + 10, 0);
            for (const uint32_t none : {12u, 16u, 20u, 56u})
                Store32(entry + none, kNone);
            Store8(entry + 24, 0);
            // It reaches nowhere yet: the first place that is added makes both ends right
            for (const uint32_t axis : {28u, 36u, 44u})
            {
                StoreFloat(entry + axis, largest);
                StoreFloat(entry + axis + 4, smallest);
            }
        }
        // Which objects were made for them?
        BeginObjectSearch(search, 1u << type);
        while (True(Call(ctx, base, object_iterator_next, search)))
        {
            // The list is full (not looked at for the first kind)
            if (inMap != kKinds[0].inMap && count >= int32_t(kMost))
                break;
            const uint32_t object = Load32(search);
            Store32(numberAt, kNone);
            if (Call(ctx, base, scenario_object_find_by_id, object + kIdInMap, Load32(kScenario), numberAt) == 0)
                continue;
            const int32_t index = int16_t(first + Load32(numberAt));
            if (index >= count)
                continue;
            const uint32_t entry = list + uint32_t(index) * kSize;
            Store32(entry + 12, Load32(search + kItsHandle));
            Store8(entry + 4, Load8(object + kRoom) != 0xFF ? 1 : 0);
        }
    }
    return uint32_t(count);
})

// Works out where an actor in a vehicle aims: turned a little to the side to which it drives, but not faster than the vehicle allows.
//   In:  r3 actorHandle: the actor
//        r4 vehicle: its vehicle
//        r6 forward: the direction ahead
//        r7 wanted: the direction to which it wants to drive
//        r8 aimAt: where to put the direction to aim at
//   Out: r3 = the direction ahead
// (name unconfirmed)
H3_REPLACE_INT(8256E2B8, actor_get_vehicle_aim_on_turn, {
    const uint32_t actorHandle = ctx.r3.u32, vehicle = ctx.r4.u32, forward = ctx.r6.u32, wanted = ctx.r7.u32, aimAt = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // In an actor: how far its vehicle turns now, and how far next
    constexpr uint32_t kTurn = 2140, kNextTurn = 2148;
    // How the character drives: {.., +64 the widest angle in degrees, +68 how fast it may change (degrees in a tick), +72 turn so much more}
    const uint32_t driving = Call(ctx, base, actor_get_vehicle_properties, actorHandle, Load32(Data(ctx, vehicle)));
    const uint32_t actor = Actor(ctx, actorHandle);
    const double none = Real(kZero);
    const auto Angle = [&](uint32_t degreesAt, uint32_t usual) {
        return Real(degreesAt) > none ? Single(Real(degreesAt) * Real(kDegreesToTurn)) : Real(usual);
    };
    // How far must it turn?
    Call(ctx, base, vector2d_angle_between, forward, wanted);
    double turn = ctx.f1.f64;
    if (Real(driving + 72) > none)
        turn = Single(Real(driving + 72) * turn);
    // Not farther than the vehicle can, and not all at once
    turn = Within(turn, Angle(driving + 64, kWidestTurn));
    const double before = Real(actor + kTurn);
    const double angle = Single(before + Within(Single(turn - before), Angle(driving + 68, kFastestTurn)));
    const double x = Real(forward), y = Real(forward + 4);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    StoreFloat(actor + kNextTurn, angle);
    // Turn the direction ahead around the direction up. This is the general way for any axis; as this one is 0, 0, 1, much of it is just zero
    const double along = Single(Single(Single(x * none) + Single(y * none)) * Single(Real(kOne) - cosine)), nothing = Single(along * none);
    StoreFloat(aimAt + 8, -Single(Single(Single(x * none) - Single(y * none)) * sine - Single(cosine * none + along)));
    StoreFloat(aimAt, -Single(y * sine - Single(cosine * x + nothing)));
    StoreFloat(aimAt + 4, -Single(-x * sine - Single(cosine * y + nothing)));
    return forward;
})

// Tells how much an actor wants to panic blindly.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if it has a body, otherwise 0
H3_REPLACE_INT(8256FA20, behavior_blind_panic_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    if (Load32(Actor(ctx, actorHandle) + 20) != kNone)
        return 3;
    return 0;
})

// Begins to panic blindly: the actor runs for ten seconds where the way is free, best ahead.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left, .., +40 the direction}
//   Out: r3 = 1 if it has a body
H3_REPLACE_INT(8256FA58, behavior_blind_panic_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    constexpr uint32_t kSeconds = 10, kDirection = 40, kDirections = 8, kGround = 932, kSector = 936, kAlertness = 1218, kPanics = 4;
    constexpr uint32_t kFreeWay = 24;  // in the result of the test: how far the way is free
    const uint32_t actor = Actor(ctx, actorHandle), direction = state + kDirection;
    if (Load32(actor + 20) == kNone)
        return 0;
    Store16(state + 36, SignedShort(TlsSlot(ctx, kGameTime) + 4) * kSeconds);
    Copy(direction, actor + kForward, 12);
    StoreFloat(direction + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize, direction);
    if (!(ctx.f1.f64 > Real(kZero)))
        return 0;
    if (True(Call(ctx, base, object_root_is_settled, Load32(actor + 20))))
    {
        // Does the AI know this place? Then it can see which ways are free
        Call(ctx, base, actor_update_own_location, actorHandle);
        if (True(Call(ctx, base, pathfinding_sector_reference_valid, actor + kSector)))
        {
            const uint32_t way = frame.Address(8), bestWay = frame.Address(24), result = frame.Address(48);
            Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(actor + kGround)), actor + kForward, way);
            const uint32_t ahead[] = {Load32(way), Load32(way + 4), Load32(way + 8)};
            const double x = Real(way), y = Real(way + 4), z = Real(way + 8);
            double best = Real(kZero);
            bool isFound = false;
            // Try eight directions all around
            for (uint32_t i = 0; i < kDirections; ++i)
            {
                for (uint32_t k = 0; k < 3; ++k)
                    Store32(way + k * 4, ahead[k]);
                const double angle = Single(double(i) * Real(kEighthTurn));
                ctx.f1.f64 = angle;
                Call(ctx, base, math_cosine);
                const double cosine = ctx.f1.f64;
                ctx.f1.f64 = angle;
                Call(ctx, base, math_sine);
                ctx.f1.f64 = Single(ctx.f1.f64);
                ctx.f2.f64 = Single(cosine);
                Call(ctx, base, vector3d_rotate_about_axis, way, kUp);
                // How far is this way free, up to 5?
                ctx.f1.f64 = Real(kFive);
                Call(ctx, base, ai_sector_path_test, actor + 920, Load32(actor + kSector), Load32(kUsualPathSettings), way, 0u, 0u, result);
                // 2 if it is straight ahead, 0 if it goes back; times how far it is free
                const double fit = Single(Real(way) * x + Single(y * Real(way + 4) + Single(z * Real(way + 8))));
                const double worth = Single(Single(fit + Real(kOne)) * Single(Real(result + kFreeWay) * Real(kWayFactor)));
                if (worth > best)
                {
                    Copy(bestWay, way, 12);
                    best = worth;
                    isFound = true;
                }
            }
            if (isFound)
                Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(actor + kGround)), bestWay, direction);
        }
    }
    Call(ctx, base, panic_choose_direction, Load32(actor + 20));
    // The body must show that it panics, unless it does so already
    const uint32_t unit = Load32(Actor(ctx, actorHandle) + 20);
    if (unit == kNone || Load8(ObjectEntry(ctx, unit) + 3) != 0 || Load8(Data(ctx, unit) + kAlertness) != kPanics)
        Call(ctx, base, actor_tell_unit_alertness, actorHandle);
    return 1;
})

// Ends panicking blindly.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(8256FCF0, behavior_blind_panic_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t data = Data(ctx, Load32(Actor(ctx, actorHandle) + 20));
    Store32(data + 372, Load32(data + 372) & 0xFFEFFFFF);
    return ctx.r3.u32;
})

// Tells whether an actor still panics; it ends soon when nothing sticks to its body any more.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(8256FD38, behavior_blind_panic_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFirstChild = 12, kNextChild = 8, kKind = 154, kProjectile = 5;
    const uint32_t timeLeft = Load16(state + 36) - 1;
    Store16(state + 36, timeLeft);
    if (int16_t(timeLeft) <= 0)
        return behaviors::kIsOver;
    // It takes at least half a second more to calm down
    const uint32_t halfSecond = Ticks(ctx, Real(kHalf)), unit = Load32(Actor(ctx, actorHandle) + 20);
    if (int16_t(timeLeft) <= int32_t(halfSecond) || unit == kNone)
        return behaviors::kGoOn;
    // Does something stick to its body, such as a plasma grenade? Then it goes on
    for (uint32_t child = Load32(Data(ctx, unit) + kFirstChild); child != kNone; child = Load32(Data(ctx, child) + kNextChild))
        if (Load8(Data(ctx, child) + kKind) == kProjectile)
            return behaviors::kGoOn;
    Store16(state + 36, halfSecond);
    return behaviors::kGoOn;
})

// What an actor does each moment while it panics: it runs in its direction.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +40 the direction}
H3_REPLACE_INT(8256FE58, behavior_blind_panic_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kFlee = 145;  // the set of animations "flee"
    MoveLike(Actor(ctx, actorHandle), kFlee, state + 40);
    return ctx.r3.u32;
})

// Lets an actor throw a grenade if its body looks in the right direction for it.
//   In:  r3 actorHandle: the actor
//   Out: r3 = whether it throws one
// (name unconfirmed)
H3_REPLACE_INT(825701B8, actor_try_grenade_while_moving, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kThrow = 2504, kGroundOfThrow = 2520, kIsSure = 0x400000, kHowBits = 21, kAims = 424, kSpeed = 260, kOwnUp = 108;
    const uint32_t actor = Actor(ctx, actorHandle), unit = Load32(actor + 20), data = Data(ctx, unit);
    if (True(Call(ctx, base, unit_has_active_stimulus, unit)) || Real(data + kSpeed) != Real(kZero))
        return 0;
    const uint32_t bits = Load32(actor + 1720), aim = frame.Address(0), target = frame.Address(16);
    if ((bits & kIsSure) == 0)
    {
        // Does the body aim to the target? Up and down don't count, so both directions are laid flat first
        Call(ctx, base, ai_point_get_world_position, actor + kThrow, target);
        // What is up? On a wall or in a long jump it is the body's own up
        const uint32_t body = Data(ctx, Load32(actor + 20)), motor = Load32(SignedShort(body + 358) + body);
        const uint32_t up = motor == motor_states::kClimb || motor == motor_states::kLeap ? data + kOwnUp : kUp;
        const double upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
        const auto LayFlat = [&](uint32_t to, double x, double y, double z) {
            const double sideX = Single(upY * z - Single(upZ * y));
            const double sideY = Single(upZ * x - Single(upX * z));
            const double sideZ = Single(upX * y - Single(upY * x));
            StoreFloat(to, Single(upZ * sideY - Single(upY * sideZ)));
            StoreFloat(to + 4, Single(upX * sideZ - Single(upZ * sideX)));
            StoreFloat(to + 8, Single(upY * sideX - Single(upX * sideY)));
        };
        LayFlat(target, Single(Real(target) - Real(actor + kEyes)), Single(Real(target + 4) - Real(actor + kEyes + 4)),
            Single(Real(target + 8) - Real(actor + kEyes + 8)));
        LayFlat(aim, Real(data + kAims), Real(data + kAims + 4), Real(data + kAims + 8));
        for (const uint32_t direction : {aim, target})
        {
            Call(ctx, base, vector3d_normalize, direction);
            if (!(ctx.f1.f64 > Real(kZero)))
                return 0;
        }
        if (!(Single(Real(aim) * Real(target) + Single(Real(aim + 8) * Real(target + 8) + Single(Real(aim + 4) * Real(target + 4))))
              > Real(kSameWay)))
            return 0;
    }
    // The two bits say how to throw: 1 there was a plan, 2 it is sure
    return Call(ctx, base, actor_try_throwing_grenade, actorHandle, actor + kThrow, Load32(actor + kGroundOfThrow), bits >> kHowBits & 3);
})

// Tells how much a drone wants to come out of the ground: when more than six of ten in its group look for the enemy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if so, otherwise 0
H3_REPLACE_INT(82570408, behavior_bugger_ground_uncover_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kItsGroup = 108, kFirst = 32, kNext = 112, kKind = 4;
    const uint32_t actor = Actor(ctx, actorHandle), group = Load32(actor + kItsGroup);
    if (group == kNone)
        return 0;
    // Count those of the same kind in its group
    int32_t searching = 0, all = 0;
    for (uint32_t member = Load32(TlsElement(ctx, kActorSquads, group, 264) + kFirst); member != kNone;)
    {
        const uint32_t other = Actor(ctx, member), next = Load32(other + kNext);
        if (Load16(other + kKind) == Load16(actor + kKind))
        {
            ++all;
            if (int16_t(Call(ctx, base, actor_find_behavior_depth, member, behaviors::kPresearch)) != -1)
                ++searching;
        }
        member = next;
    }
    // Then the drones come out, too, because the others will find somebody
    return Single(Single(double(searching)) / Single(double(all))) > Real(kEnoughUncover) ? 3 : 0;
})

// Begins to come out of the ground. If others of the group are already doing so, it is as far as the one that is farthest.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +38 how long it goes on already}
//   Out: r3 = 1 if it belongs to a group
H3_REPLACE_INT(82570508, behavior_bugger_ground_uncover_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kItsGroup = 108, kFirst = 32, kNext = 112, kDepth = 644, kStates = 628, kTime = 38;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + kItsGroup) == kNone)
        return 0;
    // So they all come out at the same moment
    Store16(state + kTime, 0);
    for (uint32_t member = Load32(TlsElement(ctx, kActorSquads, Load32(actor + kItsGroup), 264) + kFirst); member != kNone;)
    {
        const uint32_t other = Actor(ctx, member), next = Load32(other + kNext);
        if (other != actor)
        {
            const int32_t depth = int16_t(Call(ctx, base, actor_find_behavior_depth, member, behaviors::kBuggerGroundUncover));
            if (depth >= 0 && depth <= Short(other + kDepth))
            {
                // What the other one remembers about this behavior
                const uint32_t itsState = depth < 8 ? other + SignedShort(other + kStates + uint32_t(depth) * 2) + 116 : 0;
                if (Short(itsState + kTime) > Short(state + kTime))
                    Store16(state + kTime, Load16(itsState + kTime));
            }
        }
        member = next;
    }
    return 1;
})

// Tells whether a drone still comes out of the ground: it takes one and a half seconds.
//   In:  r4 state: the behavior's state: {.., +38 how long it goes on already}
//   Out: r3 = -2 if so, otherwise -3
H3_REPLACE_INT(82570610, behavior_bugger_ground_uncover_check, {
    const uint32_t state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIsDone = 0xFFFFFFFD;  // it is over, and it was successful
    const uint32_t time = Load16(state + 38) + 1;
    Store16(state + 38, time);
    return int16_t(time) <= int32_t(Ticks(ctx, Real(kUncoverSeconds))) ? behaviors::kGoOn : kIsDone;
})

// Ends scattering: the swarm comes together again.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82570728, behavior_scatter_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t swarm = Load32(Actor(ctx, actorHandle) + 24);
    if (swarm == kNone)
        return ctx.r3.u32;
    Store16(TlsElement(ctx, tls::kSwarms, swarm, 52) + 28, 0);
    return ctx.r3.u32;
})

// Tells how much an actor wants to do something that needs an enemy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if it has one, otherwise 0
// (name unconfirmed)
H3_REPLACE_INT(82570968, actor_wants_with_enemy, {
    const uint32_t actorHandle = ctx.r3.u32;
    if (Load32(Actor(ctx, actorHandle) + 1196) == kNone)
        return 0;
    return 3;
})

// Tells whether the body of an actor makes a sudden rush, or goes through a wall.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82571448, actor_is_surging, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t unit = Load32(Actor(ctx, actorHandle) + 20);
    for (const uint32_t action : {uint32_t(actions::kSurge), uint32_t(actions::kPhase)})
        if (True(Call(ctx, base, unit_does_action, unit, action)))
            return 1;
    return 0;
})

// Lets a guardian rush away if its enemy is too near.
//   In:  r3 actorHandle: the actor
//   Out: r3 = the number of the behavior, or -1
H3_REPLACE_INT(825714C0, impulse_guardian_proximity_surge, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorHandle), enemy = Load32(actor + kEnemyKnown);
    // Not without an enemy, not so soon after the last time, and not while it does so
    if (enemy == kNone || !True(Call(ctx, base, actor_can_guardian_surge, actorHandle)) || True(Call(ctx, base, actor_is_surging, actorHandle)))
        return kNone;
    // How near may the enemy come? 2 if its character says nothing
    const uint32_t guardian = GuardianNumbers(Load32(actor + 92));
    const double nearest = guardian != 0 && Real(guardian + 8) > Real(kZero) ? Real(guardian + 8) : Real(kTwo);
    const uint32_t known = Known(ctx, enemy);
    const bool isSeen = int8_t(Load8(known + 30)) >> 4 >= 2;  // the upper half of the byte: how well it sees them
    return Real(known + kDistance) < nearest && isSeen ? behaviors::kGuardianSurge : kNone;
})

// Lets a guardian rush away if it can't get anywhere from here.
//   In:  r3 actorHandle: the actor {.., +2054 (2 bytes) how often it failed to get somewhere}
//   Out: r3 = the number of the behavior, or -1
H3_REPLACE_INT(825715D0, impulse_guardian_isolation_surge, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kFailures = 2054;
    if (Short(Actor(ctx, actorHandle) + kFailures) <= 2)
        return kNone;
    return !True(Call(ctx, base, actor_is_surging, actorHandle)) ? behaviors::kGuardianSurge : kNone;
})

// Lets a guardian rush away from a danger; for a smaller one it only gives up its place.
//   In:  r3 actorHandle: the actor
//   Out: r3 = the number of the behavior, or -1
H3_REPLACE_INT(82571638, impulse_guardian_danger_surge, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, actor_can_guardian_surge, actorHandle)) || True(Call(ctx, base, actor_is_surging, actorHandle)))
        return kNone;
    // Is there a danger in the next moments, and for what?
    const uint32_t isInDanger = frame.Address(0), goalIs = frame.Address(1), wayIs = frame.Address(2);
    ctx.f1.f64 = Real(kDangerTime);
    if (!True(Call(ctx, base, actor_test_danger, actorHandle, 0u, goalIs, isInDanger, wayIs, 0u, 0u)))
        return kNone;
    if (Load8(isInDanger) != 0)
        return behaviors::kGuardianSurge;
    // It is only dangerous there where it wants to go: it goes somewhere else, and remembers not to choose that place again
    if (Load8(goalIs) != 0 || Load8(wayIs) != 0)
    {
        const uint32_t actor = Actor(ctx, actorHandle), goal = Load32(actor + 1488);
        ForgetDestination(ctx, base, actor);
        if (goal != Load32(kNothing))
            Call(ctx, base, actor_recent_value_add, actorHandle, goal, 0u);
    }
    return kNone;
})

// Begins a sudden rush of a guardian.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 (byte) 1 = the place was chosen}
//   Out: r3 = 1 if it is possible
H3_REPLACE_INT(82571740, behavior_guardian_surge_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kLastSurge = 760, kHasPlace = 0x2000000, kSecondsOfSurge = 20;
    const uint32_t actor = Actor(ctx, actorHandle), guardian = GuardianNumbers(Load32(actor + 92));
    // Tell the body to begin: {what to do, +4 (byte) .., +20 how many seconds}
    const uint32_t order = frame.Address(0);
    SetToZero(order, 52);
    Store32(order, actions::kSurge);
    StoreFloat(order + kSecondsOfSurge, Real(guardian != 0 ? guardian : kOne));
    if (!True(Call(ctx, base, object_submit_action, Load32(actor + 20), order)))
        return 0;
    // It gives up where it wanted to go; the new place is chosen while it rushes
    ForgetDestination(ctx, base, Actor(ctx, actorHandle));
    Call(ctx, base, actor_take_firing_position, actorHandle, Load32(kNothing));
    Store32(actor + 1720, Load32(actor + 1720) & ~kHasPlace);
    Store8(state + 36, 0);
    Store32(actor + kLastSurge, Now(ctx));
    return 1;
})

// Tells whether a guardian still makes its sudden rush.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 (byte) 1 = the place was chosen}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82571890, behavior_guardian_surge_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return Load8(state + 36) != 0 && !True(Call(ctx, base, actor_is_surging, actorHandle)) ? behaviors::kIsOver : behaviors::kGoOn;
})
