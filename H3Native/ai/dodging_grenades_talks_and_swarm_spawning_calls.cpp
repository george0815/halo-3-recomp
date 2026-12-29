// Functions of the AI: noticing and dodging danger, throwing grenades, answers in talks, spawning swarms, and crossing between parts of
// the map.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "types/speech_names.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AD658, ai_globals_get_global_dialogue);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820C09B8, projectile_plan_shot);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8223DCF8, sound_choose_variant);
H3_GAME_FUNCTION(82352538, sound_get_duration_ticks);
H3_GAME_FUNCTION(823550D8, unit_get_animation_movement);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(824F8BD8, actor_arc_is_free);
H3_GAME_FUNCTION(824FAD58, user_record_find);
H3_GAME_FUNCTION(82516228, actor_test_way);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(8251D1E8, actor_try_grenade_arc);
H3_GAME_FUNCTION(8251DA98, place_is_free_of_friends);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251F900, speech_try_rule);
H3_GAME_FUNCTION(82520130, speech_find_rules);
H3_GAME_FUNCTION(825205D0, speech_say_and_start_timer);
H3_GAME_FUNCTION(82523068, vocalization_timers_get_for_team);
H3_GAME_FUNCTION(825230C8, weighted_entry_pick);
H3_GAME_FUNCTION(82523A68, speech_add_line);
H3_GAME_FUNCTION(8254A6E8, actor_place_initialize);
H3_GAME_FUNCTION(82564E60, actor_say);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace names = h3::native::names;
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
    constexpr uint32_t kNearlyBehind = 0x82000930;  // -0.70710677: how far behind an actor something must be
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 0.000015259022: makes a random number of 16 bits a part of 1
    constexpr uint32_t kInFront = 0x82022160;  // 0.8660254: how much in front of the actor the direction must be
    constexpr uint32_t kLineEnd = 0x82022B14;  // 0.75: how much of a line others wait for before they speak
    constexpr uint32_t kHowFar = 0x82022DBC;  // 0.1: how far to look
    constexpr uint32_t kSeconds1 = 0x820242D4;  // 3.0: a number of seconds
    constexpr uint32_t kSeconds2 = 0x820242D8;  // 2.0: a number of seconds
    constexpr uint32_t kMinusHalf = 0x820254E4;  // -0.5: far behind
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0: turns a direction around
    constexpr uint32_t kLittleMore = 0x820334A8;  // 0.01: makes the throw a little stronger
    constexpr uint32_t kLittle = 0x8203385C;  // 0.2: a distance or a time that is used here
    constexpr uint32_t kAnswerSeconds = 0x82033BC0;  // 0.25: how long an answer has time
    constexpr uint32_t kZeroY = 0x8203AA94;  // the second part of an empty place
    constexpr uint32_t kZeroZ = 0x8203AA98;  // its third part
    constexpr uint32_t kUpAxis = 0x8203AAE4;  // the direction upwards
    constexpr uint32_t kNothingYet = 0x8273A1C0;  // -0.1: less than any side can get
}

// An actor notices something dangerous: it cries out and makes a gesture, forwards or backwards.
//   In:  r3 actorHandle: the actor
//        r4 degree: how dangerous
//        r5 prop: what it is
//        r6 direction: where it comes from; may be 0
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82513B38, actor_notice_danger, {
    const uint32_t actorHandle = ctx.r3.u32, degree = ctx.r4.u32, prop = ctx.r5.u32, direction = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (int16_t(degree) <= Short(actor + 1308))
        return actorHandle;
    // It remembers only the greatest danger
    Store16(actor + 1308, degree);
    Store32(actor + 1312, prop);
    // Nothing that one would cry out for
    if (int16_t(degree) < 1)
        return actorHandle;
    const uint32_t thing = prop != kNone ? Load32(TlsElement(ctx, kProps, prop, 60) + 16) : kNone;
    // Line 19 can't be said again at once
    Call(ctx, base, actor_key_slot_set, actorHandle, 0u, 1u, 3u);
    const uint32_t said = Call(ctx, base, actor_say, actorHandle, 19u, thing);
    if (direction == 0)
        return said;
    const uint32_t unit = Load32(actor + 20);
    if (unit == kNone)
        return unit;
    // Its body does something else already?
    const uint32_t hasActiveStimulus = Call(ctx, base, unit_has_active_stimulus, unit);
    if (True(hasActiveStimulus))
        return hasActiveStimulus;
    Store64(frame.Address(0), Load64(direction));
    const uint32_t flat = frame.Address(0);
    // Where the danger comes from.
    Call(ctx, base, vector2d_normalize, flat);
    const double length = ctx.f1.f64;
    // It comes straight from above or below
    if (length == Real(kZero))
        return flat;
    // It is behind the actor: turn around.
    if ((Single(Real(actor + 944) * Real(frame.Address(4)) + Single(Real(actor + 940) * Real(frame.Address(0))))) < Real(kNearlyBehind))
    {
        const double y = Real(direction + 4);
        const double z = Real(direction + 8);
        const double minusOne = Real(kMinusOne);
        StoreFloat(frame.Address(0), Single(Real(direction) * minusOne));
        StoreFloat(frame.Address(4), Single(y * minusOne));
        StoreFloat(frame.Address(8), Single(z * minusOne));
        return Call(ctx, base, actor_make_gesture, actorHandle, 46u, 0u, frame.Address(0));
    }
    return Call(ctx, base, actor_make_gesture, actorHandle, 45u, 0u, direction);
})

