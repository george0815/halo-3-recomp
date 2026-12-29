// What clumps say, what a script sends an actor to, turning and throwing, searching for lost targets, and lists of matches: which file, which
// rank, and why no match can be searched for.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/string_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8208F7E8, wanted_file_step);
H3_GAME_FUNCTION(8208FFC0, network_settings_get);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(820934A8, wanted_file_set_version);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820C21D8, actor_unit_has_equipment_with_ai_type);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(82198E60, place_get_cluster_reference);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355538, unit_animation_available);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C49A0, match_set_file_name);
H3_GAME_FUNCTION(82400C70, user_report_get_state);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(82515218, destination_record_set_point);
H3_GAME_FUNCTION(825153E8, actor_wish_go_to_place);
H3_GAME_FUNCTION(8251B3B8, vehicle_get_next_driver);
H3_GAME_FUNCTION(8251B8E8, walkable_surface_at_point);
H3_GAME_FUNCTION(8251D8E8, actor_can_throw_grenade_at);
H3_GAME_FUNCTION(8251DA98, place_is_free_of_friends);
H3_GAME_FUNCTION(8251DCE8, actor_plan_grenade);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82564C58, clump_line_fits_situation);
H3_GAME_FUNCTION(8256E2B8, actor_get_vehicle_aim_on_turn);
H3_GAME_FUNCTION(8256E7F0, way_is_free_of_obstacles);
H3_GAME_FUNCTION(8256E9F8, flight_way_point_is_in_sight);
H3_GAME_FUNCTION(8256EBC8, area_has_flight_way);
H3_GAME_FUNCTION(8257AE00, match_lists_get_state);
H3_GAME_FUNCTION(8257AE80, match_files_get_state);
H3_GAME_FUNCTION(8257AF18, hopper_find_by_number);
H3_GAME_FUNCTION(8257C3D8, playlist_is_shown);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace motor_states = h3::native::motor_states;  // how a unit moves
    namespace names = h3::native::names;                // the game's own names for parts, animations and values
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kHidesDirection = 1 << 9;

    // A point of a script, by its reference {which set, which point of it}
    uint32_t ScriptPoint(uint32_t reference)
    {
        const uint32_t sets = Load32(Load32(Load32(kScenario) + 1064) + 4);
        return Load32(sets + (reference >> 16) * 52 + 36) + (reference & 0xFFFF) * 60;
    }

    // Reads a text of the most characters that there is room for. If its end is missing, it is cut, and the reader has failed.
    void ReadText(PPCContext& ctx, uint8_t* base, uint32_t reader, uint32_t text, uint32_t size)
    {
        for (uint32_t i = 0; i < size; ++i)
        {
            const uint32_t letter = Call(ctx, base, bitstream_read_bits, reader, 8u);
            Store8(text + i, letter);
            if ((letter & 0xFF) == 0)
                return;
        }
        Store8(text + size - 1, 0);
        Store8(reader + 20, 1);
    }

    // Remembers the first reason to wait and the first reason why it can't be, as long as there is none
    struct Reasons
    {
        uint32_t wait = 0, no = 0;
        void Add(bool mustWait, uint32_t waitReason, bool cannot, uint32_t noReason)
        {
            if (wait == 0 && mustWait)
                wait = waitReason;
            else if (no == 0 && cannot)
                no = noReason;
        }
        uint32_t Result() const { return no != 0 ? no : wait; }
    };
}

// Lets an actor say something about what its clump (the characters who fight together with it) has noticed.
//   In:  r3: the actor
//        r4 what: what about: one of the kinds of spoken lines
//        r5 other: whom it is about, or -1
//        r6 situation: only in this situation of the clump, 1 to 5, or 0 for always
//   Out: r3 = 1 when something was said, else 0
// (name unconfirmed)
H3_REPLACE_INT(82564ED8, actor_say_for_clump, {
    const uint32_t data = Actor(ctx, ctx.r3.u32), what = ctx.r4.u32, other = ctx.r5.u32, situation = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t words = frame.Address(0), clump = Load32(data + 108);
    // Without a body it can't speak
    if (Load32(data + 20) == kNone)
        return 0;
    // Does the line fit what the clump is doing?
    if (situation != 0 && (clump == kNone || !True(Call(ctx, base, clump_line_fits_situation, clump, kNone, situation))))
        return 0;
    // Describe what is said to whom, and let the dialogue choose the words
    Call(ctx, base, speech_event_begin, words, what, Load32(data + 20), other, kNone, kNone, 0u);
    Store32(words + 12, situation);
    return Call(ctx, base, ai_dialogue_say_fitting, words);
})

