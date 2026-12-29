// More of what AI characters do one after another: get into and out of vehicles together, stay near a vehicle and follow it, circle around an
// enemy with a vehicle, act together, and wake up when something happens.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/string_names.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820A9D08, team_get_allegiance_kind);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820B67E0, actor_behavior_choose_child);
H3_GAME_FUNCTION(820C2288, actor_test_danger);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);
H3_GAME_FUNCTION(820C94A0, path_find_obstacle);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D0528, actor_test_way_for_objects);
H3_GAME_FUNCTION(820D0840, points_group_by_distance);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211BDE8, actor_collect_firing_points);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8250B200, ai_direction_from_flags);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(825174E0, actor_jump_to_point);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251B420, vehicle_count_seats_for_ai);
H3_GAME_FUNCTION(8251B568, vehicle_get_size_class);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(825424E8, actor_get_place_at_object);
H3_GAME_FUNCTION(82542BB8, actors_near_and_search_ending);
H3_GAME_FUNCTION(825484D8, actor_command_script_is_done);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(82558F60, joint_state_new);
H3_GAME_FUNCTION(82559018, joint_state_try_to_join);
H3_GAME_FUNCTION(82559218, reservation_close);
H3_GAME_FUNCTION(82561BB8, places_add_moving_cover);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(82564ED8, actor_say_for_clump);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    namespace behaviors = h3::native::behaviors;
    namespace speech = h3::native::speech;
    using h3::native::ai::wishes::LookAt;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kSquadSize = 176, kJointSize = 204;
    constexpr uint32_t kTwo = 0x820242D8, kFour = 0x8202A1A4, kTen = 0x82022850, kSixteen = 0x82022BA0, kHundred = 0x82022BA4;
    constexpr uint32_t kOneAndHalf = 0x82026484, kTenth = 0x82022DBC;
    constexpr uint32_t kUpVector = 0x8203AAE4;         // (0, 0, 1)
    constexpr uint32_t kNoFiringPosition = 0x8272D274;
    constexpr uint32_t kNoneShort = 0xFFFF;

    // One of those that an actor knows
    uint32_t Known(const PPCContext& ctx, uint32_t id) { return TlsElement(ctx, kProps, id, 60); }

    // How many ticks a time in seconds is, rounded
    uint32_t Ticks(const PPCContext& ctx, uint32_t secondsAt)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return uint32_t(ppc::Fctiwz(Single(perSecond * Real(secondsAt) + Real(kHalf))));
    }

    // Lets an actor stand still and forget its path
    void ForgetPath(PPCContext& ctx, uint8_t* base, uint32_t actor)
    {
        Store8(actor + 1836, 0);
        Store32(actor + 1892, kNone);
        for (const uint32_t offset : { 1896u, 2012u, 2014u, 1828u })
            Store16(actor + offset, 0);
        Call(ctx, base, destination_initialize, actor + 1724);
    }

    // How far two places are from each other, squared. The game adds the parts in a different order from place to place
    double SquareSum(double first, double second, double third)
    {
        return Single(third * third + Single(second * second + Single(first * first)));
    }
}

// Lets an actor say something when it has got into a vehicle: as its driver, as its gunner, or as a passenger.
//   In:  r3 handle: the actor: {.., +1360 the vehicle, +1364 the object with the seat, .., +1374 the seat}
//        r4 state: what this behavior remembers
//   Out: r3 = 1
// (name from the game's own list of behaviors: "enter_vehicle")
H3_REPLACE_INT(8253E690, behavior_enter_vehicle_begin, {
    constexpr uint32_t kSeatSize = 228, kIsDriver = 1 << 2, kIsGunner = 1 << 3;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 32);
    Store16(state + 42, 0);
    Store16(state + 40, 0);
    // What kind of seat is it?
    const uint32_t seats = Load32(TagData(Load32(Data(ctx, Load32(actor + 1364)))) + 676);
    const uint32_t bits = Load32(seats + uint32_t(Short(actor + 1374)) * kSeatSize);
    uint32_t line = (bits & kIsGunner) != 0 ? speech::kGetsInAsGunner : speech::kGetsInAsPassenger;
    if ((bits & kIsDriver) != 0)
    {
        // Is anybody there to whom the driver can talk?
        if (int16_t(Call(ctx, base, vehicle_count_seats_for_ai, Load32(actor + 1360))) <= 1)
            return 1;
        line = speech::kGetsInAsDriver;
    }
    Call(ctx, base, actor_say, handle, line, Load32(actor + 1360));
    return 1;
})

