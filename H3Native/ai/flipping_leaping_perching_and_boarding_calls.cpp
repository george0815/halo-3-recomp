// Functions for actors that fetch passengers, turn vehicles over, destroy what is in the way, leap on their enemy's cover, perch, cover
// a friend, and board vehicles.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B01F0, line_of_sight_get);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B38F0, object_get_attachment_pair);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D1C58, actor_damage_or_copy);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211BB78, actor_target_memory_get);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82517438, actor_can_jump_to);
H3_GAME_FUNCTION(8251A9D8, actor_consider_vehicle_seat);
H3_GAME_FUNCTION(8253CDF8, behavior_suppressing_fire_wants);
H3_GAME_FUNCTION(8253FC58, actor_find_passenger);
H3_GAME_FUNCTION(82541210, flip_vehicle_side_is_free);
H3_GAME_FUNCTION(82541FF8, behavior_destroy_obstacle_wants);
H3_GAME_FUNCTION(82542338, behavior_destroy_cover_wants);
H3_GAME_FUNCTION(825424E8, actor_get_place_at_object);
H3_GAME_FUNCTION(825438B8, behavior_cover_friend_is_possible);
H3_GAME_FUNCTION(82543DB8, actor_choose_seat_to_board);
H3_GAME_FUNCTION(82544260, behavior_vehicle_board_choose);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(82564ED8, actor_say_for_clump);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace actions = h3::native::actions;
    using h3::native::ai::wishes::ForgetDestination;
    using h3::native::ai::wishes::LookAt;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace behaviors = h3::native::behaviors;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kFarthest = 0x82022850;  // 10.0: how far a place may be at most
    constexpr uint32_t kLeapDistanceSquared = 0x82022BA0;  // 16.0: the square of how near the cover must be
    constexpr uint32_t kPerchRadius = 0x82024264;  // 5.0: how far around it looks for places
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0: turns a direction around
    constexpr uint32_t kForwardX = 0x8203AACC;  // the usual direction forward: its first number
    constexpr uint32_t kForwardY = 0x8203AAD0;  // its second number
    constexpr uint32_t kForwardZ = 0x8203AAD4;  // its third number
    constexpr uint32_t kNothing = 0x8272D274;  // the handle of nothing
    constexpr uint32_t kPerchPlace = 0x8272D278;  // what the behavior's place is compared with
    constexpr uint32_t kPerchRecord2 = 0x8272D3D0;  // the same for another behavior
    constexpr uint32_t kPerchRecord = 0x8272D67C;  // where the time of the last perching is kept
}

// Begins to fetch somebody with a vehicle.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 whom, +40, +41}
//   Out: r3 = 1 if there is somebody
H3_REPLACE_INT(8253FEB8, behavior_vehicle_pickup_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Whom shall it fetch?
    const uint32_t passenger = Call(ctx, base, actor_find_passenger, actorHandle);
    // Note whom, and that nothing has been done yet
    Store8(state + 40, 0);
    Store8(state + 41, 0);
    Store32(state + 36, passenger);
    if (passenger == kNone)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actor);
    return 1;
})

// Somebody whom an actor wanted to fetch is gone.
//   In:  r4 state: the behavior's state: {.., +36 whom}
//        r5 passenger: who is gone
// (name unconfirmed)
H3_REPLACE_INT(82540438, behavior_vehicle_pickup_forget, {
    const uint32_t state = ctx.r4.u32, passenger = ctx.r5.u32;
    if (Load32(state + 36) != passenger)
        return ctx.r3.u32;
    Store32(state + 36, kNone);
    return ctx.r3.u32;
})

// Begins to fly around.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 how many places it reached}
//   Out: r3 = 1
H3_REPLACE_INT(82540D00, behavior_flight_wander_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Let the body take off (task 27)
    Call(ctx, base, unit_begin_plain_task, Load32(Actor(ctx, actorHandle) + 20), 27u);
    Store16(state + 36, 0);
    const uint32_t actor = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actor);
    return 1;
})

// An actor that flies around goes on; at each place it reached it needs a new one.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 how many places it reached}
//   Out: r3 = -2
H3_REPLACE_INT(82540D80, behavior_flight_wander_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorHandle);
    // (2: it is where it wanted to go) Count the place, and forget it, so that a new one is chosen
    if (Load16(actor + 1828) == 2)
    {
        ForgetDestination(ctx, base, actor);
        Store16(state + 36, uint32_t(Load16(state + 36)) + 1);
    }
    // (-2: the behavior goes on)
    return behaviors::kGoOn;
})

// What an actor does each moment while it flies around: it looks in the usual direction.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82540F88, behavior_flight_wander_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    // Where to look: how much it matters (4), what at (5 = in a direction), and which direction
    LookAt(actor, wishes::kAimsAndTurns, wishes::kDirection);
    Store32(actor + 1520, Load32(kForwardX));
    Store32(actor + 1524, Load32(kForwardY));
    Store32(actor + 1528, Load32(kForwardZ));
    return ctx.r3.u32;
})