// Sends an actor to the point that a script names, the way that the script wants it.
//   In:  r3 actor: who
//        r4 order: {(byte) in which way to go, +4 how near is near enough, or how far to throw, .., +36 the point, +40 a second one}
//        r5: the script that the actor follows
//        r6 where to put 1 if it gets out of its vehicle first (byte)
//   Out: r3 = 1 if it is on its way or needn't go, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(825650C0, actor_go_to_script_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kScriptSize = 392, kExact = 4, kKeepsDestination = 1 << 28, kGetsOut = h3::native::actions::kVehicleExit;
    const uint32_t actor = ctx.r3.u32, order = ctx.r4.u32, getsOutAt = ctx.r6.u32, data = Actor(ctx, actor);
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, ctx.r5.u32, kScriptSize);
    GuestFrame frame(ctx, base, 240);
    const uint32_t facing = frame.Address(0), goal = frame.Address(16), between = frame.Address(60);
    // Does the level have this point? Without a body the order counts as done
    if (!True(Call(ctx, base, cs_point_reference_valid, Load32(order + 36))))
        return 0;
    const uint32_t point = ScriptPoint(Load32(order + 36)), unit = Load32(data + 20);
    if (unit == kNone)
        return 1;
    for (uint32_t i = 0; i < 104; i += 4)
        Store32(goal + i, 0);
    // Orders 2 and 18 want it to stand on the point itself
    const bool isExact = Load8(order) == 2 || Load8(order) == 18;
    const uint32_t vehicle = Load32(data + 904);
    // The script may have said how it goes
    Store8(data + 1620, Load8(script + 329));
    if (vehicle != kNone && Load8(data + 899) == 0)
    {
        // It sits in a vehicle, but doesn't drive. If nobody does, it can't get anywhere like that: it gets out
        bool getsOut = True(Call(ctx, base, unit_does_action, unit, kGetsOut));
        if (!getsOut && Call(ctx, base, vehicle_get_next_driver, vehicle, uint32_t(Short(data + 32))) == kNone
            && Load32(Data(ctx, Load32(data + 904)) + 664) == kNone)
        {
            Call(ctx, base, unit_begin_plain_task, Load32(data + 20), kGetsOut);
            getsOut = true;
        }
        if (getsOut)
            Store8(getsOutAt, 1);
    }
    const double zero = LoadFloat(kZero);
    const auto SetExact = [&](bool on) { Store16(goal + 2, on ? Load16(goal + 2) | kExact : Load16(goal + 2) & ~kExact); };
    uint32_t isPossible = 1;
    switch (int8_t(Load8(order)))
    {
    case 1:
    case 2:
    case 3:
    {
        // Over the ground
        isPossible = True(Call(ctx, base, pathfinding_sector_reference_valid, point + 48)) ? 1 : 0;
        if (isPossible == 0)
            break;
        // It has to stop there. Else it only passes by
        const bool stops = isExact || LoadFloat(order + 4) != zero;
        Call(ctx, base, path_point_record_initialize, goal, point + 32, point + 48);
        SetExact(stops);
        if (stops)
            StoreFloat(goal + 32, LoadFloat(order + 4));
        break;
    }
    case 4:
        // To a point, and from there on to the second one
        isPossible = True(Call(ctx, base, pathfinding_sector_reference_valid, point + 48)) ? 1 : 0;
        if (isPossible == 0)
            break;
        Call(ctx, base, vector3d_from_angles, facing, point + 52);
        Call(ctx, base, path_point_record_initialize, goal, point + 32, point + 48);
        isPossible = Call(ctx, base, actor_wish_go_to_place, goal, actor, point + 32, facing, Load32(order + 40));
        break;
    case 17:
    case 18:
    case 19:
        // Straight there
        Call(ctx, base, destination_record_set_point, goal, point + 32);
        SetExact(isExact);
        StoreFloat(goal + 36, LoadFloat(order + 4));
        break;
    default: break;
    }
    if (!True(isPossible))
        return isPossible;
    // With a second point: it shall look there, or move there afterwards
    const uint32_t which = Load8(order);
    if ((which == 2 || which == 3 || which == 19) && True(Call(ctx, base, cs_point_reference_valid, Load32(order + 40))))
    {
        // In which direction is the second point?
        Call(ctx, base, marker_points_vector, point + 32, ScriptPoint(Load32(order + 40)) + 32, between);
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, between);
        if (ctx.f1.f64 != zero)
            Store16(goal + 2, Load16(goal + 2) | (which == 2 ? 1u : 2u));
    }
    // Go. The next destination may then replace this one
    const uint32_t isOnItsWay = Call(ctx, base, actor_set_destination, actor, goal, 0u);
    if (True(isOnItsWay))
        Store32(data + 1720, Load32(data + 1720) & ~kKeepsDestination);
    return isOnItsWay;
})