// Finds a place to which a character can go to get to a vehicle. If the vehicle is between it and that place, it has to go around:
// then this is a place at its other side.
//   In:  r3 handle: the actor
//        r4 the vehicle
//        r5 place: the place at the vehicle
//        r6 answer: where to put the answer (16 bytes)
//        r7 groundTo: where to put its part of the ground, or 0
//        r8 detourTo: where to put whether it has to go around, or 0 (1 byte)
//        r9 flies: 1 if the character flies
//   Out: r3 = 1 if there is such a place
// (name unconfirmed)
H3_REPLACE_INT(8253ECE8, vehicle_find_way_place, {
    constexpr uint32_t kFlyingVehicle = 2, kIsFlat = 1 << 12;
    // It ignores small things, leaps over larger ones, runs through some, and follows others
    constexpr uint32_t kAbilities = h3::native::obstacles::kIgnoresSmall | h3::native::obstacles::kLeaps |
        h3::native::obstacles::kSmashes | h3::native::obstacles::kFollows;
    constexpr uint32_t kReach = 0x820224F4, kLeastWidth = 0x8203385C, kThird = 0x820340AC;  // 1.1, 0.2, 0.33
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, place = ctx.r5.u32, answer = ctx.r6.u32, groundTo = ctx.r7.u32;
    const uint32_t detourTo = ctx.r8.u32, actor = Actor(ctx, handle);
    const bool flies = True(ctx.r9.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5664);
    const uint32_t target = frame.Address(64), way = frame.Address(80), direction = frame.Address(104), found = frame.Address(80);
    const uint32_t settings = frame.Address(128), group = frame.Address(352);
    const double zero = Real(kZero), placeX = Real(place), placeY = Real(place + 4), placeZ = Real(place + 8);
    bool isDetour = false, isFound = false;
    const auto HasNoGround = [&] {
        Store16(answer + 12, kNoneShort);
        Store16(answer + 14, kNoneShort);
    };
    // Finds the ground below a place. The answer is made of two halves: which part of the level, and which sector there
    const auto GroundBelow = [&](uint32_t from, uint32_t pointTo, uint32_t room) {
        Store16(room + 32, kNoneShort);
        ctx.f1.f64 = Real(kHalf);
        return Call(ctx, base, ground_find_along, from, kUpVector, pointTo, room);
    };

    // Goes around: how far does it get from the place at the vehicle?
    const auto GoAround = [&](double wayX, double wayY) {
        const double moveX = Single(Real(target) - placeX), moveY = Single(Real(target + 4) - placeY);
        const double distance = Single(std::sqrt(Single(moveY * moveY + Single(moveX * moveX))));
        if (!(distance > zero))
            return;
        const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
        double width = movement != 0 ? Real(movement + 4) : zero;
        const uint32_t ground = GroundBelow(place, 0, frame.Address(256));
        StoreFloat(direction, wayX);
        StoreFloat(direction + 4, wayY);
        StoreFloat(direction + 8, zero);
        if (!(width > Real(kLeastWidth)))
            width = Real(kLeastWidth);
        // On which side of the ground does it walk? Some creatures walk on walls
        uint32_t axis = 2;
        bool isPositive = true;
        Call(ctx, base, actor_update_own_location, handle);
        if (True(Call(ctx, base, pathfinding_sector_reference_valid, actor + 936)))
        {
            Store32(way, Load32(actor + 936));
            const uint32_t paths = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(way)));
            const uint32_t bits = uint32_t(Short(Load32(paths + 4) + uint32_t(Short(way + 2)) * 8));
            if ((bits & kIsFlat) != 0)
                Copy(way, kUpVector, 12);
            else
                Call(ctx, base, ai_direction_from_flags, bits, way);
            const double x = std::fabs(Real(way)), y = std::fabs(Real(way + 4)), z = std::fabs(Real(way + 8));
            if (z < y || z < x)
                axis = y < x ? 0 : 1;
            isPositive = Real(way + axis * 4) > zero;
        }
        const uint32_t side = isPositive ? 1 : 0;
        // Look for what is in its way
        for (uint32_t i = 0; i < 10; i += 2)
            Store16(group + i, 0);
        Call(ctx, base, actor_get_pathfinding_settings, handle, settings);
        Store32(frame.Address(44), kNone);
        Store32(frame.Address(28), 0);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(36), Load32(actor + 20));
        Store32(frame.Address(20), kZeroVector);
        ctx.f1.f64 = Real(kTen);
        Call(ctx, base, actor_test_way_for_objects, handle, kAbilities, axis, side, settings, group, 0u, actor + 856);
        ctx.f1.f64 = width;
        Call(ctx, base, points_group_by_distance, group);
        Store32(frame.Address(52), 0);
        Store8(frame.Address(47), 0);
        Store32(frame.Address(60), found);
        Store32(frame.Address(4), direction);
        Store8(frame.Address(39), 0);
        Store8(frame.Address(31), 1);
        ctx.f1.f64 = width;
        ctx.f2.f64 = distance;
        Call(ctx, base, path_find_obstacle, 0u, group, kNone, axis, side, place, ground, Load32(kUsualPathSettings));
        // It must get far enough, and end on the ground
        const double reached = Real(found);
        if (!(reached > Single(distance * Real(kThird))) || !True(Call(ctx, base, pathfinding_sector_reference_valid, found + 4)))
            return;
        isFound = true;
        HasNoGround();
        const double x = Single(reached * wayX + Real(place)), y = Single(reached * wayY + Real(place + 4));
        const double z = Single(reached * zero + Real(place + 8));
        StoreFloat(answer, x);
        StoreFloat(answer + 4, y);
        StoreFloat(answer + 8, z);
        if (groundTo != 0)
            Store32(groundTo, Load32(found + 4));
    };

    if (flies)
    {
        // From above, unless it is there already
        const double x = Single(Real(actor + 856) - placeX), y = Single(Real(actor + 860) - placeY);
        isDetour = Single(std::sqrt(Single(y * y + Single(x * x)))) > Real(kTwo);
        Copy(answer, place, 12);
        if (isDetour)
            StoreFloat(answer + 8, Single(placeZ + Real(kOne)));
        HasNoGround();
        isFound = true;
    }
    else
    {
        Copy(way, kZeroVector, 8);
        Copy(target, place, 12);
        // One can walk through below a flying vehicle
        if (Call(ctx, base, vehicle_get_physics_type, vehicle) != kFlyingVehicle)
        {
            // Is the place behind the vehicle, seen from the character?
            const uint32_t data = Data(ctx, vehicle);
            const double x = Single(placeX - Real(actor + 856)), y = Single(placeY - Real(actor + 860));
            const double centerX = Real(data + 32), centerY = Real(data + 36);
            StoreFloat(way, Single(placeX - centerX));
            StoreFloat(way + 4, Single(placeY - centerY));
            Call(ctx, base, vector2d_normalize, way);
            if (Single(y * y + Single(x * x)) > zero && Single(y * Real(way + 4) + Single(x * Real(way))) > zero)
            {
                isDetour = true;
                const double reach = Single(Real(data + 44) * Real(kReach));
                StoreFloat(target, Single(reach * Real(way) + centerX));
                StoreFloat(target + 4, Single(reach * Real(way + 4) + centerY));
            }
        }
        if (isDetour)
            GoAround(Real(way), Real(way + 4));
        else
        {
            const uint32_t ground = GroundBelow(target, answer, frame.Address(160));
            Store32(way, ground);
            isFound = True(Call(ctx, base, pathfinding_sector_reference_valid, way));
            if (isFound && groundTo != 0)
                Store32(groundTo, ground);
        }
    }
    // Tell whether it is a way around
    if (detourTo != 0)
        Store8(detourTo, isDetour ? 1 : 0);
    return isFound ? 1 : 0;
})