// Notes whether a member stands ready to turn a vehicle over, and counts those who do.
//   In:  r4 isReady: 1 if it is
//        r5 member: the member's state: {.., +70 bit 1 = it is ready}
//        r6 joint: what they do together: {.., +4 how many are ready}
// (name unconfirmed)
H3_REPLACE_INT(825411B0, flip_vehicle_set_ready, {
    const uint32_t isReady = ctx.r4.u32, member = ctx.r5.u32, joint = ctx.r6.u32;
    const uint32_t memberBits = Load16(member + 70);
    // Only changes are counted
    if (True(isReady))
    {
        if ((memberBits & 1) != 0)
            return ctx.r3.u32;
        Store16(joint + 4, uint32_t(Load16(joint + 4)) + 1);
        Store16(member + 70, uint32_t(Load16(member + 70)) | 1);
        return ctx.r3.u32;
    }
    // It isn't ready any more: one less
    if ((memberBits & 1) == 0)
        return ctx.r3.u32;
    Store16(joint + 4, uint32_t(Load16(joint + 4)) - 1);
    Store16(member + 70, SignedShort(member + 70) & ~1u);
    return ctx.r3.u32;
})

// Looks whether there is room on one side of a vehicle to turn it over from there.
//   In:  r3 actorHandle: the actor
//        r4 the vehicle
//        r5 placeHandle: where the vehicle is
//        r6 sector: in which part of the map
//        r7 direction: to which side
//        r8 index: which of the places
//        r9 withSecond: 1 if there must be room for more than one
//        r10 placeAt: 0, or where to put the place
//        on the stack: partAt: 0, or where to put the part of the map
//   Out: r3 = 1 if there is room
// (name unconfirmed)
H3_REPLACE_INT(82541210, flip_vehicle_side_is_free, {
    const uint32_t partAt = Load32(ctx.r1.u32 + 84);
    const uint32_t actorHandle = ctx.r3.u32, vehicle = ctx.r4.u32, placeHandle = ctx.r5.u32, sector = ctx.r6.u32, direction = ctx.r7.u32;
    const uint32_t index = ctx.r8.u32, withSecond = ctx.r9.u32, placeAt = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    // The results of up to three tests, 36 bytes each: {.., +4 the place that was reached, +16 in which part of the map, ..}
    constexpr uint32_t kResultSize = 36;
    const uint32_t way = frame.Address(0), results = frame.Address(16), data = Data(ctx, vehicle);
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actorHandle, Load32(data));
    // Directions count as seen from the thing on which the place lies, such as a moving ship
    const uint32_t carrier = Load16(placeHandle + 12);
    Call(ctx, base, reference_frame_vector_to_local, carrier, direction, way);
    if (properties == 0)
        return 0;
    // Is the way to there free? (The test says whether something is in the way)
    const auto IsBlocked = [&](double distance, uint32_t from, uint32_t part, uint32_t resultAt) {
        ctx.f1.f64 = distance;
        return True(Call(ctx, base, ai_sector_path_test, from, part, Load32(kUsualPathSettings), way, 0u, 0u, resultAt));
    };
    if (IsBlocked(Real(properties + 36), placeHandle, sector, results))
        return 0;
    if (True(withSecond))
    {
        // And from there half a unit further on, along the vehicle, in both directions?
        Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(placeHandle + 12)), data + 96, way);
        StoreFloat(way + 8, Real(kZero));
        Call(ctx, base, vector3d_normalize, way);
        if (ctx.f1.f64 == Real(kZero) || IsBlocked(Real(kHalf), results + 4, Load32(results + 16), results + kResultSize))
            return 0;
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(way + i) * Real(kMinusOne)));
        if (IsBlocked(Real(kHalf), results + 4, Load32(results + 16), results + 2 * kResultSize))
            return 0;
    }
    // Hand over the place that was asked for
    const uint32_t found = results + Signed16(index) * kResultSize;
    if (placeAt != 0)
    {
        Copy(placeAt, found + 4, 12);
        Store16(placeAt + 12, Load16(placeHandle + 12));
        Store16(placeAt + 14, kNone);
    }
    if (partAt != 0)
        Store32(partAt, Load32(found + 16));
    return 1;
})

// Chooses the side from where actors turn a vehicle over.
//   In:  r3 actorHandle: the actor
//        r4 member: the member's state: {.., +48 the place, .., +64 the part of the map, +68 which place, +70 bits}
//        r5 joint: what they do together: {+0 the vehicle, .., +6 how many, +8 the direction to push}
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82541420, flip_vehicle_choose_side, {
    const uint32_t actorHandle = ctx.r3.u32, member = ctx.r4.u32, joint = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kHasPlace = 4;
    const uint32_t vehicle = Load32(joint), data = Data(ctx, vehicle);
    uint32_t isFree = 0;
    // What does the actor know about the vehicle? {.., +72 in which part of the map, .., +76 where, .., +88 (2 bytes) on what it lies}
    if (const uint32_t known = Call(ctx, base, actor_find_prop_of_object, actorHandle, vehicle, 0u, 0u); known != kNone)
    {
        const uint32_t lastState = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, known, 60));
        Call(ctx, base, target_find_way_place, actorHandle, known);
        // Only if it is known in which part of the map it lies
        if (Load32(lastState + 72) != kNone)
        {
            const uint32_t direction = frame.Address(24), place = frame.Address(48), partAt = frame.Address(16), forward = data + 96, up = data + 108;
            // To the side of the vehicle, on the level of the ground
            StoreFloat(direction, Single(Real(up + 4) * Real(forward + 8) - Single(Real(forward + 4) * Real(up + 8))));
            StoreFloat(direction + 4, Single(Real(up + 8) * Real(forward) - Single(Real(forward + 8) * Real(up))));
            StoreFloat(direction + 8, Real(kZero));
            Call(ctx, base, vector3d_normalize, direction);
            Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(lastState + 88)), direction, direction);
            const auto IsFree = [&] {
                Store32(frame.Address(4), partAt);  // the ninth argument lies on the stack
                return Call(ctx, base, flip_vehicle_side_is_free, actorHandle, Load32(joint), lastState + 76, Load32(lastState + 72), direction,
                    uint32_t(Load16(member + 68)), Short(joint + 6) > 1 ? 1u : 0u, place);
            };
            const auto Opposite = [&](uint32_t of) { return Single(Real(of) * Real(kMinusOne)); };
            isFree = IsFree();
            if (!True(isFree))
            {
                // This side isn't free: try the other one
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(direction + i, Opposite(direction + i));
                isFree = IsFree();
            }
            if (True(isFree))
            {
                Copy(member + 48, place, 16);
                Store32(member + 64, Load32(partAt));
                // They push in the opposite direction: from where they stand to the vehicle
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(joint + 8 + i, Opposite(direction + i));
            }
        }
    }
    const uint32_t bits = Load16(member + 70);
    Store16(member + 70, True(isFree) ? bits | kHasPlace : bits & ~kHasPlace);
    return isFree;
})