// Can an actor turn its eyes or its weapon in a direction, from the way that it stands or looks now?
//   In:  r3 the actor, r4 where it looks, r5 (byte) for the eyes, r6 the direction
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82568CC0, actor_can_turn_to_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMinusOne = 0x82032938, kLittle = 0x82000CF0;  // .01, a double
    const uint32_t data = Actor(ctx, ctx.r3.u32), look = ctx.r4.u32, direction = ctx.r6.u32;
    const bool isForEyes = ctx.r5.u8 != 0;
    GuestFrame frame(ctx, base, 96);
    const uint32_t wanted = frame.Address(0), now = frame.Address(16);
    // How far this kind of character can turn {eyes sideways, up; weapon sideways, up}, or what the kind that it comes from can
    uint32_t limits = 0;
    for (uint32_t character = Load32(data + 92); character != kNone;)
    {
        const uint32_t tag = TagData(character);
        if (int32_t(Load32(tag + 156)) > 0)
        {
            limits = Load32(tag + 160);
            break;
        }
        character = Load32(tag + 16);
    }
    if ((isForEyes && (Load32(data + 1720) & kHidesDirection) != 0) || limits == 0)
        return 1;
    const uint32_t from = isForEyes ? look : data + 2284;
    // Both seen from above
    const double zero = LoadFloat(kZero);
    Copy(wanted, direction, 8);
    StoreFloat(wanted + 8, zero);
    Copy(now, from, 8);
    StoreFloat(now + 8, zero);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, wanted);
    if (ctx.f1.f64 == zero)
        return 1;
    Call(ctx, base, vector3d_normalize, now);
    if (ctx.f1.f64 == zero)
        return 1;
    // The angle upwards
    const double xy = Single(Real(direction + 4) * Real(wanted + 4) + Single(Real(direction) * Real(wanted)));
    double cosine = Single(Real(wanted + 8) * Real(direction + 8) + xy);
    if (cosine > LoadFloat(kMinusOne))
    {
        if (!(cosine < LoadFloat(kOne)))
            cosine = LoadFloat(kOne);
    }
    else
        cosine = LoadFloat(kMinusOne);
    ctx.f1.f64 = cosine;
    Call(ctx, base, arc_cosine_clamped);
    const double upwards = LoadFloat(direction + 8) < zero ? -ctx.f1.f64 : ctx.f1.f64;
    Call(ctx, base, vector2d_angle_between, now, wanted);
    const double sideways = std::fabs(ctx.f1.f64), little = std::bit_cast<double>(Load64(kLittle));
    const uint32_t most = isForEyes ? limits : limits + 8;
    if (sideways > LoadFloat(most) + little)
        return 0;
    return std::fabs(upwards) > LoadFloat(most + 4) + little ? 0 : 1;
})

// Works out where an actor would aim, with the direction in which it is going to look.
//   In:  r3 the actor, r4 to r6 handed on
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8256E488, actor_get_aim_for_next_look, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTurns = 1 << 1;
    constexpr int32_t kImportant = 3;
    const uint32_t actor = ctx.r3.u32, first = ctx.r4.u32, forward = ctx.r5.u32, aimAt = ctx.r6.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 80);
    const uint32_t direction = frame.Address(0);
    const double zero = LoadFloat(kZero);
    bool isKnown = false;
    if ((Load32(data + 1720) & kTurns) == 0)
    {
        if (Short(data + 1512) >= kImportant)
            isKnown = True(Call(ctx, base, actor_get_direction_to_goal, data + 1516, actor, 1u, 0u, direction, 0u, 0u));
    }
    else
    {
        // Where it is turning to, seen from above
        Copy(direction, data + 2068, 8);
        StoreFloat(direction + 8, zero);
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, direction);
        isKnown = ctx.f1.f64 != zero;
    }
    if (!isKnown)
        Copy(direction, data + 940, 12);  // the way that it looks now
    ctx.f1.f64 = zero;
    return Call(ctx, base, actor_get_vehicle_aim_on_turn, actor, first, 0u, forward, direction, aimAt);
})