// The driver of a vehicle fetches somebody: offers a player a ride as soon as they are near, and drives closer as long as that one is far
// away.
//   In:  r3 handle: the driver: {.., +60 (byte) it has to stay in its area, .., +904 its vehicle, .., +1488 its place}
//        r4 state: what this behavior remembers: {.., +36 whom it fetches, +40 (byte) it has offered the ride, +41 (byte) it has come
//          closer}
//   Out: r3 = 1 if it goes on with this
// (name from the game's own list of behaviors: "vehicle_pickup")
H3_REPLACE_INT(82540010, behavior_vehicle_pickup_decide, {
    constexpr uint32_t kIsGunnersSeat = 3, kMostSeats = 64, kWasOffered = 1;
    constexpr uint32_t kRequestSize = 5924, kNearSomething = 4;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7008);
    const uint32_t shortAt = frame.Address(0), originAt = frame.Address(8);
    const auto Passenger = [&] { return Load32(state + 36); };
    const uint32_t passenger = Passenger();
    Call(ctx, base, object_get_origin, passenger, originAt);
    const double x = Real(originAt), y = Real(originAt + 4), z = Real(originAt + 8);
    const double distance = SquareSum(Single(Real(actor + 860) - y), Single(Real(actor + 864) - z), Single(Real(actor + 856) - x));

    if (distance < Real(kSixteen) && Load8(state + 40) == 0 && Load8(state + 41) != 0 && Load32(Data(ctx, passenger) + 380) != kNone)
    {
        // It is a player, and near enough to talk to them. Is the seat behind the gun of its own vehicle free?
        const uint32_t seats = frame.Address(176);
        Store16(shortAt, 0);
        Call(ctx, base, vehicle_list_seats, Load32(actor + 904), seats, shortAt, kMostSeats, 0u);
        const int32_t count = Short(shortAt);
        bool needsGunner = false;
        for (int32_t i = 0; i < count && !needsGunner; ++i)
        {
            const uint32_t object = Load32(seats + uint32_t(i) * 12), seat = Load16(seats + uint32_t(i) * 12 + 4);
            needsGunner = True(Call(ctx, base, unit_seat_test_flag, object, seat, kIsGunnersSeat)) &&
                      Call(ctx, base, unit_rider_in_seat, object, seat) == kNone;
        }
        // "I could use a gunner!", or "Want a ride?". It remembers that this one has got an offer
        if (True(Call(ctx, base, actor_say, handle, needsGunner ? speech::kNeedsGunner : speech::kOffersRide, Passenger())))
            if (const uint32_t known = Call(ctx, base, actor_find_prop_of_object, handle, Passenger(), 0u, 0u); known != 0)
            {
                const uint32_t bits = TlsElement(ctx, kTargets, Load32(Known(ctx, known) + 12), 196) + 48;
                Store16(bits, Load16(bits) | kWasOffered);
            }
        Store8(state + 40, 1);
    }
    // It has a place, and is content with it
    if (Load8(actor + 60) == 0)
        return 1;
    // (Squared: 2 units) It is there
    if (distance < Real(kFour))
    {
        ForgetPath(ctx, base, actor);
        return 1;
    }
    if (!(distance > Real(kSixteen)))
        return 1;

    // Look for a place near them
    const uint32_t request = frame.Address(944);
    Call(ctx, base, memory_fill, request, 0u, kRequestSize);
    StoreFloat(request + 120, Real(kTen));
    Store8(request + 21, 1);
    Store8(request + 117, 1);
    Store16(request, kNearSomething);
    Copy(request + 124, originAt, 12);
    Store32(request + 112, Load32(request + 112) + 1);
    const uint32_t buffer = Call(ctx, base, shared_buffer_take);
    const uint32_t fromAt = frame.Address(4), bufferAt = frame.Address(20), point = frame.Address(32);
    Store8(shortAt, 0);
    Store32(bufferAt, buffer);
    Store32(fromAt, kNone);
    const auto IsPlace = [](uint32_t position) { return position != Load32(kNoFiringPosition); };
    // Takes the best place, if it is nearer to them than the vehicle is now
    const auto GoCloser = [&] {
        uint32_t position = Call(ctx, base, actor_choose_position, handle, request, point, fromAt, buffer, shortAt);
        if (!IsPlace(position))
            return false;
        const double left = SquareSum(Single(Real(point + 16) - y), Single(Real(point + 20) - z), Single(Real(point + 12) - x));
        if (left < distance && position != Load32(actor + 1488))
        {
            const uint32_t path = Load8(shortAt) != 0 ? buffer : 0;
            position = Call(ctx, base, actor_set_firing_position, handle, position, point, Load32(fromAt), path, 1u);
            if (!IsPlace(position))
                return false;
            Store8(state + 41, 1);
        }
        return true;
    };
    bool goesOn = true;
    if (!GoCloser())
    {
        // It can't get there. If that one is far away, they shall not wait for this vehicle any longer
        Store8(actor + 60, 0);
        if (distance > Real(kHundred))
            if (const uint32_t their = Load32(Data(ctx, Passenger()) + 364); their != kNone)
            {
                Call(ctx, base, actor_set_vehicle_to_enter, their, kNone, 0u);
                goesOn = false;
            }
    }
    Call(ctx, base, shared_buffer_release, bufferAt);
    return goesOn ? 1 : 0;
})