// Looks for a side to which an actor can jump out of danger, and tries up to four directions.
//   In:  r3 actorHandle: the actor
//        r4 toEnemy: the direction to the enemy
//        r5 ahead: the same direction along the ground: to its left and right are the sides
//        r6 directionAt: in: the wanted side, out: the found one, or -1
//        r8 isLeapAt: where to put whether it needs a leap; may be 0
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82516360, actor_find_way_to_dodge, {
    enum Side : uint32_t { kLeft = 0, kRight = 1, kFront = 2, kBack = 3, kLeftOrRight = 4, kAny = 5 };
    constexpr uint32_t kWantsAside = 1;  // bit: the actor already has a direction (+2056) to which it would rather go
    struct Vector { double x, y, z; };
    const uint32_t actorHandle = ctx.r3.u32, toEnemy = ctx.r4.u32, ahead = ctx.r5.u32, directionAt = ctx.r6.u32, isLeapAt = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 272);
    const auto VectorAt = [&](uint32_t at) { return Vector{Real(at), Real(at + 4), Real(at + 8)}; };
    // The direction that is square to two others
    const auto Cross = [](const Vector& a, const Vector& b) {
        return Vector{Single(a.y * b.z - Single(a.z * b.y)), Single(a.z * b.x - Single(a.x * b.z)), Single(a.x * b.y - Single(a.y * b.x))};
    };
    // How much two directions agree
    const auto Along = [](const Vector& a, const Vector& b) { return Single(a.x * b.x + Single(a.z * b.z + Single(a.y * b.y))); };

    const uint32_t mayGo = frame.Address(16), needsLeap = frame.Address(17), isLeap = frame.Address(18), room = frame.Address(20);
    const uint32_t wayAt = frame.Address(32);
    Store8(needsLeap, 0);
    Store32(home + 60, isLeapAt);
    Store8(mayGo, 0);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    const double distance = movement != 0 ? Real(movement + 4) : Real(kLittle), half = Real(kHalf);
    const uint32_t wantedSide = SignedShort(directionAt), up = Data(ctx, Load32(actor + 20)) + 108;

    // Which sides to try, and with which one to begin
    uint32_t side = kLeft, sideCount = 0;
    if (wantedSide == kAny)
        sideCount = 4;
    else if (wantedSide == kLeftOrRight)
    {
        sideCount = 2;
        if ((Load32(actor + 1720) & kWantsAside) != 0)
        {
            const double toLeft = Along(VectorAt(actor + 2056), Cross(VectorAt(up), VectorAt(ahead)));
            if (toLeft > half)
                sideCount = 1;
            else if (toLeft < Real(kMinusHalf))
            {
                side = kRight;
                sideCount = 1;
            }
        }
    }
    else
    {
        side = Load16(directionAt);
        sideCount = 1;
    }

    uint32_t found = kNone;
    uint32_t aside = Load16(isLeap), animation = Load32(room);  // (always set in the loop, unless the wanted side has no meaning)
    double bestScore = Real(kNothingYet);
    for (uint32_t tried = 0; int32_t(tried) < int32_t(sideCount); ++tried)
    {
        // The way to this side, and the animation for it
        if (Signed16(side) <= kBack)
        {
            Vector way;
            if (side == kLeft)
                way = Cross(VectorAt(up), VectorAt(ahead));
            else if (side == kRight)
                way = Cross(VectorAt(ahead), VectorAt(up));
            else if (side == kFront)
                way = VectorAt(ahead);
            else
            {
                const double minusOne = Real(kMinusOne);
                way = {Single(Real(ahead) * minusOne), Single(Real(ahead + 4) * minusOne), Single(Real(ahead + 8) * minusOne)};
            }
            StoreFloat(wayAt, way.x);
            StoreFloat(wayAt + 4, way.y);
            StoreFloat(wayAt + 8, way.z);
            aside = side == kLeft || side == kRight ? 1 : 0;
            animation = side <= kFront ? names::kEvadeLeft + side : names::kEvadeBack;
        }
        // Best is a way that goes neither to the enemy nor away from it. A bit of chance is added
        const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
        Store64(frame.Address(24), uint64_t(random));
        const double chance = Single(Single(double(random)) * Real(kPerRandomStep));
        const double score = Single(chance * half + Single(Real(kOne) - std::fabs(Along(VectorAt(toEnemy), VectorAt(wayAt)))));
        if (score > bestScore)
        {
            // Is there enough room for the animation, and a bit more?
            Store32(frame.Address(4), 0);
            if (True(Call(ctx, base, unit_get_animation_movement, Load32(actor + 20), names::kCurrent, animation, aside, 1u, room, 0u, 0u)))
            {
                const double wholeRoom = Single(Single(std::fabs(Real(room)) + distance) + Real(kHowFar));
                StoreFloat(room, wholeRoom);
                ctx.f1.f64 = wholeRoom;
                if (True(Call(ctx, base, actor_test_way, actorHandle, wayAt, 0u, 0u, isLeap, 0u)))
                {
                    Store8(needsLeap, Load8(isLeap));
                    Store8(mayGo, 1);
                    bestScore = score;
                    found = side;
                }
            }
        }
        side = Signed16(uint32_t((int32_t(Signed16(side)) + 1) % 4));
    }
    Store16(directionAt, found);
    if (const uint32_t leapAt = Load32(home + 60); leapAt != 0)
        Store8(leapAt, Load8(needsLeap));
    return Load8(mayGo);
})