// Forgets the place from where an actor turns a vehicle over.
//   In:  r4 member: the member's state: {.., +64 the part of the map, .., +70 bits}
// (name unconfirmed)
H3_REPLACE_INT(82541FD0, flip_vehicle_forget_place, {
    const uint32_t member = ctx.r4.u32;
    Store16(member + 70, SignedShort(member + 70) & 0xFFFFFFFB);
    Store16(member + 64, kNone);
    Store16(member + 66, kNone);
    return ctx.r3.u32;
})

// Tells how much an actor wants to destroy what is in its way.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if there is something that can be destroyed, otherwise 0
H3_REPLACE_INT(82541FF8, behavior_destroy_obstacle_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = Actor(ctx, actorHandle);
    // What stood in its way (+1892), and whether it can be destroyed (bit 64)
    const uint32_t obstacle = Load32(actor + 1892);
    if (obstacle == kNone)
        return 0;
    if (((uint32_t(Load16(actor + 1896)) >> 6) & 1) == 0)
        return 0;
    // It is broken already
    if (!(Real(Data(ctx, obstacle) + 248) > Real(kZero)))
        return 0;
    return 3;
})

// Begins to destroy what is in the way: the actor leaves its place.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(82542068, behavior_destroy_obstacle_begin, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t nowhere = Load32(kNothing);
    if (Load32(Actor(ctx, actorHandle) + 1488) != nowhere)
        Call(ctx, base, actor_take_firing_position, actorHandle, nowhere);
    return 1;
})

// Tells whether there is still something in the way to destroy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(825420C0, behavior_destroy_obstacle_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t wish = Call(ctx, base, behavior_destroy_obstacle_wants, actorHandle);
    if (int16_t(wish) != 0)
        return behaviors::kGoOn;
    return behaviors::kIsOver;
})

// Looks whether something stands in an actor's way that it can destroy, and whether the actor can hit it from here.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 1 = nothing is between them}
//   Out: r3 = 0 if there is nothing to destroy
H3_REPLACE_INT(82542100, behavior_destroy_obstacle_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    // {the eye's place, .., +36 the room it is in}
    const uint32_t actor = Actor(ctx, actorHandle), place = frame.Address(32), eye = frame.Address(48);
    if (Load8(actor + 60) == 0)
        return 1;
    const uint32_t obstacle = Load32(actor + 1892);
    if (obstacle == kNone || ((Load16(actor + 1896) >> 6) & 1) == 0)
        return 0;
    const uint32_t data = Data(ctx, obstacle);
    Call(ctx, base, object_get_origin, obstacle, place);
    Store8(state + 36, 0);
    // From where does the actor look?
    if (!True(Call(ctx, base, actor_damage_or_copy, actorHandle, place, eye)))
        return 1;
    // Its body, or what carries it: a vehicle, a turret on it..
    uint32_t outermost = Load32(actor + 20);
    while (outermost != kNone)
    {
        const uint32_t outermostData = Data(ctx, outermost);
        if (((Load32(outermostData + 4) >> 26) & 1) == 0)
            break;
        outermost = Load32(outermostData + 16);
    }
    // Is anything between the two? The thing itself and the actor's own body don't count
    const auto Room = [](uint32_t at) { return Load8(at) == 0xFF ? kNone : uint32_t(Load16(at)); };
    Store32(frame.Address(28), 0);  // the arguments after the eighth go on the stack
    Store32(frame.Address(20), 0);
    Store8(frame.Address(15), 1);
    Store8(frame.Address(7), 0);
    const uint32_t between = Call(ctx, base, line_of_sight_get, eye, Room(eye + 36), place, Room(data + 28), 1u, 1u, Load32(actor + 1892), outermost);
    if ((between & 0xFFFF) == 0)
        Store8(state + 36, 1);
    return 1;
})