// What an actor does while it is ready for a fight: the best of the behaviors for that, with its eyes on its enemy if it has one.
//   In:  r3 handle: the actor: {.., +1196 its enemy, or -1}
//        r4 state: what this behavior remembers
//   Out: r3 = which behavior
// (name from the game's own list of behaviors: "ready")
H3_REPLACE_INT(82541148, behavior_ready_decide, {
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 32);
    const uint32_t child = Call(ctx, base, actor_behavior_choose_child, handle, state);
    Call(ctx, base, actor_stay_here, handle);
    if (Load32(actor + 1196) != kNone)
    {
        LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    }
    return child;
})

// Lets several actors turn a vehicle over together that lies on its back.
//   In:  r3 handle: the actor: {.., +1360 the vehicle}
//        r4 state: what this behavior remembers: {.., +44 (byte) it begins just now}
//   Out: r3 = what they do together, or -1
// (name from the game's own list of behaviors: "vehicle_flip")
H3_REPLACE_INT(825416E8, behavior_vehicle_flip_join, {
    constexpr uint32_t kFlipVehicle = behaviors::kVehicleFlip;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 96);
    const uint32_t search = frame.Address(0);
    const auto Joint = [&](uint32_t id) { return TlsElement(ctx, tls::kJointStates, id, kJointSize); };
    const auto Vehicle = [&] { return Load32(actor + 1360); };
    // Does somebody do so already with the same vehicle? Then join
    Store32(search, handle);
    Store16(search + 6, kFlipVehicle);
    Store16(search + 4, kNoneShort);
    Store8(search + 8, 0);
    uint32_t together = kNone;
    while (const uint32_t other = Call(ctx, base, actor_slot_iterator_next, search))
    {
        if (Load32(Joint(Load32(other + 8)) + 144) != Vehicle() && Vehicle() != kNone)
            continue;
        together = Call(ctx, base, joint_state_try_to_join, handle, other, state);
        if (together != kNone)
            break;
    }
    // Nobody: then this one begins with it
    if (together == kNone)
    {
        if (Vehicle() == kNone)
            return kNone;
        together = Call(ctx, base, joint_state_new, handle, kFlipVehicle, state);
        if (together == kNone)
            return kNone;
    }
    // Tell the others which vehicle it is, and how large
    if (Load8(state + 44) != 0)
    {
        const uint32_t joint = Joint(together);
        Store16(joint + 148, 0);
        Store16(joint + 164, 0);
        Store32(joint + 144, Vehicle());
        Store16(joint + 150, Call(ctx, base, vehicle_get_size_class, Vehicle()));
    }
    // It has no place at the vehicle yet
    Store16(state + 68, kNoneShort);
    Store16(state + 70, 0);
    return together;
})