// Compares the last bytes of two values for sorting.
//   In:  r3 first: the first value
//        r4 second: the second value
//   Out: r3 = 1 if the first is smaller
// (name unconfirmed)
H3_REPLACE_INT(82518650, signed_bytes_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    Store32(home + 20, first);
    Store32(home + 28, second);
    // Of each value only the last byte counts, from -128 to 127
    return int8_t(Load8(home + 23)) < int8_t(Load8(home + 31)) ? 1 : 0;
})

// A user gets into a vehicle: the AI remembers it, and the actors in it turn to that user for a while.
//   In:  r3 user: which user
//        r4 the vehicle
//        r5 seat: which seat
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82519790, ai_user_entered_vehicle, {
    const uint32_t user = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32;
    constexpr uint32_t kIsVehicle = 1, kMostUsers = 4, kUserBytes = 44;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // The AI must be running, and the vehicle must be a vehicle
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0 || Load8(ObjectEntry(ctx, vehicle) + 3) != kIsVehicle)
        return user;
    const uint32_t record = Call(ctx, base, user_record_find, user), users = TlsSlot(ctx, tls::kAiPlayerStates);
    uint32_t number = 0;
    while (number < kMostUsers && Load32(users + number * kUserBytes) != user)
        ++number;
    if (record == 0)
        return 0;
    // How many ticks a time takes. (The original leaves the ticks of a second on the stack)
    const auto Ticks = [&](uint32_t secondsAt, uint32_t leftAt) {
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4), ticks = frame.Address(0);
        Store64(leftAt, uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(ticks, ToWhole(Single(ToReal(ticksPerSecond) * Real(secondsAt) + Real(kHalf))));
        return Load32(ticks);
    };
    // It remembers for three seconds which vehicle and which seat
    Store32(record + 4, vehicle);
    Store16(record + 8, seat);
    Store16(record + 10, Ticks(kSeconds1, frame.Address(0)));
    // All actors who sit in it look at the user for two seconds {.., +16 who sits there}
    const uint32_t passengers = frame.Address(16);
    Call(ctx, base, vehicle_passenger_iterator_new, passengers, vehicle);
    uint32_t hasMore = Call(ctx, base, object_passenger_iterator_next, passengers);
    while (True(hasMore))
    {
        if (const uint32_t passenger = Load32(Data(ctx, Load32(passengers + 16)) + 364); passenger != kNone)
        {
            const uint32_t actor = Actor(ctx, passenger);
            Store16(actor + 1420, number < kMostUsers ? number : kNone);
            Store16(actor + 1424, 0);
            Store16(actor + 1422, Ticks(kSeconds2, frame.Address(8)));
        }
        hasMore = Call(ctx, base, object_passenger_iterator_next, passengers);
    }
    return hasMore;
})

// Looks whether an actor can throw a grenade to a target from where it stands, and remembers direction and speed.
//   In:  r3 actorHandle: the actor
//        r4 from: from where
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(8251D1E8, actor_try_grenade_arc, {
    const uint32_t actorHandle = ctx.r3.u32, from = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t currentGrenadeProperties = Call(ctx, base, actor_get_current_grenade_properties, actorHandle);
    if (currentGrenadeProperties == 0)
        return 0;
    // The kinds of grenades are in the tag for the whole game, 68 bytes each: {.., +64 its projectile}
    const uint32_t gameGlobals = Load32(kGameGlobalsTag);
    const uint32_t grenadeEntry = Load32(gameGlobals + 284) != 0 ? SignedShort(currentGrenadeProperties + 4) * 68
        + Load32(gameGlobals + 288) : 0;
    uint32_t grenadeTag = kNone;
    // Which grenade it has.
    if (grenadeEntry != 0)
    {
        const uint32_t projectileTag = Load32(grenadeEntry + 64);
        if (projectileTag != kNone)
            grenadeTag = projectileTag;
    }
    const uint32_t actor = Actor(ctx, actorHandle);
    // Where the target is
    Call(ctx, base, ai_point_get_world_position, actor + 2504, frame.Address(64));
    // Arguments that don't fit into registers: where to put direction, speed, time and whether it flies straight
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), frame.Address(56));
    Store32(frame.Address(12), frame.Address(52));
    Store32(frame.Address(4), frame.Address(80));
    Store32(frame.Address(36), frame.Address(48));
    const uint32_t speedAt = actor + 2540;
    // Direction and speed for an arc that ends at the target.
    const uint32_t hasArc = Call(ctx, base, projectile_plan_shot, grenadeTag, from, frame.Address(64), 0u, 0u, 0u, speedAt, 0u);
    if (True(hasArc))
    {
        // Is that in front of the actor, not more than 30 degrees to the side?
        Store64(frame.Address(64), Load64(frame.Address(80)));
        Call(ctx, base, vector2d_normalize, frame.Address(64));
        const double length = ctx.f1.f64;
        const double nothing = Real(kZero);
        if (length > nothing && (Single(Real(actor + 944) * Real(frame.Address(68))
            + Single(Real(frame.Address(64)) * Real(actor + 940)))) > Real(kInFront))
        {
            const double speed = Real(frame.Address(52));
            const uint32_t isStraight = Load8(frame.Address(48));
            StoreFloat(frame.Address(64), Single(Real(frame.Address(80)) * speed));
            StoreFloat(frame.Address(68), Single(Real(frame.Address(84)) * speed));
            StoreFloat(frame.Address(72), Single(Real(frame.Address(88)) * speed));
            // The tag says how much of the level's gravity pulls at it
            double gravity = nothing;
            if (isStraight == 0)
                gravity = -Single(Real(TagData(grenadeTag) + 548) * Real(TlsSlot(ctx, tls::kPhysicsConstants)));
            ctx.f1.f64 = Real(frame.Address(56));
            ctx.f2.f64 = gravity;
            // Nothing may be in the way of the arc.
            const uint32_t isFree = Call(ctx, base, actor_arc_is_free, actorHandle, from, 0u, frame.Address(64), 0u,
                Load32(actor + 2524), (Load32(actor + 904) != kNone ? 1u : 0u));
            if (True(isFree))
            {
                const uint32_t directionX = Load32(frame.Address(80));
                const uint32_t directionY = Load32(frame.Address(84));
                // Remember the throw: +2528 the direction, +2540 the speed
                StoreFloat(actor + 2540, speed);
                const uint32_t directionZ = Load32(frame.Address(88));
                Store32(actor + 2528, directionX);
                Store32(actor + 2532, directionY);
                Store32(actor + 2536, directionZ);
                return 1;
            }
        }
    }
    return 0;
})