// What an actor does each moment: it shoots at what is in its way, or looks at it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 1 = it can see it}
H3_REPLACE_INT(82542268, behavior_destroy_obstacle_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle), obstacle = Load32(actor + 1892);
    constexpr uint32_t kAtPoint = 2;
    const bool canSee = Load8(state + 36) != 0;
    if (canSee)
        Store8(actor + 1621, 1);
    if (obstacle == kNone)
        return ctx.r3.u32;
    if (canSee)
    {
        // Fire at the middle of it {.., +32 where it is}
        Store8(actor + 1636, 1);
        Store8(actor + 1660, 1);
        Store32(actor + 1640, kAtPoint);
        Copy(actor + 1644, Data(ctx, obstacle) + 32, 12);
        Store16(actor + 1656, kNone);
        Store16(actor + 1658, kNone);
    }
    // Look at it. The whole body only turns if there is something to shoot at
    LookAt(actor, canSee ? wishes::kAimsAndTurns : wishes::kAims, wishes::kObject, obstacle);
    return ctx.r3.u32;
})

// Tells whether an actor still wants to destroy the cover of its enemy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(825423E0, behavior_destroy_cover_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t wish = Call(ctx, base, behavior_destroy_cover_wants, actorHandle);
    if (int16_t(wish) > 0)
        return behaviors::kGoOn;
    return behaviors::kIsOver;
})

// What an actor does each moment: it stands and shoots at the cover of its enemy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = nothing of use
H3_REPLACE_INT(82542420, behavior_destroy_cover_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = actorHandle;
    const uint32_t actor = Actor(ctx, actorHandle);
    // It doesn't have to go anywhere
    if ((Load32(actor + 1720) & 1) != 0)
        answer = Call(ctx, base, actor_stay_here, actorHandle);
    if (Load32(actor + 1196) == kNone)
        return answer;
    // Behind what does the enemy hide?
    const uint32_t cover = Load32(actor + 1208);
    if (cover == kNone)
        return answer;
    const uint32_t coverData = Data(ctx, cover);
    // Fire at it: +1640 what at (2 = a point), +1644 the point
    Store8(actor + 1636, 1);
    Store8(actor + 1660, 1);
    Store32(actor + 1640, 2);
    Store32(actor + 1644, Load32(coverData + 32));
    Store32(actor + 1648, Load32(coverData + 36));
    const uint32_t coverZ = Load32(coverData + 40);
    Store16(actor + 1656, kNone);
    Store16(actor + 1658, kNone);
    Store32(actor + 1652, coverZ);
    return answer;
})

// Tells how much an actor wants to leap onto the cover of its enemy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if it is near and it can jump there, otherwise 0
H3_REPLACE_INT(825425B8, behavior_leap_on_cover_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 1196) == kNone)
        return 0;
    const uint32_t cover = Load32(actor + 1208);
    // Only characters (kind 0) can leap
    if (cover == kNone || Load8(Data(ctx, Load32(actor + 20)) + 154) != 0)
        return 0;
    // How far is it from the actor's head?
    Call(ctx, base, object_get_origin, cover, frame.Address(16));
    const double coverX = Real(frame.Address(16));
    const double x = Real(actor + 856);
    const double coverZ = Real(frame.Address(24));
    const double z = Real(actor + 864);
    const double coverY = Real(frame.Address(20));
    const double y = Real(actor + 860);
    const double differenceY = Single(y - coverY);
    const double differenceX = Single(x - coverX);
    const double differenceZ = Single(z - coverZ);
    // It isn't too far away.
    if (!(Single(differenceY * differenceY
        + Single(differenceX * differenceX + Single(differenceZ * differenceZ))) < Real(kLeapDistanceSquared)))
        return 0;
    const uint32_t placeAtObject = Call(ctx, base, actor_get_place_at_object, actorHandle, cover, frame.Address(0));
    if (!True(placeAtObject))
        return 0;
    const double ownHeight = Real(actor + 864);
    const uint32_t cover2 = Load32(actor + 1208);
    const double placeX = Real(frame.Address(0));
    Store32(frame.Address(16), Load32(frame.Address(0)));
    const uint32_t placeY = Load32(frame.Address(4));
    const uint32_t coverData = Data(ctx, cover2);
    Store32(frame.Address(24), Load32(frame.Address(8)));
    StoreFloat(frame.Address(24), ownHeight);
    Store32(frame.Address(20), placeY);
    StoreFloat(frame.Address(16), Single(placeX - Real(coverData + 44)));
    // From the point at the actor's own height, is there a jump that ends on it?
    const uint32_t canJumpTo = Call(ctx, base, actor_can_jump_to, actorHandle, frame.Address(16), frame.Address(0));
    if (True(canJumpTo))
        return 3;
    return 0;
})

// Begins to leap onto the cover of the enemy.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +40 the cover, +44 the part of the map, +48 the place}
//   Out: r3 = 1 if it can
H3_REPLACE_INT(82542708, behavior_leap_on_cover_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 1196) == kNone)
        return 0;
    const uint32_t cover = Load32(actor + 1208);
    if (cover == kNone)
        return 0;
    const uint32_t coverSector = state + 44;
    // Where does the cover lie on the map for ways?
    Call(ctx, base, object_get_ai_place, cover, coverSector, state + 48);
    const uint32_t isValid = Call(ctx, base, pathfinding_sector_reference_valid, coverSector);
    if (!True(isValid))
        return 0;
    // Note it, and forget where the actor was going
    Store32(state + 40, Load32(actor + 1208));
    const uint32_t actor2 = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actor2);
    return 1;
})

// Ends leaping.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(825427C8, behavior_leap_on_cover_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    Store8(Actor(ctx, actorHandle) + 823, 0);
    return ctx.r3.u32;
})