// Lets an actor leap onto the thing behind which its enemy hides. Until then it looks at that thing.
//   In:  r3 handle: the actor: {.., +823 (byte) is busy with its body, .., +1208 the thing that the enemy uses as cover}
//        r4 state: what this behavior remembers: {.., +36 (byte) it has begun to leap, +37 (byte) it has leapt, .., +40 which thing}
//   Out: r3 = a leftover, which nobody uses
// (name from the game's own list of behaviors: "leap_on_cover")
H3_REPLACE_INT(82542AA0, behavior_leap_on_cover_act, {
    constexpr uint32_t kIsOnGround = 0;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 48);
    const auto What = [&] { return Load32(state + 40); };
    const bool looks = Load32(actor + 1208) == What() || Load8(state + 37) != 0;
    if (!looks || Load8(state + 36) != 0 || Load8(Data(ctx, Load32(actor + 20)) + 154) != kIsOnGround || What() == kNone)
    {
        // Not now: just look at the enemy
        LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
        return handle;
    }
    LookAt(actor, wishes::kTurns, wishes::kObject, What());
    const uint32_t direction = frame.Address(0);
    // Up there, as soon as there is a way to jump
    if (True(Call(ctx, base, actor_get_place_at_object, handle, What(), direction))
        && True(Call(ctx, base, actor_jump_to_point, handle, direction, 0u)))
    {
        Store8(actor + 823, 1);
        Store8(state + 36, 1);
    }
    return ctx.r3.u32;
})