// Finds direction and speed for throwing a grenade of a kind to a place.
//   In:  r3 kind: which grenade
//        r4 from: from where
//        r7 target: to where
//        r10 directionAt: where to put the direction
//        f2 mostSpeed: how fast at most
//   Out: r3 = 1 if there is an arc
// (name unconfirmed)
H3_REPLACE_INT(8251D400, grenade_plan_arc, {
    const uint32_t kind = ctx.r3.u32, from = ctx.r4.u32, target = ctx.r7.u32, directionAt = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Four more arguments lie on the caller's stack: where to put the speed, the time, the velocity and the gravity (0 = not wanted)
    const uint32_t stack = ctx.r1.u32, mostSpeedAt = stack + 44;
    GuestFrame frame(ctx, base, 144);
    const double mostSpeed = ctx.f2.f64;
    const uint32_t speedAt = Load32(stack + 84), timeAt = Load32(stack + 92), velocityAt = Load32(stack + 100), gravityAt = Load32(stack + 108);
    constexpr uint32_t kGrenadeSize = 68, kProjectileOf = 64, kGravityPart = 548;
    StoreFloat(mostSpeedAt, mostSpeed);
    // Which projectile is this kind of grenade?
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (Load32(globals + 284) == 0)
        return 0;
    const uint32_t projectile = Load32(Load32(globals + 288) + Signed16(kind) * kGrenadeSize + kProjectileOf);
    if (projectile == kNone)
        return 0;
    const uint32_t isStraightAt = frame.Address(48), neededAt = frame.Address(52);
    const auto Plan = [&](uint32_t speedLimitAt, uint32_t neededTo) {
        // Arguments that don't fit into registers
        Store32(frame.Address(4), directionAt);
        Store32(frame.Address(12), speedAt);
        Store32(frame.Address(20), timeAt);
        Store32(frame.Address(28), 0);
        Store32(frame.Address(36), isStraightAt);
        return True(Call(ctx, base, projectile_plan_shot, projectile, from, target, speedLimitAt, neededTo, 0u, 0u, 0u));
    };
    const double zero = Real(kZero);
    Store8(isStraightAt, 0);
    if (!Plan(mostSpeedAt, neededAt))
    {
        // It isn't far enough, but one knows now which speed would be: then with that, if it isn't too fast
        const double needed = Real(neededAt);
        if (!(needed > zero && needed < mostSpeed))
            return 0;
        StoreFloat(neededAt, Single(needed + Real(kLittleMore)));
        if (!Plan(neededAt, 0))
            return 0;
    }
    // Give direction times speed back, and by how much the grenade is pulled down
    if (velocityAt != 0)
    {
        const double speed = Real(speedAt), y = Real(directionAt + 4), z = Real(directionAt + 8);
        StoreFloat(velocityAt, Single(Real(directionAt) * speed));
        StoreFloat(velocityAt + 4, Single(y * speed));
        StoreFloat(velocityAt + 8, Single(z * speed));
    }
    if (gravityAt != 0)
        StoreFloat(gravityAt, Load8(isStraightAt) != 0 ? zero
                              : -Single(Real(TagData(projectile) + kGravityPart) * Real(TlsSlot(ctx, tls::kPhysicsConstants))));
    return 1;
})