// The cover is gone.
//   In:  r4 state: the behavior's state: {.., +40 the cover}
// (name unconfirmed)
H3_REPLACE_INT(82542BA8, behavior_leap_on_cover_forget, {
    const uint32_t state = ctx.r4.u32;
    Store32(state + 40, kNone);
    return ctx.r3.u32;
})

// Begins to look for a place high up where the actor sits.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state {.., +36 the place, +40 how long it looks for one, +42 how long it sits still first (ticks)}
//   Out: r3 = 1
H3_REPLACE_INT(82543270, behavior_perch_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Two random numbers of the game's own row, which is the same each time a film is played
    const uint32_t seed = TlsSlot(ctx, tls::kRandomState);
    const double first = NextRandomUnit(seed), second = NextRandomUnit(seed);
    // No place yet, and no way to go
    ForgetDestination(ctx, base, Actor(ctx, actorHandle));
    Store32(state + 36, Load32(kNothing));
    // It looks around for 3 to 5 seconds, and sits still for up to half a second first
    const auto PutTicks = [&](uint32_t at, double seconds) {
        Store16(at, ToWhole(Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * seconds + Real(kHalf))));
    };
    PutTicks(state + 40, Single(first * Real(kTwo) + Real(kThree)));
    PutTicks(state + 42, Single(second * Real(kHalf)));
    return 1;
})

// Lets an actor sit at its place high up. After a while it takes another one, sooner if its enemy knows too well where it sits.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the place, +40 (2 bytes) ticks left, +42 (2 bytes) ticks until it looks around}
//   Out: r3 = -2 to go on, -1 when it is over
H3_REPLACE_INT(825433E8, behavior_perch_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr uint32_t kIsThere = 2, kSits = 5;  // how far it is on its way (+1828); a state of the body
    constexpr int32_t kKnowsWell = 11;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // No place yet, or still on its way
    if (Load32(state + 36) == Load32(kNothing))
    {
        ForgetDestination(ctx, base, actor);
        return behaviors::kGoOn;
    }
    if (Load16(actor + 1828) != kIsThere)
        return behaviors::kGoOn;
    const uint32_t data = Data(ctx, Load32(actor + 20));
    if (Load32(data + SignedShort(data + 358)) != kSits)
        return behaviors::kIsOver;
    // Not yet time to look
    if (const int32_t wait = Short(state + 42); wait > 0)
    {
        Store16(state + 42, uint32_t(wait - 1));
        return behaviors::kGoOn;
    }
    if (int16_t(Call(ctx, base, actor_target_memory_get, actor)) >= kKnowsWell)
    {
        // Fly to another place. There it stays 3 to 5 seconds, and looks around after up to half a second
        const uint32_t random = TlsSlot(ctx, tls::kRandomState), placeBefore = Load32(state + 36);
        const double stays = Single(NextRandomUnit(random) * Real(kTwo) + Real(kThree)), looksAfter = Single(NextRandomUnit(random) * Real(kHalf));
        const auto Ticks = [&](double seconds) {
            return ToWhole(Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * seconds + Real(kHalf)));
        };
        Store16(state + 40, Ticks(stays));
        Store16(state + 42, Ticks(looksAfter));
        // Remember the old place, so that it isn't taken again at once
        Call(ctx, base, actor_recent_value_add, actorHandle, placeBefore, 0u);
        ForgetDestination(ctx, base, Actor(ctx, actorHandle));
        Store32(state + 36, Load32(kNothing));
        return behaviors::kGoOn;
    }
    const uint32_t left = Load16(state + 40) - 1u;
    Store16(state + 40, left);
    if (int16_t(left) > 0)
        return behaviors::kGoOn;
    // It has been sitting here long enough. Note when it was, so that the actor doesn't sit down again right away
    const uint32_t now = Load32(kBehaviorRound);
    Store32(Load32(kPerchRecord) + 8, now);
    Store32(Load32(kPerchRecord2) + 8, now);
    return behaviors::kIsOver;
})

// Chooses a place high up, and sends the actor there.
//   In:  r3 actorHandle: the actor {.., +60 (byte) 1 = it decides anew, .., +2012 (2 bytes) how often it has found no way}
//        r4 state: the behavior's state: {.., +36 the place}
//   Out: r3 = 1 if there is one
H3_REPLACE_INT(82543690, behavior_perch_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kSearchBytes = 5924, kForSitting = 7;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6032);
    const auto Nowhere = [] { return Load32(kNothing); };
    // There is no way to the last place: forget it
    if (Load32(state + 36) != Nowhere() && Short(Actor(ctx, actorHandle) + 2012) > 0)
        Store32(state + 36, Nowhere());
    if (Load8(Actor(ctx, actorHandle) + 60) == 0)
        return 1;
    const uint32_t hasNoWayAt = frame.Address(0), costAt = frame.Address(4), memoryAt = frame.Address(8), search = frame.Address(16);
    Store32(costAt, kNone);
    if (Load32(state + 36) == Nowhere())
    {
        // The search needs a lot of memory; there is a block that all share
        const uint32_t memory = Call(ctx, base, shared_buffer_take);
        Store8(hasNoWayAt, 0);
        Store32(memoryAt, memory);
        // What is looked for {(2 bytes) for what, .., +8, +12 how far away, +16 how far away at most, .., +88 and +91 two switches}
        Call(ctx, base, memory_fill, search, 0u, kSearchBytes);
        Store8(search + 88, 1);
        Store8(search + 91, 1);
        StoreFloat(search + 8, Real(kPerchRadius));
        StoreFloat(search + 12, Real(kPerchRadius));
        StoreFloat(search + 16, Real(kFarthest));
        Store16(search, kForSitting);
        Store32(state + 36, Call(ctx, base, actor_choose_position, actorHandle, search, 0u, costAt, memory, hasNoWayAt));
        Call(ctx, base, shared_buffer_release, memoryAt);
    }
    // Fly there
    if (const uint32_t place = Load32(state + 36); place != Nowhere())
        Store32(state + 36, Call(ctx, base, actor_set_firing_position, actorHandle, place, 0u, Load32(costAt), 0u, 1u));
    if (Load32(state + 36) != Nowhere())
        return 1;
    // Nothing found: don't look again at once
    Store8(Actor(ctx, actorHandle) + 60, 0);
    return 0;
})