// Actors that hide wait for each other, so that they come out of their cover together. This tells whether they still wait.
//   In:  r3 handle: the actor: {.., +1196 its enemy}
//        r4 state: what this behavior remembers: {.., +36 what they do together, .., +48 (2 bytes) ticks that it still waits}
//   Out: r3 = -2 while it waits, -1 when it is over
// (name from the game's own list of behaviors: "group_emerge")
H3_REPLACE_INT(82542D88, behavior_group_emerge_check, {
    constexpr uint32_t kMembers = 10, kMemberSize = 12;  // {+4 who, +8 how far that one is}
    constexpr int32_t kComes = 0, kIsReady = 3;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, Load32(state + 36), kJointSize);
    if (Load32(actor + 1196) == kNone)
        return behaviors::kIsOver;
    // Not when the enemy has seen it. The upper half of the byte says how sure it is of that
    const uint32_t known = Known(ctx, Load32(actor + 1196));
    if (Byte(known + 30) >= 16 || Byte(known + 6) >= 2)
        return behaviors::kIsOver;
    if (const int32_t left = Short(state + 48); left > 0)
    {
        Store16(state + 48, uint32_t(left - 1));
        return left > 1 ? behaviors::kGoOn : behaviors::kIsOver;
    }
    int32_t coming = 0, ready = 0;
    for (uint32_t i = 0; i < kMembers; ++i)
    {
        const uint32_t who = Load32(joint + i * kMemberSize + 4);
        const int32_t progress = Short(joint + i * kMemberSize + 8);
        if (who == kNone)
            continue;
        if (progress == kIsReady)
            ++ready;
        else if (progress == kComes)
        {
            // Who is too far away doesn't take part
            if (True(Call(ctx, base, actors_near_and_search_ending, handle, who, 0u, 0u)))
                ++coming;
            else
                Call(ctx, base, reservation_close, Load32(state + 36), i);
        }
    }
    if (coming == 0)
    {
        // All are there. "Ready?" A short moment, then they begin
        Store16(state + 48, Ticks(ctx, kOneAndHalf));
        if (ready > 1)
            Call(ctx, base, actor_say_for_clump, handle, speech::kReady, kNone, 4u);
        return behaviors::kGoOn;
    }
    return int16_t(Short(joint + 126) + coming) < 2 ? behaviors::kIsOver : behaviors::kGoOn;
})