// Gives the velocity with which an actor throws its grenade now, aimed at where the target is at this moment.
//   In:  r3 actorHandle: the actor
//        r4 from: from where
//        r5 velocityAt: where to put the velocity
//   Out: r3 = the target's object, or -1
// (name unconfirmed)
H3_REPLACE_INT(8251D5F8, actor_get_grenade_velocity, {
    const uint32_t actorHandle = ctx.r3.u32, from = ctx.r4.u32, velocityAt = ctx.r5.u32;
    constexpr uint32_t kAimsAtPlace = 0x200000;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t actor = Actor(ctx, actorHandle), enemy = Load32(actor + 2520);
    uint32_t target = kNone;
    if (enemy != kNone)
    {
        // Is it known where the target is?
        const uint32_t known = TlsElement(ctx, kProps, enemy, 60);
        const bool isKnown = Byte(known + 28) > 0;
        if (isKnown)
            target = Load32(known + 16);
        if (isKnown && (Load32(actor + 1720) & kAimsAtPlace) != 0)
        {
            // The place where it was seen last {x, y, z, +12 the part of the level}, a bit above the ground
            const uint32_t place = frame.Address(16), inWorld = frame.Address(32), position = Call(ctx, base, prop_reference_position, known);
            Call(ctx, base, target_find_way_place, actorHandle, enemy);
            Copy(place, position + 76, 16);
            StoreFloat(place + 8, Single(Real(place + 8) + Real(kLittle)));
            const uint32_t grenade = Call(ctx, base, actor_get_current_grenade_properties, actorHandle);
            Call(ctx, base, ai_point_get_world_position, place, inWorld);
            // Aim there now, but only if no friend stands there {.., +12 within which distance enemies count, .., +32 so near nobody may stand}
            if (grenade != 0)
            {
                ctx.f1.f64 = Real(grenade + 12);
                ctx.f2.f64 = Real(grenade + 32);
                if (True(Call(ctx, base, place_is_free_of_friends, actorHandle, 0u, 0u, inWorld, 0u, 0u)))
                    Copy(Actor(ctx, actorHandle) + 2504, place, 16);
            }
        }
    }
    // The arc to this place gives the direction (+2528) and the speed (+2540)
    Call(ctx, base, actor_try_grenade_arc, actorHandle, from);
    const uint32_t direction = frame.Address(32);
    Copy(direction, actor + 2528, 12);
    if (Load32(actor + 904) == kNone)
    {
        // On foot. Is the direction behind the actor?
        const uint32_t flat = frame.Address(0), looks = actor + 940, turned = frame.Address(16);
        Copy(flat, direction, 8);
        Call(ctx, base, vector2d_normalize, flat);
        const double length = ctx.f1.f64, zero = Real(kZero), x = Real(flat), y = Real(flat + 4);
        if (length > zero && Single(Real(looks + 4) * y + Single(Real(looks) * x)) < zero)
        {
            // It can't throw behind itself. To which side is it nearer? Then half a radian (29 degrees) to that side from where it looks
            Copy(turned, looks, 12);
            const int32_t side = Single(Real(looks) * y - Single(Real(looks + 4) * x)) > zero ? 1 : -1;
            Store64(flat, uint64_t(int64_t(side)));
            ctx.f1.f64 = Single(double(side) * Real(kHalf));
            ctx.f2.f64 = zero;
            Call(ctx, base, vector3d_rotate_about_axis, turned, kUpAxis);
            Call(ctx, base, vector2d_normalize, turned);
            // As fast as before, and as steep
            const bool hasLength = ctx.f1.f64 > zero;
            for (uint32_t axis = 0; axis < 8; axis += 4)
                StoreFloat(turned + axis, hasLength ? Single(Real(turned + axis) * length) : Real(direction + axis));
            StoreFloat(turned + 8, Real(direction + 8));
            Copy(direction, turned, 12);
        }
    }
    // Direction times speed
    const double speed = Real(actor + 2540);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(velocityAt + axis, Single(speed * Real(direction + axis)));
    return target;
})

// Chooses who answers to a line that was just said, and what; it begins a little later.
//   In:  r3 speaker: who has spoken
//        r4 other: to whom
//        r5 speech: what was said
//   Out: r3 = 1 if there is an answer
// (name unconfirmed)
H3_REPLACE_INT(82520248, speech_choose_answer, {
    namespace rules = h3::native::speech_rules;
    constexpr uint32_t kLineSize = 92, kAnswerSize = 12, kMostCandidates = 100, kCandidateSize = 100, kPeople = 0x1003;  // kinds of objects
    constexpr uint32_t kIsReaction = 2;  // bit of an answer: it isn't a line, but something that happens
    enum Answers : uint32_t { kFriend = 0, kEnemy = 1, kListener = 2, kJoint = 3, kPeer = 4, kLeader = 5, kFriendOnFoot = 6 };  // who, in the tag
    const uint32_t speaker = ctx.r3.u32, other = ctx.r4.u32, speech = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 10400);
    // The tag with all lines: {.., +20 the lines}
    const uint32_t gameGlobals = Load32(kGameGlobalsTag);
    uint32_t dialogue = 0;
    if (gameGlobals != 0 && int32_t(Load32(gameGlobals + 200)) > 0)
        if (const uint32_t dialogueTag = Load32(Load32(gameGlobals + 204) + 120); dialogueTag != kNone)
            dialogue = TagData(dialogueTag);

    const uint32_t otherData = Call(ctx, base, object_try_and_get_and_verify_type, other, kNone);
    const uint32_t said = TlsElement(ctx, tls::kSpokenLines, speech, 92);
    const uint32_t countAt = frame.Address(0), rule = frame.Address(16), reaction = frame.Address(80), happened = frame.Address(160);
    const uint32_t candidates = frame.Address(240);
    Store16(countAt, 0);

    // The one who was spoken to reacts as if something had happened to them: all lines that fit that are possible
    const auto AddReaction = [&](uint32_t what) {
        if (what == 0xFFFF || otherData == 0 || (ShiftBit(Signed8(Load8(otherData + 154))) & kPeople) == 0)
            return;
        Call(ctx, base, speech_event_begin, reaction, what, other, speaker, speech, kNone, 0u);
        Call(ctx, base, speech_find_rules, dialogue, reaction, candidates, kMostCandidates, countAt);
    };
    // Somebody says a certain line. For that, make a rule like those that the tag has for other lines (see speech_rules)
    const auto AddLine = [&](uint32_t line, uint32_t name, uint32_t who) {
        SetToZero(rule, 52);
        Store16(rule, kNone);
        Store16(rule + 2, line);
        Store32(rule + 4, name);
        Store16(rule + 30, kNone);  // however much danger there is
        Store32(rule + 36, kNone);  // and whatever the speaker does
        switch (who)
        {
        case kFriend: Store16(rule + 8, rules::kFriend); break;
        case kEnemy:
            Store16(rule + 8, rules::kEnemy);
            Store8(rule + 34, rules::kNear);
            break;
        case kListener: Store16(rule + 8, rules::kCause); break;
        case kJoint: Store16(rule + 8, rules::kJoint); break;
        case kPeer: Store16(rule + 8, rules::kPeer); break;
        case kLeader: Store16(rule + 8, rules::kLeader); break;
        case kFriendOnFoot:
            Store16(rule + 14, rules::kSpeakerIsInfantry);
            Store16(rule + 8, rules::kFriend);
            break;
        default: break;
        }
        Call(ctx, base, speech_try_rule, dialogue, happened, rule, candidates, kMostCandidates, countAt);
    };

    // Go through the answers to this kind of line; if there are none, to the more general kind that it belongs to.
    // A line: {.., +4 (2 bytes) the more general one, .., +80 how many answers, +84 the answers}
    for (uint32_t lineNumber = SignedShort(said + 2); lineNumber != kNone && Short(countAt) <= 0;)
    {
        const uint32_t line = Load32(dialogue + 20) + lineNumber * kLineSize;
        if (int32_t(Load32(line + 80)) > 0)
            Call(ctx, base, speech_event_begin, happened, kNone, speaker, other, speech, kNone, 0u);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(line + 80)) && Short(countAt) < int32_t(kMostCandidates); i = Signed16(i + 1))
        {
            // {the line's name, +4 (2 bytes) bits, +6 (2 bytes) its number, +8 (2 bytes) who, +10 (2 bytes) what happens}
            const uint32_t answer = Load32(line + 84) + i * kAnswerSize, answerLine = Load16(answer + 6);
            if (answerLine != 0xFFFF)
                AddLine(answerLine, Load32(answer), Load16(answer + 8));
            else if ((Load16(answer + 4) & kIsReaction) != 0)
                AddReaction(Load16(answer + 10));
        }
        lineNumber = SignedShort(line + 4);
    }

    // Choose by chance among all that fit. It begins 0.2 seconds after the end of the other line
    const uint32_t chosen = Call(ctx, base, weighted_entry_pick, candidates, Load16(countAt));
    if (int16_t(chosen) == -1)
        return 0;
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4), pause = frame.Address(8);
    Store64(pause, uint64_t(int64_t(int32_t(ticksPerSecond))));
    Store32(pause, ToWhole(Single(ToReal(ticksPerSecond) * Real(kLittle) + Real(kHalf))));
    const uint32_t beginsAt = Load32(pause) + SignedShort(said + 28) + Load32(said + 20);
    return True(Call(ctx, base, speech_say_and_start_timer, dialogue, beginsAt, candidates + Signed16(chosen) * kCandidateSize, pause)) ? 1u : 0u;
})