// Can one of the points of a flight way be seen from a place? (Flight ways are drawn by the makers of a level for those who fly.)
//   In:  r3 way: the flight way
//        r4 the place
//        r5 object: something that doesn't count, such as whoever flies
//        r6 list: the points of the flight ways near there: {a number, the way, the point, what is known: 0 nothing yet, 1 free, 2 not},
//                 2 bytes each, 30 points at most, +240 how many (2 bytes)}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8256EAC0, flight_way_is_in_sight, {
    constexpr uint32_t kFree = 1;
    const int32_t way = ctx.r3.s32;
    const uint32_t place = ctx.r4.u32, object = ctx.r5.u32, list = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // Has the list points of this way at all, and is one of them known to be free?
    bool isInList = false;
    for (int32_t i = 0; i < Short(list + 240); ++i)
        if (Short(list + uint32_t(i) * 8 + 2) == way)
        {
            isInList = true;
            if (Load16(list + uint32_t(i) * 8 + 6) == kFree)
                return 1;
        }
    if (!isInList)
        return 0;
    // Look at all of them. The list remembers the answers
    for (int32_t i = 0; i < Short(list + 240); i = int16_t(i + 1))
        if (Short(list + uint32_t(i) * 8 + 2) == way
            && int16_t(Call(ctx, base, flight_way_point_is_in_sight, place, object, uint32_t(i), list)) == kFree) return 1;
    return 0;
})

// Can a firing point be reached from a place by flying, either straight or along a flight way?
//   In:  r3 from: the place
//        r4 position: where the firing point is: {the place, what it stands on}
//        r5 unit: who flies
//        r6 point: the number of the firing point
//        r7 ways: the points of the flight ways near there, as for flight_way_is_in_sight, or 0 if only the straight way counts
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8256ED30, firing_position_can_be_flown_to, {
    constexpr uint32_t kNoPoint = 0x8272D274, kSpecialPoint = 0x8272D278, kIsMade = 0x8000;
    const uint32_t from = ctx.r3.u32, position = ctx.r4.u32, unit = ctx.r5.u32, point = ctx.r6.u32, ways = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t place = frame.Address(0);
    // The straight way first
    Call(ctx, base, ai_point_get_world_position, position, place);
    if (True(Call(ctx, base, way_is_free_of_obstacles, from, place, unit, kNone)))
        return 1;
    // Points that were made up while the game ran don't belong to an area, so no flight way leads there
    if (ways == 0 || point == Load32(kNoPoint) || (point & kIsMade) != 0 || point == Load32(kSpecialPoint))
        return 0;
    return True(Call(ctx, base, area_has_flight_way, from, unit, point, ways)) ? 1 : 0;
})