// Tells whether an actor goes on with what the level's makers have chosen for the time before a fight (sleep, stand guard and so on), or
// has noticed enough to stop.
//   In:  r3 handle: the actor: {.., +770 how alert it is, .., +1352 what it does, .., +1428 how much danger is near}
//        r4 state: what this behavior remembers: {.., +36 (2 bytes) ticks until it reacts}
//   Out: r3 = -1 when it stops, -2 while it goes on
// (name from the game's own list of behaviors: "activity")
H3_REPLACE_INT(82548700, behavior_activity_check, {
    constexpr uint32_t kKinds = 0x820237B0, kKindSize = 16;            // {+8 how deep it is in that}
    constexpr uint32_t kSleeps = 0, kStandsGuard = 3, kNeverWakes = 10;
    constexpr uint32_t kAlertNeeded = 0x8272F784, kAllegianceKinds = 0x8272F78C, kAlertOfTeams = 0x8272C808;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);

    // Says whether it stops
    const auto Update = [&] {
        if (Load16(actor + 1352) == kNoneShort || !True(Call(ctx, base, actor_command_script_is_done, handle)))
            return true;
        // A script that it follows may forbid to wake up
        const uint32_t script = Load32(Actor(ctx, handle) + 2688);
        if (script != kNone && Load8(TlsElement(ctx, tls::kCommandScripts, script, 392) + 335) != 0)
            return false;
        const uint32_t kind = Load32(kKinds + uint32_t(Short(actor + 1352)) * kKindSize + 8);
        const int32_t needed = Short(kAlertNeeded + kind * 2);
        int32_t reactsAt = needed;
        if (Load32(actor + 48) != kNone)
        {
            const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(actor + 48), kSquadSize);
            if (True(Call(ctx, base, objective_task_reference_valid, squad)))
            {
                // What its task says about how alert it is there
                const uint32_t objective = Load32(Load32(kScenario) + 1824) + uint32_t(Short(squad + 96)) * 20;
                const uint32_t task = Load32(objective + 12) + uint32_t(Short(squad + 98)) * 204;
                const uint32_t allegiance = Call(ctx, base, team_get_allegiance_kind, uint32_t(Load16(actor + 32)), task);
                const int32_t least = Short(kAlertOfTeams + uint32_t(Short(kAllegianceKinds + allegiance * 2)) * 2);
                if (needed <= least)
                    reactsAt = int16_t(least + 1);
            }
        }

        const int32_t alert = Short(actor + 770);
        if (alert >= needed && (Load32(actor + 1196) != kNone || Short(actor + 1220) > 0))
            return true;
        if (needed < int32_t(kNeverWakes))
        {
            if (const int32_t left = Short(state + 36); left > 0)
            {
                Store16(state + 36, uint32_t(left - 1));
                if (left == 1)
                    return true;
            }
            else if (alert >= reactsAt)
            {
                // In 2 to 5 seconds
                const uint32_t perSecond = TlsSlot(ctx, kGameTime) + 4;
                const double seconds = double((NextRandom(TlsSlot(ctx, kRandomSeed)) >> 30) + 2);
                Store16(state + 36, ToWhole(Single(seconds * Single(double(Short(perSecond))) + Real(kHalf))));
            }
        }
        // Who stands guard stops when it sees an enemy
        if (kind == kStandsGuard)
            for (uint32_t id = Load32(actor + 100); id != kNone; id = Load32(Known(ctx, id) + 36))
                if (Load8(Known(ctx, id) + 6) == 2 && Load8(TlsElement(ctx, kTargets, Load32(Known(ctx, id) + 12), 196) + 45) != 0)
                    return true;
        if (kind != kSleeps && kind != kStandsGuard)
            return false;

        // It braces itself when there is danger
        if (True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
            return false;
        const uint32_t settings = Load32(kGameGlobalsTag);
        bool braces = settings != 0 && int32_t(Load32(settings + 200)) > 0 &&
                           !(Real(actor + 1428) < Single(Real(Load32(settings + 204) + 28) - Real(kTenth)));
        if (!braces && Short(actor + 1220) > 0)
        {
            const uint32_t firstAt = frame.Address(0), secondAt = frame.Address(1);
            Store8(firstAt, 0);
            Store8(secondAt, 0);
            ctx.f1.f64 = Real(kZero);
            braces = True(Call(ctx, base, actor_test_danger, handle, ctx.r4.u32, 0u, firstAt, 0u, secondAt, 0u)) && Load8(firstAt) != 0 &&
                          Load8(secondAt) != 0;
        }
        if (braces)
            Call(ctx, base, actor_make_gesture, handle, names::kBrace, 0u, 0u);
        return false;
    };
    if (!Update())
        return behaviors::kGoOn;
    // (A call can have moved the list of actors)
    const uint32_t actorNow = Actor(ctx, handle);
    for (uint32_t i = 0; i < 3; ++i)
        Store16(actorNow + 1352 + i * 2, kNoneShort);
    return behaviors::kIsOver;
})