// Makes a line that is said: who, which sound, when it begins, how long it lasts, and what it answers to.
//   In:  r3 event: what happened: {.., +12}
//        r4 speaker: who speaks
//        r5 pattern: which line
//        r6 sound: its sounds
//        r7 startTime: when it begins
//        r8 answersTo: the line that it answers to, or -1
//        r9 data: 32 bytes that belong to it
//   Out: r3 = the line, or -1
// (name unconfirmed)
H3_REPLACE_INT(82523550, speech_new, {
    constexpr uint32_t kSpeechSize = 92, kLineSize = 92;
    // What the tag says about a line, in seconds: how long it can wait until it begins, when it begins at the earliest, after how much of it the
    // others notice it, and how long the speaker is silent afterwards. And how important it is
    constexpr uint32_t kMayWait = 28, kDelay = 32, kNoticed = 36, kSilence = 40, kPriority = 6;
    const uint32_t event = ctx.r3.u32, speaker = ctx.r4.u32, pattern = ctx.r5.u32, sound = ctx.r6.u32, startTime = ctx.r7.u32;
    const uint32_t answersTo = ctx.r8.u32, data = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t speech = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kSpokenLines));
    if (speech == kNone)
        return kNone;
    const uint32_t line = Load32(Call(ctx, base, ai_globals_get_global_dialogue) + 20) + Signed16(pattern) * kLineSize;
    Store8(frame.Address(0), 0);

    // Who says what, on which side: 0 with team 1, 1 against it
    const uint32_t unitData = Data(ctx, speaker), entry = TlsElement(ctx, tls::kSpokenLines, speech, kSpeechSize);
    Store32(entry + 4, speaker);
    Store16(entry + 2, pattern);
    Store32(entry + 8, sound);
    Store8(entry + 14, 0);
    Store32(entry + 88, kNone);
    const uint32_t team = Load32(unitData + 376);
    uint32_t side = 0;
    if (int16_t(team) != 1)
        side = True(Call(ctx, base, teams_are_allied, Signed16(team), 1u)) ? 0u : 1u;
    Store16(entry + 12, side);
    Store32(entry + 36, Load32(event + 12));
    // Does it answer somebody of the same side?
    if (answersTo != kNone)
        Store8(entry + 14, Signed16(side) == SignedShort(TlsElement(ctx, tls::kSpokenLines, answersTo, kSpeechSize) + 12) ? 1u : 0u);
    Store8(entry + 72, 0);
    Store8(entry + 73, 0);
    Store32(entry + 76, answersTo);
    Store8(entry + 80, 0);
    Store16(entry + 34, Load16(line + kPriority));

    // Which of the sounds, by chance
    const uint32_t variantAt = entry + 32;
    Call(ctx, base, sound_choose_variant, sound, variantAt, frame.Address(0));

    // From seconds to ticks. {.., +16 and +20 when it begins, +24 noticed, +26 silence, +28 how long it takes, +30 may wait}
    const auto Ticks = [&](double seconds, uint32_t rateAt) {
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(rateAt, uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(frame.Address(8), ToWhole(Single(seconds * ToReal(ticksPerSecond) + Real(kHalf))));
        return Load32(frame.Address(8));
    };
    const uint32_t beginsAt = Ticks(Real(line + kDelay), frame.Address(8)) + startTime;
    Store32(entry + 16, beginsAt);
    Store32(entry + 20, beginsAt);
    Store16(entry + 24, Ticks(Real(line + kNoticed), frame.Address(8)));
    Store16(entry + 26, Ticks(Real(line + kSilence), frame.Address(8)));
    Store16(entry + 30, Ticks(Real(line + kMayWait), frame.Address(8)));

    // The last quarter of the sound may be spoken over; then comes the silence
    const uint32_t duration = Call(ctx, base, sound_get_duration_ticks, Load16(entry + 34), Load32(entry + 8), variantAt);
    const uint32_t silence = SignedShort(entry + 26);
    Store64(frame.Address(8), uint64_t(int64_t(int16_t(duration))));
    Store64(frame.Address(16), uint64_t(int64_t(int32_t(silence))));
    const uint32_t wholeTime = ToWhole(Single(Single(double(int16_t(duration))) * Real(kLineEnd) + ToReal(silence)));
    Store64(frame.Address(16), uint64_t(int64_t(int32_t(wholeTime))));
    Store16(entry + 28, wholeTime);
    Copy(entry + 40, data, 32);

    // An answer to the other side can only wait for a quarter of a second
    if (answersTo != kNone && Load8(entry + 14) == 0)
        Store16(entry + 30, Ticks(Real(kAnswerSeconds), frame.Address(16)));
    // The voice of the speaker
    const uint32_t speakerData = Data(ctx, speaker), voiceTag = Load32(SignedShort(speakerData + 1022) + speakerData);
    Store32(entry + 84, voiceTag != kNone ? Load32(TagData(voiceTag) + 32) : 0);

    // Another line of the team may be more important: then this one isn't said
    const uint32_t timers = Call(ctx, base, vocalization_timers_get_for_team, Signed16(Load32(unitData + 376)));
    if (!True(Call(ctx, base, speech_add_line, timers, speech)))
    {
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kSpokenLines), speech);
        return kNone;
    }
    return speech;
})