// What an actor does each moment while it sits high up: it looks to its enemy if it sees it.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82543800, behavior_perch_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t knownHandle = Load32(actor + 1196);
    if (knownHandle == kNone)
        return ctx.r3.u32;
    // Does it see the enemy, or did it a moment ago (1 or 2)?
    const uint32_t certainty = Load8(TlsElement(ctx, kProps, knownHandle, 60) + 28);
    if (int8_t(certainty) < 1)
        return ctx.r3.u32;
    if (int8_t(certainty) > 2)
        return ctx.r3.u32;
    // Look at the enemy (2), and fire
    LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    Store8(actor + 1636, 1);
    return ctx.r3.u32;
})

// The place where an actor sits can't be used any more.
//   In:  r4 state: the behavior's state: {.., +36 the place, +38}
//        r5 onlySome: 1 if it is only meant for some kinds of places
// (name unconfirmed)
H3_REPLACE_INT(82543878, behavior_perch_forget_place, {
    const uint32_t state = ctx.r4.u32, onlySome = ctx.r5.u32;
    if (True(onlySome))
    {
        if ((uint32_t(Load16(state + 38)) & 0xFFFF8000) == 0)
            return ctx.r3.u32;
        if (Load32(state + 36) == Load32(kPerchPlace))
            return ctx.r3.u32;
    }
    Store32(state + 36, Load32(kNothing));
    return ctx.r3.u32;
})

// Tells whether an actor can cover a friend: both have the same enemy, and the friend still does what it needs cover for.
//   In:  r3 actorHandle: the actor
//        r4 friendHandle: the friend
//        r5 behavior: what the friend does
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(825438B8, behavior_cover_friend_is_possible, {
    const uint32_t actorHandle = ctx.r3.u32, friendHandle = ctx.r4.u32, behavior = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    if (friendHandle == kNone)
        return 0;
    const uint32_t friendKnown = Load32(Actor(ctx, friendHandle) + 1196);
    if (friendKnown == kNone)
        return 0;
    const uint32_t ownKnown = Load32(Actor(ctx, actorHandle) + 1196);
    // 60 bytes for each thing that an actor knows; +12 is the common entry about it
    if (ownKnown == kNone || Load32(TlsElement(ctx, kProps, ownKnown, 60) + 12) != Load32(TlsElement(ctx, kProps, friendKnown,
        60) + 12))
        return 0;
    // Does the friend still do it?
    const uint32_t behaviorDepth = Call(ctx, base, actor_find_behavior_depth, friendHandle, behavior);
    if (int16_t(behaviorDepth) != -1)
        return 1;
    return 0;
})

// Tells how much an actor wants to cover a friend with its fire.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if so, otherwise 0
H3_REPLACE_INT(82543980, behavior_cover_friend_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Covering is a kind of firing to keep the enemy down
    const uint32_t wish = Call(ctx, base, behavior_suppressing_fire_wants, actorHandle);
    if (int16_t(wish) == 0)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    // Somebody has asked this actor for it: +1336 who, +1340 what they do
    const uint32_t isPossible = Call(ctx, base, behavior_cover_friend_is_possible, actorHandle, Load32(actor + 1336),
        uint32_t(Load16(actor + 1340)));
    if (True(isPossible))
        return 3;
    return 0;
})

// Begins to cover a friend, and says so.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 what the friend does, .., +40 the friend}
//   Out: r3 = 1 if it is possible
H3_REPLACE_INT(825439F8, behavior_cover_friend_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t friendHandle = Load32(actor + 1336);
    const uint32_t isPossible = Call(ctx, base, behavior_cover_friend_is_possible, actorHandle, friendHandle,
        uint32_t(Load16(actor + 1340)));
    if (!True(isPossible))
        return 0;
    // Note whom it covers; the request is used up
    Store32(state + 40, friendHandle);
    Store16(state + 36, Load16(actor + 1340));
    const uint32_t line = Load16(actor + 1342);
    Store32(actor + 1336, kNone);
    // Say the line that belongs to it (+1342)
    if (line != 0xFFFF)
        Call(ctx, base, actor_say_for_clump, actorHandle, line, Load32(Actor(ctx, Load32(state + 40)) + 20), 4u);
    const uint32_t actor2 = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actor2);
    return 1;
})

// Tells whether an actor still covers its friend.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 what the friend does, .., +40 the friend}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82543AD8, behavior_cover_friend_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // (-2: the behavior goes on, -1: it is over)
    const uint32_t isPossible = Call(ctx, base, behavior_cover_friend_is_possible, actorHandle, Load32(state + 40),
        uint32_t(Load16(state + 36)));
    if (True(isPossible))
        return behaviors::kGoOn;
    return behaviors::kIsOver;
})