// Lets an actor throw a grenade at a place, if everything speaks for it: it has one, it can make the movement, the place is in front of it,
// and there are enough enemies but no friends.
//   In:  r3 actor: who
//        r4 target: the place: {x, y, z, what it stands on}
//        r5 known: what the actor knows about the one there, or -1
//        r6 options: bits, for actor_plan_grenade
//   Out: r3 = 1 if it will throw
// (name unconfirmed)
H3_REPLACE_INT(8256FF70, actor_try_throwing_grenade, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kEnemyRadius = 12, kFriendRadius = 32, kEnoughEnemies = 10, kTrajectory = 6, kThrowsAnyway = 1 << 22, kWay = 358;
    const uint32_t actor = ctx.r3.u32, target = ctx.r4.u32, known = ctx.r5.u32, options = ctx.r6.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 112);
    const uint32_t playersAt = frame.Address(0), enemiesAt = frame.Address(2), objectAt = frame.Address(4), towards = frame.Address(8);
    const uint32_t place = frame.Address(24);
    Store8(playersAt, 0);
    Store32(objectAt, kNone);
    // It has something better than a grenade
    if (True(Call(ctx, base, actor_unit_has_equipment_with_ai_type, actor)))
        return 0;
    // It needs an animation for that. On the ground or on a wall, the one for combat will do too
    const uint32_t unit = Load32(data + 20);
    uint32_t fallbackAt = 0;
    if (unit != kNone)
    {
        const uint32_t unitData = Data(ctx, unit), moves = Load32(unitData + uint32_t(Short(unitData + kWay)));
        if (moves == motor_states::kGround || moves == motor_states::kClimb)
            fallbackAt = playersAt;  // the answer isn't used, so any place will do
    }
    Call(ctx, base, ai_point_get_world_position, target, place);
    if (!True(Call(ctx, base, unit_animation_available, unit, names::kCurrent, names::kThrowGrenade, fallbackAt)))
        return 0;
    // In which direction is the place, seen from its head?
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(towards + i, Single(LoadFloat(place + i) - LoadFloat(data + 856 + i)));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, towards);
    const double zero = LoadFloat(kZero);
    if (!(ctx.f1.f64 > zero))
        return 0;
    const bool throwsAnyway = (Load32(data + 1720) & kThrowsAnyway) != 0;
    // It doesn't throw behind itself
    if (!throwsAnyway)
    {
        const double y = Single(LoadFloat(data + 944) * LoadFloat(towards + 4));
        const double yz = Single(Real(data + 948) * Real(towards + 8) + y);
        if (Single(Real(towards) * Real(data + 940) + yz) < zero)
            return 0;
    }
    // What its tag says about grenades of this kind: is the place neither too near nor too far?
    const uint32_t grenade = Call(ctx, base, actor_get_current_grenade_properties, actor);
    if (grenade == 0 || !True(Call(ctx, base, actor_can_throw_grenade_at, actor, place, known, objectAt)))
        return 0;
    if (!throwsAnyway)
    {
        // None of its friends may be there, but enough enemies, or a player
        ctx.f2.f64 = LoadFloat(grenade + kFriendRadius);
        ctx.f1.f64 = LoadFloat(grenade + kEnemyRadius);
        if (!True(Call(ctx, base, place_is_free_of_friends, actor, 0u, 0u, place, enemiesAt, playersAt)))
            return 0;
        if (Short(playersAt) < 1 && Short(enemiesAt) < Short(grenade + kEnoughEnemies))
            return 0;
    }
    // Work out the way through the air. If there is one, it throws
    return True(Call(ctx, base, actor_plan_grenade, actor, Load16(grenade + kTrajectory), target, known, Load32(objectAt), options)) ? 1 : 0;
})

// An actor follows someone that it doesn't see any more, but it is far from where it thinks: it follows the way on that the other one
// moved, as far as that is free, and remembers the place there.
//   In:  r3 the actor, r4 what it knows of the other one
//   Out: r3 = 1 if it found a place
// (name unconfirmed)
H3_REPLACE_INT(825750E0, actor_follow_way_of_lost_target, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFar = 0x8202A1A4;  // 4
    const uint32_t actor = ctx.r3.u32, prop = TlsElement(ctx, kProps, ctx.r4.u32, 60), data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 160);
    const uint32_t groundAt = frame.Address(0), direction = frame.Address(8), place = frame.Address(24), test = frame.Address(48);
    if (Load32(prop + 20) == kNone)
        return 0;
    const uint32_t followed = TlsElement(ctx, tls::kTrackings, Load32(prop + 20), 256), far = kFar;
    if (followed == 0 || !(LoadFloat(prop + 52) > LoadFloat(far)))
        return 0;
    const uint32_t memory = followed + 116;
    const double zero = LoadFloat(kZero);
    Copy(direction, memory + 40, 8);
    StoreFloat(direction + 8, zero);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, direction);
    if (ctx.f1.f64 == zero)
        return 0;
    Call(ctx, base, actor_update_own_location, actor);
    // How far is the way free?
    ctx.f1.f64 = LoadFloat(prop + 52);
    Call(ctx, base, ai_sector_path_test, data + 920, Load32(data + 936), Load32(kUsualPathSettings), direction, 0u, 0u, test);
    const double back = LoadFloat(far);
    if (Load8(test) != 0 && !(LoadFloat(test + 24) > back))
        return 0;
    // A little back from its end
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(place + i, Single(-(LoadFloat(direction + i) * back - LoadFloat(test + 4 + i))));
    const uint32_t ground = Call(ctx, base, walkable_surface_at_point, place);
    Store32(groundAt + 4, ground);
    Store32(groundAt, ground);
    if (!True(Call(ctx, base, pathfinding_sector_reference_valid, groundAt)))
        return 0;
    const uint32_t part = ground >> 16, cluster = Call(ctx, base, place_get_cluster_reference, uint32_t(int32_t(int16_t(part))), place);
    Store16(memory + 76, 1);
    Store16(memory + 96, kNone);
    Store16(memory + 98, part);
    Copy(memory + 84, place, 12);
    Store32(memory + 80, ground);
    Store16(memory + 78, cluster);
    return 1;
})