// Makes the place where a swarm spawner makes its next actor: at an object, at a part of an object, or in the world, with a direction
// chosen by chance.
//   In:  r3 placeAt: where to put the place
//        r4 source: which spawner
//   Out: r3 = 1 if there is a place
// (name unconfirmed)
H3_REPLACE_INT(82527D58, swarm_source_make_place, {
    constexpr uint32_t kSourceSize = 120, kBoneSize = 52;
    const uint32_t placeAt = ctx.r3.u32, source = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    // The spawner: {.., +16 the object that it belongs to, or -1, +20 the name of a marker on it, .., +28 the direction, .., +64 the place,
    // +76 (2 bytes) which bone, +80 to +92 how much chance changes the two angles, at least and at most}
    const uint32_t direction = frame.Address(0), place = frame.Address(16), marker = frame.Address(32);
    const uint32_t spawner = TlsSlot(ctx, tls::kSwarmSpawners) + Signed16(source) * kSourceSize;
    Store32(place, Load32(kZeroVector));
    Store32(place + 4, Load32(kZeroY));
    Store32(place + 8, Load32(kZeroZ));
    uint32_t from = place;
    const uint32_t object = Load32(spawner + 16);
    if (object == kNone)
    {
        // A place in the level
        Copy(direction, spawner + 28, 12);
        from = spawner + 64;
    }
    else if (const uint32_t markerName = Load32(spawner + 20); markerName != 0)
    {
        // A marker on the object: {.., +60 its direction, .., +96 its place}
        if (int16_t(Call(ctx, base, object_markers_get, object, markerName, marker, 1u, 0u)) <= 0)
            return 0;
        Copy(direction, marker + 60, 12);
        from = marker + 96;
    }
    else
    {
        // A place as one of the object's bones sees it
        const uint32_t bone = SignedShort(spawner + 76), data = Data(ctx, object);
        if (int32_t(bone) < 0 || int32_t(bone) >= int32_t(SignedShort(data + 314) / kBoneSize))
            return 0;
        const uint32_t matrix = SignedShort(data + 316) + bone * kBoneSize + data;
        Call(ctx, base, matrix4x3_transform_point, matrix, spawner + 64, place);
        Call(ctx, base, matrix4x3_transform_vector, matrix, spawner + 28, direction);
    }

    const uint32_t x = Load32(from), y = Load32(from + 4), z = Load32(from + 8);
    Call(ctx, base, actor_place_initialize, placeAt);
    Store32(placeAt + 8, x);
    Store32(placeAt + 12, y);
    Store32(placeAt + 16, z);
    Store16(placeAt + 20, kNone);
    Store16(placeAt + 22, kNone);
    // The direction as two angles; each gets a bit added by chance
    Call(ctx, base, vector3d_to_angles, placeAt + 24, direction);
    const auto AddChance = [&](uint32_t angleAt, uint32_t least, uint32_t most) {
        const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
        Store64(frame.Address(0), uint64_t(random));
        const double part = Single(Single(double(random)) * Real(kPerRandomStep));
        StoreFloat(angleAt, Single(Single(part * Single(Real(most) - Real(least)) + Real(least)) + Real(angleAt)));
    };
    AddChance(placeAt + 24, spawner + 80, spawner + 84);
    StoreFloat(placeAt + 32, Real(kZero));
    Store32(placeAt + 36, 2);
    Store16(placeAt + 54, 1);
    AddChance(placeAt + 28, spawner + 88, spawner + 92);
    return 1;
})