// The friend is gone.
//   In:  r4 state: the behavior's state: {.., +40 the friend}
//        r5 friendHandle: who is gone
// (name unconfirmed)
H3_REPLACE_INT(82543DA0, behavior_cover_friend_forget, {
    const uint32_t state = ctx.r4.u32, friendHandle = ctx.r5.u32;
    if (Load32(state + 40) != friendHandle)
        return ctx.r3.u32;
    Store32(state + 40, kNone);
    return ctx.r3.u32;
})

// Chooses the best place on an enemy's vehicle that an actor can jump on, to throw out who sits there.
//   In:  r3 actorHandle: the actor
//        r4 the vehicle
//        r5 vehicleAt: 0, or where to put the vehicle that has the place
//        r6 seatAt: 0, or where to put the place
//        r7 victimSeatAt: 0, or where to put the seat that is attacked
//        r8 isLargeAt: 0, or where to put whether the actor is a large one
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82543DB8, actor_choose_seat_to_board, {
    const uint32_t actorHandle = ctx.r3.u32, vehicle = ctx.r4.u32, vehicleAt = ctx.r5.u32, seatAt = ctx.r6.u32, victimSeatAt = ctx.r7.u32;
    const uint32_t isLargeAt = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 976);
    constexpr uint32_t kSeatSize = 12, kMostSeats = 64, kIsForBoarding = 1u << 11, kVictimSeat = 66;
    constexpr uint32_t kLargeOnesDiffer = 1, kIsLarge = 0x200, kIsFriend = 0x10;  // bits
    const uint32_t actor = Actor(ctx, actorHandle), character = Load32(actor + 92);
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, character);
    // The settings for boarding may lie in the character itself, or in one that it is made from (+16)
    uint32_t boarding = 0;
    for (uint32_t next = character; next != kNone; next = Load32(TagData(next) + 16))
    {
        if (const uint32_t definition = TagData(next); int32_t(Load32(definition + 324)) > 0)
        {
            boarding = Load32(definition + 328);
            break;
        }
    }
    // Large actors (Brutes, Hunters) board in their own way
    uint32_t isLarge = 0;
    if ((Load32(boarding) & kLargeOnesDiffer) != 0)
        isLarge = Load8(actor + 825) != 0 || (movement != 0 && (Load32(movement) & kIsLarge) != 0) ? 1 : 0;

    // Make a list of all seats: 12 bytes each {vehicle, +4 seat, +8 its definition}
    const uint32_t countAt = frame.Address(0), choice = frame.Address(16), seats = frame.Address(64);
    Store16(countAt, 0);
    Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMostSeats, 0u);
    const int32_t count = Short(countAt);
    uint32_t best = 0;
    double bestValue = Real(kZero);
    for (uint32_t i = 0; int32_t(i) < count; ++i)
    {
        const uint32_t entry = seats + i * kSeatSize, seatVehicle = Load32(entry), definition = Load32(entry + 8);
        // Only places to board from. Each says which seat is attacked from there; if it does, somebody must sit in that one
        if ((Load32(definition) & kIsForBoarding) == 0)
            continue;
        const uint32_t seat = Load16(entry + 4), victimSeat = Load16(definition + kVictimSeat);
        uint32_t victim = kNone;
        if (victimSeat != 0xFFFF)
        {
            victim = Call(ctx, base, unit_rider_in_seat, seatVehicle, victimSeat);
            if (victim == kNone)
                continue;
        }
        // How good is the place for this actor? {.., +36 the value}
        if (!True(Call(ctx, base, actor_consider_vehicle_seat, actorHandle, seatVehicle, seat, isLarge, choice)))
            continue;
        double value = Real(choice + 36);
        if (Load16(definition + kVictimSeat) == 0xFFFF)
            value = Single(value * Real(kHalf));  // a place from which nobody can be thrown out counts half
        else
        {
            // The actor must know who sits there, and it must not be a friend
            const uint32_t prop = Call(ctx, base, actor_find_prop_of_object, actorHandle, victim, 0u, 0u);
            if (prop == kNone || (Load8(TlsElement(ctx, kProps, prop, 60) + 31) & kIsFriend) != 0)
                continue;
        }
        if (value > bestValue)
        {
            bestValue = value;
            best = entry;
        }
    }
    if (best == 0)
        return 0;
    // Hand over everything that was asked for
    if (vehicleAt != 0)
        Store32(vehicleAt, Load32(best));
    if (seatAt != 0)
        Store16(seatAt, Load16(best + 4));
    if (victimSeatAt != 0)
        Store16(victimSeatAt, Load16(Load32(best + 8) + kVictimSeat));
    if (isLargeAt != 0)
        Store8(isLargeAt, isLarge);
    return 1;
})