// A wheel or another point of a vehicle doesn't touch anything any more: the noise and dust of its contacts end.
//   In:  r3: the vehicle for this step of the physics: {the object, ..}
//        r4 number: which wheel or point (1 byte counts)
//        r5 stillTouches: 1 = then there is nothing to do (byte)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825798C8, vehicle_point_loses_contacts, {
    constexpr uint32_t kMostInList = 34;
    const int32_t number = ctx.r4.s32;
    const bool stillTouches = ctx.r5.u8 != 0;
    // The body that the physics use for the vehicle. All bodies are in one table, 144 bytes each
    const uint32_t which = Load32(Data(ctx, Load32(ctx.r3.u32)) + 160) & 0xFFFF;
    const uint32_t effect = Load32(Load32(kPhysicsBodies) + 68) + which * 144;
    GuestFrame frame(ctx, base, 64);
    if (stillTouches)
        return ctx.r3.u32;
    // The last contact takes the impact out of the list
    uint32_t count = Call(ctx, base, body_count_impacts, effect);
    for (int32_t i = 0; i < int32_t(count); ++i)
    {
        // The numbers of its impacts are in a list: how many, then 34 at most
        const uint32_t list = Load32(TlsSlot(ctx, tls::kImpactLists) + 68) + (Load32(effect + 16) & 0xFFFF) * kMostInList * 4 + 4;
        const uint32_t handle = Load32(list + uint32_t(i) * 4), impact = TlsElement(ctx, tls::kImpacts, handle, 180);
        // Has this impact contacts left, and does it belong to this wheel?
        if (Short(impact + 12) > 0 && int8_t(Load8(impact + 17)) == number)
            Call(ctx, base, impact_lose_contact, impact, handle, 0u);
        count = Call(ctx, base, body_count_impacts, effect);
    }
    return count;
})

// Chooses a playlist (a list of matches for matchmaking), and begins to get the file with its matches from the server.
//   In:  r3: the number of the playlist
//        r4 anyWillDo: 1 if another one may be taken when this one doesn't exist (byte)
//        r5 who: the players for whom it must be possible
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8257AC90, matches_choose_list, {
    constexpr uint32_t kCount = 0x2DCE0, kLists = 0x2DD78, kListSize = 608, kJob = 0xAD34, kIsSearching = 0xAE48;
    const bool anyWillDo = ctx.r4.u8 != 0;
    const uint32_t who = ctx.r5.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t file = frame.Address(0), job = kOnlineSettings + kJob;  // {the path (256 bytes), four numbers}
    // Prepare the order for the file: no name yet; if it fails, try again after 600 seconds
    Store8(file, 0);
    Store32(file + 256, 0);
    Store32(file + 260, 0);
    Store32(file + 264, 600);
    Store32(file + 268, 0);
    // Is this one there?
    uint32_t list = Call(ctx, base, hopper_find_by_number, ctx.r3.u32);
    if (list == 0 && anyWillDo)
    {
        // The first one that is right for these players, or else the very first
        int32_t i = 0;
        for (; i < int32_t(Load32(kOnlineSettings + kCount)); ++i)
        {
            const uint32_t entry = kOnlineSettings + kLists + uint32_t(i) * kListSize;
            if (True(Call(ctx, base, playlist_is_shown, Load16(entry + 52), who)))
            {
                list = entry;
                break;
            }
        }
        if (i == int32_t(Load32(kOnlineSettings + kCount)))
            list = kOnlineSettings + kLists;
    }
    if (list == 0)
    {
        // None: no file is wanted, and a search ends
        Store8(file, 0);
        Call(ctx, base, wanted_file_set, job, file);
        if (Load8(kOnlineSettings + kIsSearching) == 1)
        {
            Call(ctx, base, wanted_file_end, job);
            Store8(kOnlineSettings + kIsSearching, 0);
        }
    }
    else
    {
        // The name of the file has the playlist's number in it, and its check sum tells whether the stored copy is still good
        Call(ctx, base, match_set_file_name, file, Load16(list + 52));
        Call(ctx, base, wanted_file_set, job, file);
        Call(ctx, base, wanted_file_set_version, job, list + 32);
    }
    // Begin at once, and remember the choice
    Call(ctx, base, wanted_file_step, job);
    Store32(kOnlineSettings, list);
    return 0;
})