// Tells whether another actor of the same group already goes to a firing point.
//   In:  r3 actorHandle: the actor
//        r4 the point: {area, number}, 2 bytes each
//   Out: r3 = 1 if one does
// (name unconfirmed)
H3_REPLACE_INT(825285F0, clump_uses_firing_point, {
    const uint32_t actorHandle = ctx.r3.u32, point = ctx.r4.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    Store32(home + 28, point);
    const uint32_t actor = Actor(ctx, actorHandle), group = Load32(actor + 108);
    if (group == kNone)
        return 0;
    const uint32_t area = SignedShort(home + 28), number = SignedShort(home + 30);
    // Go through the others: each one knows the next one of its group (+112)
    uint32_t isUsed = 0;
    for (uint32_t other = Load32(TlsElement(ctx, kActorSquads, group, 264) + 32); other != kNone; other = Load32(Actor(ctx, other) + 112))
    {
        // {.., +1052 the area and the number of the point to which it goes, +1056 (byte) it has given that up, ..}
        const uint32_t data = Actor(ctx, other);
        if (data == actor || Load32(data + 1052) == 0xFFFF || Load8(data + 1056) != 0)
            continue;
        if (SignedShort(data + 1052) == area && SignedShort(data + 1054) == number)
            isUsed = 1;
    }
    return isUsed;
})

// Finds the edge in the walkable faces of another part of the map that continues an edge at the border of this one.
//   In:  r3 pathfinding: the walkable faces of this part
//        r4 edgeName: the name of the edge at the border
//        r6 partAt: where to put which part it is
//        f1 along: how far along the edge
//   Out: r3 = the edge there, or -1
// (name unconfirmed)
H3_REPLACE_INT(825289D8, path_edge_find_in_other_part, {
    constexpr uint32_t kMostParts = 16, kBorderSize = 20, kEdgeSize = 20, kCornerSize = 12, kIsStrange = 2;
    const double along = ctx.f1.f64;
    const uint32_t pathfinding = ctx.r3.u32, edgeName = ctx.r4.u32, partAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t partCount = Load32(Load32(kScenario) + 20), loadedParts = Load32(kActiveParts), direction = frame.Address(0);

    // One part of the level after the other. Only those that are in memory
    for (uint32_t part = 0; int32_t(part) < int32_t(partCount); part = Signed16(part + 1))
    {
        if (part >= kMostParts || (ShiftBit(part) & loadedParts) == 0)
            continue;
        // {.., +52 the corners, .., +72 how many edges, +76 the edges, .., +136 how many edges at a border, +140 those}
        const uint32_t faces = Call(ctx, base, structure_bsp_get_pathfinding_data, part);
        if (faces == 0 || faces == pathfinding)
            continue;
        const uint32_t borderCount = Load32(faces + 136), borders = Load32(faces + 140), corners = Load32(faces + 52);
        const uint32_t allEdges = Load32(faces + 72), edges = Load32(faces + 76);

        // The same name in both parts: {(2 bytes) the name, +4 how long the edge is, +8 how many edges it has here, +12 which, 4 bytes each}
        uint32_t border = 0;
        while (int32_t(border) < int32_t(borderCount) && SignedShort(borders + border * kBorderSize) != Signed16(edgeName))
            border = Signed16(border + 1);
        if (int32_t(border) >= int32_t(borderCount))
            continue;
        const uint32_t here = borders + border * kBorderSize, count = Load32(here + 8), list = Load32(here + 12);
        const auto IsThere = [&](uint32_t edge) { return int32_t(edge) >= 0 && int32_t(edge) < int32_t(allEdges); };
        if (int32_t(count) <= 0 || !IsThere(SignedShort(list)))
            continue;
        uint32_t found = SignedShort(list);

        // Several short edges may continue one long edge: take the last one that begins before the place that is wanted. An edge:
        // {.., +4 and +6 (2 bytes) its two corners, .., +12 bits}
        const auto Corner = [&](uint32_t cornerAt) { return corners + Load16(cornerAt) * kCornerSize; };
        const uint32_t firstEdge = edges + found * kEdgeSize;
        if (int32_t(count) > 1 && (Load32(firstEdge + 12) & kIsStrange) == 0)
        {
            const uint32_t start = Corner(firstEdge + 6), end = Corner(firstEdge + 4);
            const double startX = Real(start), startY = Real(start + 4), startZ = Real(start + 8);
            StoreFloat(direction, Single(Real(end) - startX));
            StoreFloat(direction + 4, Single(Real(end + 4) - startY));
            StoreFloat(direction + 8, Single(Real(end + 8) - startZ));
            // Give the direction a length of 1
            Call(ctx, base, vector3d_normalize, direction);
            if (ctx.f1.f64 > Real(kZero))
            {
                const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
                const double begin = Single(startX * x + Single(startZ * z + Single(startY * y)));
                for (uint32_t i = 1; int32_t(i) < int32_t(count); i = Signed16(i + 1))
                {
                    const uint32_t edge = SignedShort(list + i * 4);
                    if (!IsThere(edge))
                        continue;
                    const uint32_t corner = Corner(edges + edge * kEdgeSize + 6);
                    const double itsBegin = Single(Real(corner) * x + Single(Real(corner + 8) * z + Single(Real(corner + 4) * y)));
                    if (!(Single(Single(itsBegin - begin) / Real(here + 4)) < along))
                        break;
                    found = edge;
                }
            }
        }
        if (partAt != 0)
            Store16(partAt, part);
        return found;
    }
    return kNone;
})