// Chooses a place on the enemy's vehicle for the behavior.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 who sits there, +40 the vehicle, +44 which part of it, +48, +52 the place, +54 the
//          seat, .., +58}
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82544260, behavior_vehicle_board_choose, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // Nothing chosen yet
    Store32(frame.Address(8), kNone);
    Store16(frame.Address(4), kNone);
    Store16(frame.Address(2), kNone);
    const uint32_t knownHandle = Load32(Actor(ctx, actorHandle) + 1196);
    Store8(frame.Address(0), 0);
    const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60);
    // Where did it see the enemy last? If it follows the enemy itself (+20), it knows it better
    const uint32_t trackingHandle = Load32(known + 20);
    const uint32_t lastState = trackingHandle != kNone ? TlsElement(ctx, kTrackings, trackingHandle, 256) + 4 : TlsElement(ctx, kTargets,
        Load32(known + 12), 196) + 84;
    const uint32_t seatToBoard = Call(ctx, base, actor_choose_seat_to_board, actorHandle, Load32(lastState + 68), frame.Address(8),
        frame.Address(4), frame.Address(2), frame.Address(0));
    if (!True(seatToBoard))
        return 0;
    const uint32_t victimSeat = Load16(frame.Address(2));
    const uint32_t seatVehicle = Load32(frame.Address(8));
    uint32_t victimKnown = kNone;
    if (victimSeat != 0xFFFF)
    {
        // Who sits in the seat that is attacked, and what does the actor know about them?
        const uint32_t isPossible = Call(ctx, base, unit_rider_in_seat, seatVehicle, victimSeat);
        victimKnown = Call(ctx, base, actor_find_prop_of_object, actorHandle, isPossible, 0u, 0u);
    }
    Store32(state + 36, victimKnown);
    const uint32_t vehicle = Load32(lastState + 68);
    const uint32_t seat = Load16(frame.Address(4));
    const uint32_t isLarge = Load8(frame.Address(0));
    // Note all of it for the behavior
    Store32(state + 44, seatVehicle);
    Store16(state + 54, victimSeat);
    Store32(state + 40, vehicle);
    Store16(state + 52, seat);
    Store8(state + 58, isLarge);
    Store32(state + 48, kNone);
    return 1;
})

// Begins to board the vehicle of the enemy.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state
//   Out: r3 = 1 if there is a place
H3_REPLACE_INT(825443B0, behavior_vehicle_board_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isPossible = Call(ctx, base, behavior_vehicle_board_choose, actorHandle, state);
    uint32_t answer = 0;
    if (True(isPossible))
    {
        // Nothing has happened yet
        Store8(state + 56, 0);
        Store8(state + 57, 0);
        Store8(state + 59, 0);
        Store16(state + 72, 0);
        answer = 1;
    }
    const uint32_t actor = Actor(ctx, actorHandle);
    // (4: the actor is busy with boarding)
    Store16(actor + 1188, uint32_t(Load16(actor + 1188)) | 4);
    return answer;
})

// Ends boarding: the actor jumps off if it still hangs on the vehicle.
//   In:  r3 actorHandle: the actor
//   Out: r3 = nothing of use
H3_REPLACE_INT(82544420, behavior_vehicle_board_end, {
    const uint32_t actorHandle = ctx.r3.u32, actor = Actor(ctx, actorHandle), unit = Load32(actor + 20), data = Data(ctx, unit);
    constexpr uint32_t kSeatBytes = 228, kIsForBoarding = 1 << 11, kWantsToBoard = 4;
    GuestFrame frame(ctx, base, 64);
    // Does it sit on a vehicle, in a seat that is for boarding?
    const uint32_t vehicle = Load32(data + 16), seat = SignedShort(data + 582);
    if (vehicle != kNone && seat != kNone)
        if (const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676); (Load32(seats + seat * kSeatBytes) & kIsForBoarding) != 0)
        {
            // Which places of the two hang together? If it is the one for boarding ("board"), it leaves by itself
            const uint32_t ownPlace = frame.Address(4), vehiclesPlace = frame.Address(0);
            Store32(ownPlace, kNone);
            Store32(vehiclesPlace, kNone);
            Call(ctx, base, object_get_attachment_pair, unit, ownPlace, vehiclesPlace);
            // Jump off, or if that can't be, let go at once
            if (Load32(vehiclesPlace) != names::kBoard && !True(Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleExit)))
                Call(ctx, base, unit_begin_plain_task, Load32(actor + 20), actions::kVehicleExitImmediate);
        }
    Store16(actor + 1188, Load16(actor + 1188) & ~kWantsToBoard);
    const uint32_t actorNow = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actorNow);
    return actorNow + 1724;
})

// The vehicle is gone.
//   In:  r4 state: the behavior's state: {.., +40 the vehicle, +44 which part of it}
//        r5 object: what is gone
// (name unconfirmed)
H3_REPLACE_INT(82544CA8, behavior_vehicle_board_forget, {
    const uint32_t state = ctx.r4.u32, object = ctx.r5.u32;
    if (Load32(state + 40) != object && Load32(state + 44) != object)
        return ctx.r3.u32;
    Store32(state + 40, kNone);
    return ctx.r3.u32;
})

// Tells whether the body of an actor has the two places from which it can pull itself to something.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82544CD0, actor_has_grapple_markers, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t unit = Load32(actor + 20);
    if (unit == kNone)
        return 0;
    // The game calls them the targets of the left and the right thruster
    const uint32_t count = Call(ctx, base, object_markers_get, unit, names::kLThrusterTarget, frame.Address(0), 1u, 0u);
    if (int16_t(count) == 0)
        return 0;
    const uint32_t count2 = Call(ctx, base, object_markers_get, Load32(actor + 20), names::kRThrusterTarget, frame.Address(0), 1u, 0u);
    if (int16_t(count2) != 0)
        return 1;
    return 0;
})