// Turns a player's skill into a level, 1 to 50.
//   In:  f1 the skill, f2 how uncertain it is, r5 how much was played
//   Out: r3 = the level, or -1 if there is no list of matches
// (name unconfirmed)
H3_REPLACE_INT(8257B688, matches_get_level, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kScale = 0x820266E8;  // 8.3333
    const uint32_t list = Load32(kOnlineSettings);
    const int32_t played = ctx.r5.s32;
    if (list == 0)
        return kNone;
    const double value = Single(Single(-(LoadFloat(list + 480) * ctx.f2.f64 - ctx.f1.f64)) * LoadFloat(kScale));
    int32_t bySkill = 48;
    while (bySkill >= 0 && LoadFloat(list + 232 + uint32_t(bySkill) * 4) > value)
        --bySkill;
    int32_t byPlaying = 49;
    for (; byPlaying >= 0; --byPlaying)
    {
        const int32_t needed = int32_t(Load32(kMatchesForLevel + uint32_t(byPlaying) * 4));
        if (needed > 0 && played >= needed)
            break;
    }
    // The higher one of the two
    int32_t level = byPlaying + 1;
    if (bySkill + 2 > level)
        level = bySkill + 2;
    return uint32_t(level <= 1 ? 1 : level >= 50 ? 50 : level);
})

// Turns experience into a rank. Each match that was won counts one. The more, the higher the rank, but the highest ranks also ask for a
// level of skill.
//   In:  r3 played: how many matches were played
//        r4: how many of them were lost or left
//        r5 level: the highest level of skill, 1 to 50
//        r6 experienceAt, r7 rankAt, r8 gradeAt: where to put the experience, the rank (0 to 13) and its grade (0 to 3)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8257B8E0, experience_get_rank, {
    const uint32_t experienceAt = ctx.r6.u32, rankAt = ctx.r7.u32, gradeAt = ctx.r8.u32, played = ctx.r3.u32;
    const int32_t level = ctx.r5.s32, experience = int32_t(played - ctx.r4.u32);
    Store32(experienceAt, uint32_t(experience));
    // Who hasn't played has rank 0; who has never won has rank 1
    if (played == 0 || experience <= 0)
    {
        Store32(rankAt, played == 0 ? 0 : 1);
        Store32(gradeAt, 0);
        return played;
    }
    // The highest rank for this level, then the highest grade for this experience
    uint32_t rank = 13;
    while (rank > 0 && int32_t(Load32(kRankLevel + rank * 4)) > level)
        --rank;
    int32_t grade = int32_t(rank * 4 + 3);
    // Four grades for each rank. A limit of 0 means that there is no such grade
    for (; grade > 0; --grade)
        if (const int32_t needed = int32_t(Load32(kRankExperience + uint32_t(grade) * 4)); needed != 0 && needed <= experience)
            break;
    Store32(rankAt, uint32_t(grade >> 2));
    Store32(gradeAt, uint32_t(grade & 3));
    return int32_t(Load32(kRankLevel + rank * 4)) <= level ? Load32(kRankLevel + rank * 4) : kRankLevel;
})