// Is somebody nearer to the area in which an actor has to stay than the actor itself?
//   In:  r3 handle: the actor: {.., +48 squad, .., +1360 its vehicle, .., +1452 the moving cover that it uses}
//        r4 place: the place of that one
//        f1 extra: how much farther it may be
//   Out: r3 = 1 if so, or if there is no such area
// (name unconfirmed)
H3_REPLACE_INT(82548C30, actor_area_is_closer_to, {
    constexpr uint32_t kMostPoints = 512, kPointSize = 136;
    const uint32_t handle = ctx.r3.u32, place = ctx.r4.u32, actor = Actor(ctx, handle);
    const double extra = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 69728);
    const uint32_t countAt = frame.Address(0), points = frame.Address(16);
    // Collect the places to which the actor may go
    Store16(countAt, 0);
    const bool hasMovingCover = Load32(actor + 1452) != kNone, drives = Load32(actor + 1360) != kNone;
    if ((!hasMovingCover || !drives) && Load32(actor + 48) != kNone)
        Call(ctx, base, actor_collect_firing_points, handle, Load32(actor + 48), points, countAt, kMostPoints, 0u);
    if (hasMovingCover)
        Call(ctx, base, places_add_moving_cover, handle, points, countAt, kMostPoints, 0u);

    const int32_t count = Short(countAt);
    // How far is each of the two from the nearest of them? (Squared)
    double own = Real(kLargest), theirs = own;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t point = points + uint32_t(i) * kPointSize + 12;
        const auto Far = [&](uint32_t from, uint32_t axis) { return Single(Real(from + axis * 4) - Real(point + axis * 4)); };
        const double ownDistance = SquareSum(Far(actor + 856, 0), Far(actor + 856, 2), Far(actor + 856, 1));
        const double theirDistance = SquareSum(Far(place, 2), Far(place, 0), Far(place, 1));
        if (ownDistance < own)
            own = ownDistance;
        if (theirDistance < theirs)
            theirs = theirDistance;
    }
    // Nearer, or not much farther
    if (count > 0 && theirs < own)
        return 1;
    const double limit = Single(Single(std::sqrt(own)) + extra);
    return Single(std::sqrt(theirs)) < limit || count == 0 ? 1 : 0;
})