// Why can't these players look for a match online?
//   In:  r3 asksForList: the lists of matches are needed, too (byte)
//        r4 asksForFiles: and the files with their rules and maps (byte)
//   Out: r3 = 0 they can; 1 to 5 they can't; 6 to 10 not yet, something is still on its way
// (name unconfirmed)
H3_REPLACE_INT(8257C588, matches_get_problem, {
    // Reasons why it can't be, and reasons to wait
    enum : uint32_t { kNoSettings = 1, kNoUserFiles = 2, kNoSavedState = 3, kNoLists = 4, kNoFiles = 5 };
    enum : uint32_t { kWaitSettings = 6, kWaitUserFiles = 7, kWaitSavedState = 8, kWaitLists = 9, kWaitFiles = 10 };
    enum : uint32_t { kOnItsWay = 1, kIsGood = 2, kHasFailed = 3 };  // how far something is
    constexpr uint32_t kUserSize = 4056, kUsers = kUserFiles + 16, kSaveSize = 2336;
    constexpr uint32_t kIsKnown = 1, kHasHighestSkill = 0x10, kSkillHasFailed = 2;  // bits of a user, and one for all of them
    constexpr uint32_t kFilesHaveCome = kUserFiles + 20856, kFilesHaveFailed = kUserFiles + 20857;
    const bool asksForList = ctx.r3.u8 != 0, asksForFiles = ctx.r4.u8 != 0;
    GuestFrame frame(ctx, base, 64);
    Reasons reasons;
    const auto AddState = [&](uint32_t state, uint32_t wait, uint32_t no) { reasons.Add(state == kOnItsWay, wait, state == kHasFailed, no); };
    const auto AddFile = [&](bool hasCome, bool hasFailed, uint32_t wait, uint32_t no) { reasons.Add(!hasCome && !hasFailed, wait, hasFailed, no); };
    // The settings of the network, from two files
    if (const uint32_t settings = Call(ctx, base, network_settings_get); settings != 0)
    {
        const bool hasCome = Load32(settings + 4) != 0;
        AddFile(hasCome, !hasCome && Load8(settings + 8) != 0, kWaitSettings, kNoSettings);
    }
    AddFile(Load8(kHasNetworkSettings) != 0, Load8(kNetworkSettingsAreMissing) != 0, kWaitSettings, kNoSettings);
    AddFile(Load8(kFilesHaveCome) != 0, Load8(kFilesHaveFailed) != 0, kWaitUserFiles, kNoUserFiles);
    // What the server knows of each user. It must know at least one of them
    uint32_t state = kIsGood, count = 0;
    for (uint32_t i = 0; i < 4; ++i)
    {
        if ((Load8(kUsers + i * kUserSize) & kIsKnown) == 0)
            continue;
        const uint32_t report = Call(ctx, base, user_report_get_state, i);
        if (report == kHasFailed)
        {
            state = kHasFailed;
            break;
        }
        if (report == kOnItsWay)
            state = kOnItsWay;
        ++count;
    }
    AddState(state == kIsGood && count == 0 ? kHasFailed : state, kWaitUserFiles, kNoUserFiles);
    if (!asksForList)
        return reasons.Result();
    // The lists of matches
    AddState(Call(ctx, base, match_lists_get_state), kWaitLists, kNoLists);
    if (!asksForFiles)
        return reasons.Result();
    // The files with rules and maps
    AddState(Call(ctx, base, match_files_get_state), kWaitFiles, kNoFiles);
    // What each of the four users has stored at the server: {how far it is (3 to 5 = done), .., +12 how often it failed}
    state = kIsGood;
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t user = kNetworkSavesState + i * kSaveSize, step = Load32(user);
        if (Load8(user - 48) == 0)
            continue;
        if (int32_t(Load32(user + 12)) > 0)
        {
            state = kHasFailed;
            break;
        }
        if (step < 3 || step > 5)
            state = kOnItsWay;
    }
    AddState(state, kWaitSavedState, kNoSavedState);
    // And has the highest skill of each user come?
    state = kIsGood;
    count = 0;
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t user = Load8(kUsers + i * kUserSize), all = Load8(kUserFiles);
        if ((user & kIsKnown) == 0)
            continue;
        if ((user & kHasHighestSkill) != 0)
            Store8(kUserFiles, all & ~kSkillHasFailed);
        else if ((all & kSkillHasFailed) != 0)
        {
            state = kHasFailed;
            break;
        }
        else
            state = kOnItsWay;
        ++count;
    }
    AddState(state == kIsGood && count == 0 ? kHasFailed : state, kWaitUserFiles, kNoUserFiles);
    return reasons.Result();
})

// Reads a list of maps from a message.
//   In:  r3 reader: reads the message bit by bit: {.., +20 (byte) it has failed}
//        r4 list: where to put them: {how many, then for each, 264 bytes: {its number (2 bytes), +4 yes or no, +8 its name}}
//   Out: r3 = 1, or 0 if there would be more than 63
// (name unconfirmed)
H3_REPLACE_INT(8257DE48, message_read_maps, {
    constexpr uint32_t kMost = 64, kMapSize = 264;
    const uint32_t reader = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t count = Call(ctx, base, bitstream_read_bits, reader, 6u);
    Store32(list, count);
    if (count >= kMost)
        return 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); ++i)
    {
        const uint32_t map = list + 4 + i * kMapSize;
        // One map
        Store16(map, Call(ctx, base, bitstream_read_bits, reader, 16u));
        Store32(map + 4, Call(ctx, base, bitstream_read_bits, reader, 1u));
        ReadText(ctx, base, reader, map + 8, 256);
    }
    return 1;
})
