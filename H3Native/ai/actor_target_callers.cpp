// How actors (the AI's soldiers) deal with their target and their way: where the target is, whether to boost towards it,
// how to keep near the leader, where to look, and how to steer a vehicle.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sine (hooked)
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine (hooked)
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B48C8, object_find_player_inside);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820BF508, prop_reference_get_state);
H3_GAME_FUNCTION(820BF9A8, actor_update_steady_fire_flag);
H3_GAME_FUNCTION(820C1510, cluster_is_visible);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820CA9F8, actor_turn_direction_get);
H3_GAME_FUNCTION(820CB800, squad_get_task_state_word);
H3_GAME_FUNCTION(820CEBD8, reference_frame_vector_to_world);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(8211E1F8, actor_look_point_get);
H3_GAME_FUNCTION(825109F8, task_set_done);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(82518F20, actor_get_swarm_properties);
H3_GAME_FUNCTION(82528238, creature_second_list_iterator_next);
H3_GAME_FUNCTION(82559190, reservation_leave);
H3_GAME_FUNCTION(8256A038, pathfinding_hint_reference_valid);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kLeaderDistance = 0x82026480;  // 8.0
    constexpr uint32_t kRealTwenty = 0x82032900;  // 20.0
    constexpr uint32_t kRealThreeHalves = 0x82026484;  // 1.5
    constexpr uint32_t kForward = 0x8203AACC;  // (1, 0, 0): forward

    constexpr uint32_t kMostTurn = 0x820249C8;  // 2 pi, a full turn
    constexpr uint32_t kRadians = 0x82024FD4;  // pi / 180: from degrees to radians
    constexpr uint32_t kQuarterTurn = 0x82000A90;  // pi / 2, a quarter of a turn
    constexpr uint32_t kUp = 0x8203AAE4;  // (0, 0, 1): up

    constexpr uint32_t kThreeQuarters = 0x82022B14;  // 0.75
    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0
    constexpr uint32_t kRealFive = 0x82024264;  // 5.0
    constexpr uint32_t kRealFifth = 0x8203385C;  // 0.2
}

// Gives where a target is and where it looks.
//   In:  r3 kind: 1 an object, 2 something the actor knows of, 3 an actor; r4 which one; r5 where to put its object; r6 where to put its
//          place; r7 where to put where it looks
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(825251D8, target_get_position, {
    const uint32_t kindOf = ctx.r3.u32, id = ctx.r4.u32, objectAt = ctx.r5.u32, positionAt = ctx.r6.u32, facingAt = ctx.r7.u32;
    constexpr uint32_t kObject = 1, kKnownThing = 2, kActor = 3;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Signed16(kindOf);
    Store32(objectAt, kNone);
    if (id == kNone)
        return 0;
    uint32_t facing = 0;
    if (kind == kObject)
    {
        // An object: where it really is
        const uint32_t data = Data(ctx, id);
        Store32(objectAt, id);
        Call(ctx, base, object_get_origin, id, positionAt);
        facing = data + 32;
    }
    else if (kind == kKnownThing)
    {
        // Something the actor knows of: where the actor believes it to be. That needn't be right
        const uint32_t reference = TlsElement(ctx, tls::kPropReferences, id, 60), known = Call(ctx, base, prop_reference_position, reference);
        Store32(objectAt, Load32(reference + 16));
        Copy(positionAt, known + 4, 12);
        facing = known + 56;
    }
    else if (kind == kActor)
    {
        // An actor: here the place and the direction are known exactly
        const uint32_t actor = Actor(ctx, id);
        Store32(objectAt, Load32(actor + 20));
        Copy(positionAt, actor + 856, 12);
        facing = actor + 844;
    }
    else
        return 0;
    Copy(facingAt, facing, 12);
    return 1;
})

// Has an actor pull its vehicle together ("turtle") for some seconds when that has taken much damage.
//   In:  r3 actor {+904 vehicle, +1196 whom it fights, +1400 since when it does that, +1720 flags: 4 it does it now}
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(8253DE50, impulse_vehicle_turtle, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Actor(ctx, actorId), vehicle = Data(ctx, Load32(actor + 904));
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actorId, Load32(vehicle)), target = Load32(actor + 1196);
    const bool isDoingIt = (Load32(actor + 1720) >> 2 & 1) != 0;
    // Without a target, or a character that knows how, it doesn't
    uint32_t wants = 0;
    if (properties != 0 && target != kNone && !isDoingIt)
    {
        // Not yet: begin when the vehicle has taken enough damage (+268), and note the time
        if (Real(vehicle + 268) > Real(properties + 188))
        {
            wants = 1;
            Store32(actor + 1400, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
        }
    }
    else if (properties != 0 && target != kNone)
    {
        // It does it already: for how many ticks, and seconds?
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals), ticks = Load32(time + 12) - Load32(actor + 1400);
        Store64(frame.Address(0), int32_t(ticks));
        const double seconds = Single(Real(time + 8) * ToReal(ticks));
        if (seconds < Real(properties + 192))
            wants = 1;  // at least this long
        else if (!(seconds > Real(properties + 196)))
        {
            // Not longer than that. In between it stops when the target is farther away than a distance that goes with its weapon
            const uint32_t weapon = Call(ctx, base, actor_get_current_weapon_properties, actorId);
            wants = weapon != 0 && Real(TlsElement(ctx, tls::kPropReferences, target, 60) + 52) > Real(weapon + 24) ? 0 : 1;
        }
    }
    // Crouch: that is what makes the vehicle do it
    Store8(actor + 1629, wants);
    Store8(actor + 1628, wants);
    return kNone;
})

// Gives places to stand a worse score when they are too far from the squad's leader.
//   In:  r3 actor; r4 state of the search {+2012 what for}; r5 how many places; r6 the places {+12 where, +76 whether it is still wanted, +92
//          score} (136 bytes each)
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8255F030, firing_positions_leader_score, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, search = ctx.r4.u32, count = ctx.r5.u32, places = ctx.r6.u32;
    constexpr uint32_t kStaysAway = 0x100;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, actorId), character = Call(ctx, base, character_get_general_properties, Load32(actor + 92));
    // Only on foot, only for two kinds of search, and not when its character doesn't care for the leader
    if (Load32(actor + 904) != kNone || character != 0 && (Load32(character) & kStaysAway) != 0)
        return ctx.r3.u32;
    const uint32_t reason = Load16(search + 2012);
    if (reason != 1 && reason != 2)
        return ctx.r3.u32;
    const uint32_t leader = Call(ctx, base, squad_get_task_state_word, Signed16(Load32(actor + 48)));
    // How far is too far? The character can say it
    double most = Real(kLeaderDistance);
    if (character != 0 && Real(character + 16) > Real(kZero))
        most = Real(character + 16);
    // Where the leader is
    const uint32_t where = frame.Address(0);
    Call(ctx, base, actor_look_point_get, leader, where);
    const double x = Real(where), y = Real(where + 4), penalty = Real(kRealTwenty);
    for (uint32_t i = 0; int32_t(i) < int32_t(Signed16(count)); i++)
    {
        const uint32_t place = places + i * 136;
        if (Load8(place + 76) == 0)
            continue;
        // By Pythagoras, as seen from above
        const double toSide = Single(y - Real(place + 16)), ahead = Single(x - Real(place + 12));
        if (Single(std::sqrt(Single(ahead * ahead + Single(toSide * toSide)))) > most)
            StoreFloat(place + 92, Single(Real(place + 92) - penalty));
    }
    return ctx.r3.u32;
})

// Lets an actor keep away from something: it adds a push away from it, that gets stronger the nearer it is.
//   In:  r3 1 only within the radius; r4 the object; r6 where the actor is; r7 the pushes so far, added up; r8 the strongest push so far; f1
//          radius
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8255C938, avoidance_push_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t onlyWithin = ctx.r3.u32, object = ctx.r4.u32, actorAt = ctx.r6.u32, pushes = ctx.r7.u32, strongestAt = ctx.r8.u32;
    const double radius = ctx.f1.f64;
    GuestFrame frame(ctx, base, 80);
    // The direction from the actor to the object, and how far it is
    const uint32_t way = frame.Address(0), objectAt = frame.Address(0) + 16;
    Call(ctx, base, object_get_origin, object, objectAt);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(objectAt + i) - Real(actorAt + i)));
    Call(ctx, base, vector3d_normalize, way);
    const double distance = ctx.f1.f64;
    double push = Real(kOne);
    if (!(distance < radius))
    {
        // Fully within the radius; from there to twice the radius it goes down to nothing
        const double reach = Single(radius * Real(kRealTwo));
        if (True(onlyWithin) || !(distance < reach))
            return ctx.r3.u32;
        push = Single(Single(reach - distance) / radius);
        if (!(push > Real(kZero)))
            return ctx.r3.u32;
    }
    // Minus: away from it
    const double strongest = Real(strongestAt), x = Real(way), y = Real(way + 4), z = Real(way + 8);
    StoreFloat(pushes, Single(x * -push + Real(pushes)));
    StoreFloat(pushes + 4, Single(y * -push + Real(pushes + 4)));
    StoreFloat(pushes + 8, Single(z * -push + Real(pushes + 8)));
    if (push > strongest)
        StoreFloat(strongestAt, push);
    return ctx.r3.u32;
})

// Works out whether a flock (birds, for example) has to move: only when somebody could see it.
//   In:  r3 flock {+2 which of the level's, +8 its first animal, +16 the answer, +17 whether it has places to come from, +24 one bit for each
//          place that is seen}
//   Out: r3 = 1 when it has to move, else 0
// (name unconfirmed)
H3_REPLACE_INT(8255BB98, flock_update, {
    const uint32_t flockId = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kIsActive = 1;
    const uint32_t level = Load32(kScenario), flock = TlsElement(ctx, tls::kFlocks, flockId, 76);
    uint32_t isNeeded = 0;
    // Go through its animals. One that is in a part of the level that is active counts
    for (uint32_t animal = Load32(flock + 8); animal != kNone;)
    {
        // The part of its data that only animals have knows the next one, and notes whether this one is active
        const uint32_t entry = ObjectEntry(ctx, animal), data = Load32(entry + 12), active = Load8(entry + 2) & kIsActive;
        const uint32_t part = Load32(data + 368) == 1 ? data + SignedShort(data + 374) : 0;
        animal = part != 0 ? Load32(part + 4) : kNone;
        isNeeded |= active;
        if (part != 0)
            Store8(part + 10, active);
    }
    // And through the places where they come from: can any be seen?
    if (Load8(flock + 17) != 0)
    {
        const uint32_t number = SignedShort(flock + 2);
        Store16(flock + 24, 0);
        if (int32_t(number) >= 0 && int32_t(number) < int32_t(Load32(level + 1548)))
        {
            // The flock in the level's file (72 bytes each), and its places (36 bytes each). One bit for each that is seen
            const uint32_t ofLevel = Load32(level + 1552) + number * 72;
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(ofLevel + 16)); i++)
            {
                if (!True(Call(ctx, base, cluster_is_visible, Load32(ofLevel + 20) + i * 36 + 32)))
                    continue;
                isNeeded = 1;
                Store16(flock + 24, Load16(flock + 24) | ShiftBit(i));
            }
        }
    }
    Store8(flock + 16, isNeeded);
    return isNeeded;
})

// Ends what an actor does together with others when its time is over.
//   In:  r3 actor {+648 four places: +0 kind, +2 number, +4 1 when it is with others, +8 with whom, +12 until when}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820B6060, actor_group_slots_expire, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kIsWithOthers = 1;
    GuestFrame frame(ctx, base, 64);
    for (uint32_t i = 0; i < 4; i++)
    {
        // This place is free, has no end, or it isn't time yet
        const uint32_t place = Actor(ctx, actorId) + 648 + i * 16, until = Load32(place + 12);
        if (Load16(place) == 0xFFFF || Load32(place + 8) == kNone || until == kNone
            || int32_t(until) >= int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12)))
            continue;
        // Leave the others, and make the place free again
        if (Load32(place + 4) == kIsWithOthers)
            Call(ctx, base, reservation_leave, place);
        Store16(place, 0xFFFF);
        Store32(place + 12, 0);
        Store32(place + 8, kNone);
        Store16(place + 2, 0xFFFF);
        Store32(place + 4, 0);
    }
    return ctx.r3.u32;
})

// Ends the waiting of an actor that waits for an order: if its squad has a task, that one is done now.
//   In:  r3 actor {+48 squad, +832 (byte) 1 while it waits for the order}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82502E70, actor_end_waiting, {
    const uint32_t actorId = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorId), squadId = Load32(actor + 48);
    if (Load8(actor + 832) == 0)
        return ctx.r3.u32;
    if (squadId != kNone)
    {
        // Its squad may have a task: that one has to know it
        const uint32_t squad = TlsElement(ctx, tls::kSquads, squadId, 176);
        if (True(Call(ctx, base, objective_task_reference_valid, squad)))
            return Call(ctx, base, task_set_done, Load16(squad + 96), Load16(squad + 98), 1);
    }
    // There is no task: forget it
    Store8(actor + 832, 0);
    return ctx.r3.u32;
})

// Gives an actor its starting place: which squad, fire team and place it was made from.
//   In:  r3 actor {+20 unit, +52 to +58 the starting place}; r4 squad; r5 fire team; r6 starting location
//   Out: r3 = NONE without a unit, or what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8254D148, actor_starting_location_set, {
    const uint32_t actorId = ctx.r3.u32, squad = ctx.r4.u32, fireTeam = ctx.r5.u32, location = ctx.r6.u32;
    constexpr uint32_t kChangedPlace = 1 << 14;
    const uint32_t actor = Actor(ctx, actorId), unit = Load32(actor + 20);
    // From the squad (64 bytes each) to the fire team (96) to the location (136)
    const uint32_t inLevel = Load32(Load32(kScenario) + 912) + (squad & 0xFFFF) * 64, team = Load32(inLevel + 52) + Signed16(fireTeam) * 96;
    const uint32_t name = Load32(Load32(team + 88) + Signed16(location) * 136 + 4);
    Store16(actor + 56, fireTeam);
    Store16(actor + 58, location);
    Store32(actor + 52, name);
    if (unit == kNone)
        return unit;
    // Tell the others in a network game
    return Call(ctx, base, object_changed, unit, kChangedPlace);
})

// Notes for an actor that it was hit hard, and from where: it may stagger.
//   In:  r3 unit {+364 actor}; r5 direction; f1 how much
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(824F9FE0, unit_actor_damage_direction_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t unit = ctx.r3.u32, direction = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // The AI is turned off, or it isn't an actor's unit
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return ctx.r3.u32;
    const uint32_t actorId = Load32(Data(ctx, unit) + 364);
    if (actorId == kNone)
        return ctx.r3.u32;
    // The character says how hard it has to be
    const double damage = ctx.f1.f64;
    const uint32_t actor = Actor(ctx, actorId), character = Call(ctx, base, character_get_vitality_properties, Load32(actor + 92));
    if (character == 0 || !(damage > Real(character + 80)))
        return ctx.r3.u32;
    const uint32_t from = actor + 1324;
    StoreFloat(actor + 1320, damage);
    Store8(actor + 1316, 1);
    Copy(from, direction, 12);
    Call(ctx, base, vector3d_normalize, from);
    // It has no direction: take forward
    if (ctx.f1.f64 == Real(kZero))
        Copy(from, kForward, 12);
    return ctx.r3.u32;
})

// Gives the way from one point of an actor's path to the next.
//   In:  r3 actor {+856 where it is, +1828 1 when it has a path, +1836 the path: +62 how many steps, +64 the steps (28 bytes each)}; r4 which
//          step; r5 where to put it
//   Out: r3 = 1, or 0 when there is no such step
// (name unconfirmed)
H3_REPLACE_INT(82518520, actor_path_step_vector_get, {
    const uint32_t actorId = ctx.r3.u32, stepNumber = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kFlies = 7, kFliesToo = 8;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, actorId), path = actor + 1836, number = Signed16(stepNumber), way = frame.Address(0);
    if (Load8(path) == 0 || Load16(actor + 1828) != 1 || int32_t(number) < 0 || int32_t(number) >= int32_t(Signed8(Load8(path + 62))))
        return 0;
    // The first step begins where the actor is, all others where the one before ends
    const uint32_t end = path + number * 28 + 76;
    if (number == 0)
        Call(ctx, base, point_to_marker_point_vector, actor + 856, end, way);
    else
        Call(ctx, base, marker_points_vector, end - 28, end, way);
    const uint32_t unit = Load32(actor + 20);
    if (unit != kNone)
    {
        // Only those that fly go up or down
        const uint32_t data = Data(ctx, unit), waysToMove = Load32(data + SignedShort(data + 358));
        if (waysToMove != kFlies && waysToMove != kFliesToo)
            StoreFloat(way + 8, Real(kZero));
    }
    Copy(out, way, 12);
    return 1;
})

// Gives where a small creature wants to go.
//   In:  r4 creature; r5 where to put forward; r6 where to put up
//   Out: r3 = 1 when it wants to go somewhere, else 0
// (name unconfirmed)
H3_REPLACE_INT(82526308, creature_direction_get, {
    const uint32_t creature = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32;
    constexpr uint32_t kGoes = 2, kHasDirection = 4, kHasPlace = 0x200;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, creature), part = Load32(data + 368) == 0 ? data + SignedShort(data + 374) : 0, order = part + 40;
    uint32_t wants = 0;
    if (Load16(part + 44) == kGoes)
    {
        const uint32_t flags = Load16(order + 6), way = frame.Address(0), creatureAt = frame.Address(0) + 16;
        if ((flags & kHasDirection) != 0)
        {
            Copy(forward, order + 12, 12);
            wants = 1;
        }
        else if ((flags & kHasPlace) != 0)
        {
            // It has a place to go to: work out the direction from where it is
            Call(ctx, base, object_get_origin, creature, creatureAt);
            Call(ctx, base, point_to_marker_point_vector, creatureAt, order + 8, way);
            Call(ctx, base, vector3d_normalize, way);
            // Unless it is there already
            if (ctx.f1.f64 > Real(kZero))
            {
                Copy(forward, way, 12);
                wants = 1;
            }
        }
    }
    // With a direction the "up" is the x axis; what that is for isn't known. Without one it has none
    Copy(up, wants != 0 ? kForward : kZeroVector, 12);
    return wants;
})

// Lets the AI come closer to a unit, or stops that. There is a list of eight units that the AI knows by number; this sets how near it wants to be
// and for how long.
//   In:  r3 unit; r4 1 on, 0 off; f1 how near (in metres, probably); f2 seconds, 0 or less for ever
//   Out: r3 = 1, or 0 when the unit isn't in the list
// (name unconfirmed)
H3_REPLACE_INT(824FF018, ai_bring_forward_to_unit, {
    const uint32_t unit = ctx.r3.u32, on = ctx.r4.u32;
    constexpr uint32_t kPlaces = 8, kComesCloser = 2, kForEver = kNone;
    const uint32_t places = TlsSlot(ctx, tls::kAiGlobals) + 1020;
    uint32_t number = 0;
    while (number < kPlaces && Load32(places + number * 16) != unit)
        number++;
    if (number == kPlaces)
        return 0;
    // Each place: +8 flags, +10 how many ticks are left, +12 how near
    const uint32_t place = places + number * 16;
    if (!True(on))
    {
        // Turn it off: only take the flag away
        Store16(place + 8, Load16(place + 8) & ~kComesCloser);
        return 1;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t ticks = kForEver;
    if (ctx.f2.f64 > Real(kZero))
    {
        // Seconds times ticks per second, plus a half to round to the nearest
        const uint32_t rate = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4), scratch = ctx.r1.u32 - 16;
        Store64(scratch, int32_t(rate));
        const uint32_t whole = ToWhole(Single(ToReal(rate) * ctx.f2.f64 + Real(kHalf)));
        Store32(scratch, whole);
        ticks = Signed16(whole);
    }
    // The longer time counts
    const uint32_t left = SignedShort(place + 10);
    if (ticks == kForEver || left != kForEver && int32_t(left) < int32_t(ticks))
        Store16(place + 10, ticks);
    StoreFloat(place + 12, ctx.f1.f64);
    Store16(place + 8, Load16(place + 8) | kComesCloser);
    return 1;
})

// Gives how far an actor can jump, in metres, probably: by its character, or by its body's definition.
//   In:  r3 actor; r4 where to put whether it can jump any distance, or 0
//   Out: f1 = how far
// (name unconfirmed)
H3_REPLACE_FLOAT(825172F8, actor_jump_distance_get, {
    const uint32_t actorId = ctx.r3.u32, anyDistanceAt = ctx.r4.u32;
    constexpr uint32_t kHighest = 6;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorId), data = Data(ctx, Load32(actor + 20));
    const uint32_t character = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    if (anyDistanceAt != 0)
        Store8(anyDistanceAt, 0);
    const uint32_t kind = character != 0 ? SignedShort(character + 26) : 0;
    if (int32_t(kind) <= 0)
        // The character doesn't say it. A biped's definition does, everything else jumps 1.5
        return Real(Load8(data + 154) == 0 ? TagData(Load32(data)) + 792 : kRealThreeHalves);
    // 7 is "any distance"
    if (anyDistanceAt != 0)
        Store8(anyDistanceAt, int32_t(kind) > int32_t(kHighest) ? 1 : 0);
    // 1 to 6 are steps; the game's globals have a number for each
    const uint32_t globals = Load32(kGameGlobalsTag), step = int32_t(kind) < int32_t(kHighest) ? kind : kHighest;
    if (globals == 0 || int32_t(Load32(globals + 200)) <= 0)
        return Real(kZero);
    return Real(Load32(globals + 204) + (step + 36) * 4);
})

namespace
{
    // Lets an actor aim in a direction, given as an angle as seen from above.
    //   vector: room for the direction; angleAt: where the angle is
    void AimInDirection(PPCContext& ctx, uint8_t* base, uint32_t actor, uint32_t angleAt, uint32_t vector)
    {
        const double zero = Real(kZero);
        // The cosine and the sine of the angle are the direction
        ctx.f1.f64 = Real(angleAt);
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        StoreFloat(vector, cosine);
        ctx.f1.f64 = Real(angleAt);
        Call(ctx, base, math_sine);
        StoreFloat(vector + 4, Single(ctx.f1.f64));
        StoreFloat(vector + 8, zero);
        Call(ctx, base, vector3d_normalize, vector);
        if (!(ctx.f1.f64 > zero))
            return;
        // Shoot into this direction
        Store16(actor + 1512, 4);
        Store32(actor + 1516, 5);
        Copy(actor + 1520, vector, 12);
        Store8(actor + 1567, 1);
    }
}

// Where an actor looks and shoots on its way to a vehicle: at its enemy, where it goes, or at the vehicle.
//   In:  r3 actor {+1360 the vehicle, +1512 and +1516 where to shoot, +1536 to +1544 where to look}; r4 the behavior's state {+36 an angle,
//          +44 whether to shoot there}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8253EBA0, behavior_enter_vehicle_act, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kInFight = 7, kEntersVehicle = 138;
    GuestFrame frame(ctx, base, 96);
    const uint32_t actor = Actor(ctx, actorId), player = Call(ctx, base, object_find_player_inside, Load32(actor + 1360), 0, 0);
    if (Load8(state + 44) != 0)
        AimInDirection(ctx, base, actor, state + 36, frame.Address(0));
    else if (Short(actor + 770) >= int32_t(kInFight) && player == kNone)
    {
        // In a fight, and no player sits in the vehicle: at its target
        Store32(actor + 1516, 2);
        Store16(actor + 1512, 4);
    }
    else if (Load8(Actor(ctx, actorId) + 1836) != 0)
    {
        // Else where it goes
        Store16(actor + 1512, 2);
        Store32(actor + 1516, 0);
    }
    // And it looks at the vehicle
    const uint32_t vehicle = Load32(actor + 1360);
    Store16(actor + 1536, 2);
    Store32(actor + 1540, 7);
    Store32(actor + 1544, vehicle);
    Store8(actor + 1636, 1);
    Store32(actor + 1572, kEntersVehicle);
    Store8(actor + 1630, 1);
    return ctx.r3.u32;
})

// Where an actor shoots that is stuck somewhere and gets out of there.
//   In:  r3 actor {+1196 whom it fights}; r4 the behavior's state {+36 flags: 0x20 for a certain angle, +40 the angle}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(825479B0, behavior_cure_isolation_act, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Actor(ctx, actorId);
    if ((Load32(state + 36) & 0x20) != 0)
    {
        AimInDirection(ctx, base, actor, state + 40, frame.Address(0));
        return ctx.r3.u32;
    }
    // Else it needs a target, one that it sees (1 or 2)
    const uint32_t target = Load32(actor + 1196);
    if (target == kNone)
        return ctx.r3.u32;
    const uint32_t seen = Signed8(Load8(TlsElement(ctx, tls::kPropReferences, target, 60) + 28));
    if (int32_t(seen) < 1 || int32_t(seen) > 2 || !True(Call(ctx, base, actor_has_weapon_that_shoots, actorId)))
        return ctx.r3.u32;
    // Shoot at it
    Store16(actor + 1512, 4);
    Store32(actor + 1516, 2);
    Store8(actor + 1636, 1);
    return Call(ctx, base, actor_update_steady_fire_flag, actorId);
})

// Works out in which direction a vehicle should steer next: towards where it wants to go, but neither too far nor too fast.
//   In:  r3 actor; r4 vehicle; r5 where the vehicle looks; r10 where to put the angle; on the stack: where to put the direction; f1 and f2 how
//          far it should turn, added; f3 makes it turn less far, 0 for no change; f4 how far it turned last
//   Out: r3 = 1, or 0 when it looks straight up or down
// (name unconfirmed)
H3_REPLACE_INT(820CA9F8, actor_turn_direction_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, vehicle = ctx.r4.u32, looksAt = ctx.r5.u32;
    const uint32_t angleAt = ctx.r10.u32, out = Load32(ctx.r1.u32 + 84);
    const double wanted = Single(ctx.f1.f64 + ctx.f2.f64), scale = ctx.f3.f64, last = ctx.f4.f64;
    GuestFrame frame(ctx, base, 64);
    // What the character says about driving: +64 the most it turns, +68 the most at once (both in degrees), +72 how strongly it turns
    const uint32_t character = Call(ctx, base, actor_get_vehicle_properties, actorId, Load32(Data(ctx, vehicle)));
    const double zero = Real(kZero), radians = Real(kRadians), strength = Real(character + 72);
    const auto Within = [](double number, double limit) {
        const double raised = number > -limit ? number : -limit;
        return !(raised < limit) ? limit : raised;
    };
    double turn = strength > zero ? Single(strength * wanted) : wanted;
    // The most it may turn, or a quarter turn
    double most = Real(character + 64);
    most = most > zero ? Single(most * radians) : Real(kQuarterTurn);
    if (scale > zero)
        most = Single(most * scale);
    // From there to how far it turned last, and the most it may change at once
    turn = Single(Within(turn, most) - last);
    double atOnce = Real(character + 68);
    if (atOnce > zero)
    {
        if (!(Single(turn * last) < zero) && scale > zero)
            atOnce = Single(atOnce * scale);
        atOnce = Single(atOnce * radians);
    }
    else
        atOnce = Real(kMostTurn);
    const double angle = Single(Within(turn, atOnce) + last);
    // Turn the vehicle's direction by that angle, as seen from above: without how steep it is
    Copy(out, looksAt, 12);
    StoreFloat(out + 8, zero);
    Call(ctx, base, vector3d_normalize, out);
    if (ctx.f1.f64 == zero)
        return 0;
    // Around "up", with the cosine and the sine of the angle
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    Call(ctx, base, vector3d_rotate_about_axis, out, kUp);
    StoreFloat(angleAt, angle);
    return 1;
})

// Lets a vehicle steer towards a direction, and remembers how far it turns.
//   In:  r3 actor {+2140 how far it turned last, +2148 now}; r4 vehicle; r6 where the vehicle looks; r7 where it should go; r8 where to put
//          where to steer; f1 is added to how far it turns
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8256CFB0, actor_steer_toward, {
    const uint32_t actorId = ctx.r3.u32, vehicle = ctx.r4.u32, looksAt = ctx.r6.u32, wanted = ctx.r7.u32, out = ctx.r8.u32;
    const double more = ctx.f1.f64;
    GuestFrame frame(ctx, base, 80);
    const uint32_t actor = Actor(ctx, actorId), angleAt = actor + 2148;
    // The angle between where it looks and where it should go
    Call(ctx, base, vector2d_angle_between, looksAt, wanted);
    const double zero = Real(kZero);
    // The function has more arguments than registers: the ninth goes on the stack
    Store32(frame.Address(4), out);
    ctx.r10.u64 = angleAt;
    ctx.f2.f64 = more;
    ctx.f3.f64 = zero;
    ctx.f4.f64 = Real(actor + 2140);
    if (!True(Call(ctx, base, actor_turn_direction_get, actorId, vehicle, looksAt)))
    {
        // There is none: straight on
        StoreFloat(angleAt, zero);
        Copy(out, looksAt, 12);
    }
    return ctx.r3.u32;
})

// Tells a unit which special place it goes through with a step of its path: where to climb or to jump.
//   In:  r3 actor {+1900 the steps: 28 bytes each}; r4 step {+0 kind, +4 area, +8 which part of the level, +10 place}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82515638, actor_path_step_unit_set, {
    const uint32_t actorId = ctx.r3.u32, stepNumber = ctx.r4.u32;
    constexpr uint32_t kIsSpecialPlace = 8, kCanBeUsed = 1, kGoesThrough = 1;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorId), step = actor + 1900 + Signed16(stepNumber) * 28, unit = Load32(actor + 20);
    if (Load16(step) != kIsSpecialPlace || unit == kNone)
        return ctx.r3.u32;
    // Both have to exist
    if (!True(Call(ctx, base, pathfinding_hint_reference_valid, step + 8)) || !True(Call(ctx, base, pathfinding_sector_reference_valid, step + 4)))
        return ctx.r3.u32;
    // The place in the map of ways (20 bytes each)
    const uint32_t ways = Call(ctx, base, structure_bsp_get_pathfinding_data, Load16(step + 8));
    const uint32_t place = Load32(ways + 76) + SignedShort(step + 10) * 20, data = Data(ctx, unit), flags = Load32(data + 1024);
    if ((Load32(place + 8) & kCanBeUsed) == 0)
    {
        // It can't be used now: the unit goes through none
        Store32(data + 1024, flags & ~kGoesThrough);
        Store16(data + 1028, 0xFFFF);
        Store16(data + 1030, 0xFFFF);
        return ctx.r3.u32;
    }
    // Upper half: part of the level; lower half: which one there
    const uint32_t number = Load32(place + 4) & 0xFFFF;
    Store16(frame.Address(0), number != 0xFFFF ? Load16(step + 8) : 0xFFFF);
    Store16(frame.Address(0) + 2, number);
    Store32(data + 1024, flags | kGoesThrough);
    Store32(data + 1028, Load32(frame.Address(0)));
    return ctx.r3.u32;
})

// Gives which way is "up" at a firing position.
//   In:  r3 firing position {+12 what it is on, +16 flags, +28 two angles}; r4 where to put it
//   Out: r3 = 1, or what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8256A6B8, firing_point_direction_get, {
    const uint32_t place = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kIsUpright = 0x80;
    GuestFrame frame(ctx, base, 48);
    if ((Load16(place + 16) & kIsUpright) != 0)
    {
        Copy(out, kUp, 12);
        return 1;
    }
    // From two angles to a direction, as seen from what it is on; then turn it with that
    Call(ctx, base, vector3d_from_angles, frame.Address(0), place + 28);
    return Call(ctx, base, reference_frame_vector_to_world, Load16(place + 12), frame.Address(0), out);
})

// Whether an actor in a vehicle stays in cover. If its enemy is too far away for long enough, or it is almost where it wanted to go, it leaves.
//   In:  r3 actor {+904 vehicle, +1196 whom it fights}; r4 the behavior's state {+36 whether it goes to a place, +38 for how many ticks its
//          enemy was too far away}
//   Out: r3 = NONE (it isn't for this one), -2 it stays, -3 it is over
// (name unconfirmed)
H3_REPLACE_INT(82531798, behavior_vehicle_cover_check, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kStays = 0xFFFFFFFE, kIsOver = 0xFFFFFFFD;
    GuestFrame frame(ctx, base, 80);
    const uint32_t actor = Actor(ctx, actorId), vehicle = Load32(actor + 904);
    if (vehicle == kNone)
        return kNone;
    // What does its character say about driving this vehicle, and who is its enemy?
    const uint32_t forTime = Call(ctx, base, actor_get_vehicle_properties, actorId, Load32(Data(ctx, vehicle))), target = Load32(actor + 1196);
    if (target == kNone || forTime == 0)
        return kNone;
    // The original asks for the same a second time, this time to know how far is too far: 20 when the character doesn't say it
    const uint32_t forDistance = Call(ctx, base, actor_get_vehicle_properties, actorId, Load32(Data(ctx, Load32(actor + 904))));
    bool isTooFar = false;
    if (forDistance != 0)
    {
        const double most = Real(forDistance + 176) > Real(kZero) ? Real(forDistance + 176) : Real(kRealTwenty);
        isTooFar = Real(TlsElement(ctx, tls::kPropReferences, target, 60) + 52) > most;
    }
    // Count the ticks while it is
    Store16(state + 38, isTooFar ? Load16(state + 38) + 1 : 0);
    if (Load8(state + 36) != 0)
    {
        // It is on its way to a place: is it almost there?
        Call(ctx, base, actor_path_get_length, actorId, kNone);
        const double left = ctx.f1.f64;
        Call(ctx, base, actor_get_destination_radius, actorId);
        if (left < Single(ctx.f1.f64 * Real(kRealTwo)))
            return kIsOver;
    }
    // Ticks times seconds per tick
    const uint32_t ticks = SignedShort(state + 38);
    Store64(frame.Address(0), int32_t(ticks));
    return Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * ToReal(ticks)) > Real(forTime + 180) ? kIsOver : kStays;
})

// Notes which characters a squad can have, so that what they need is loaded in time.
//   In:  r3 list {+0 the entries, 8 bytes each: which part of the level, character, variant; +240 how many, 30 at most}; r4 squad; r5 fire
//          team
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8256E590, flight_way_points_collect, {
    const uint32_t list = ctx.r3.u32, squadNumber = ctx.r4.u32, teamNumber = ctx.r5.u32;
    constexpr uint32_t kMost = 30;
    const uint32_t level = Load32(kScenario), squad = Signed16(squadNumber), team = Signed16(teamNumber);
    if (Short(list + 240) >= int32_t(kMost) || int32_t(squad) < 0 || int32_t(squad) >= int32_t(Load32(level + 920)))
        return list;
    // The squad (64 bytes each), and the fire team in it (108 bytes each)
    const uint32_t squadAt = Load32(level + 924) + squad * 64;
    if (int32_t(team) < 0 || int32_t(team) >= int32_t(Load32(squadAt + 52)))
        return list;
    const uint32_t teamAt = Load32(squadAt + 56) + team * 108, activeParts = Load32(kActiveParts);
    // Two words with one bit for each character: which have been seen already? There is only room for 64 of them
    const uint32_t seen = ctx.r1.u32 - 64;
    Store64(seen, 0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(teamAt + 96)); i++)
    {
        // Which character, and in which part of the level it is needed. Each one only once
        const uint32_t wish = Load32(teamAt + 100) + i * 8, character = SignedShort(wish), part = Load16(wish + 4);
        const uint32_t wordAt = seen + uint32_t(int32_t(character) >> 5) * 4, bit = 1u << (character & 31), word = Load32(wordAt);
        if ((word & bit) != 0)
            continue;
        Store32(wordAt, word | bit);
        // One that is in the list already ends all of it, also for those that come after it
        for (uint32_t j = 0; int32_t(j) < Short(list + 240); j++)
        {
            if (Load16(list + j * 8 + 2) == (character & 0xFFFF) && Load16(list + j * 8) == part)
                return list;
        }
        // Is its part of the level loaded, and does the level have this character?
        const uint32_t palette = Load32(level + 972);
        if ((ShiftBit(part) & Signed16(activeParts)) == 0 || int32_t(Load32(level + 968)) <= 0 || palette == 0 || int32_t(character) < 0
            || int32_t(character) >= int32_t(Load32(palette + 60)))
            continue;
        // Add each of its variants to the end of the list
        const uint32_t variantsAt = Load32(palette + 64) + character * 12;
        for (uint32_t variant = 0; int32_t(variant) < int32_t(Load32(variantsAt)) && Short(list + 240) < int32_t(kMost); variant++)
        {
            const uint32_t entry = list + SignedShort(list + 240) * 8;
            Store16(entry + 2, character);
            Store16(entry, part);
            Store16(entry + 4, variant);
            Store16(entry + 6, 0);
            Store16(list + 240, Load16(list + 240) + 1);
        }
        if (Short(list + 240) >= int32_t(kMost))
            break;
    }
    return list;
})

// Whether a swarm that scattered waits a moment more before it gathers again: as long as a creature of it is near its enemy, and some seconds
// longer.
//   In:  r3 actor {+24 swarm, +816 flags, +1196 whom it fights}; r4 the behavior's state {+36 1 when none is near any more, +38 for how many
//          ticks}
//   Out: r3 = -2 go on, NONE it is over
// (name unconfirmed)
H3_REPLACE_INT(82570778, behavior_scatter_check, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kGoOn = 0xFFFFFFFE, kDoesNotWait = 0x100000;
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Actor(ctx, actorId), target = Load32(actor + 1196), swarm = Load32(actor + 24);
    if (target == kNone || swarm == kNone)
        return kNone;
    // Its character has to say how a swarm behaves
    const uint32_t character = Call(ctx, base, actor_get_swarm_properties, actorId);
    if (character == 0)
        return kNone;
    if ((Load32(actor + 816) & kDoesNotWait) != 0)
        return kGoOn;
    if (Load8(state + 36) != 0)
    {
        // None was near any more: how long ago? Ticks times seconds per tick
        Store16(state + 38, Load16(state + 38) + 1);
        const uint32_t ticks = SignedShort(state + 38);
        Store64(frame.Address(0), int32_t(ticks));
        return Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * ToReal(ticks)) < Real(character + 8) ? kGoOn : kNone;
    }
    // Where the target is, and three quarters of the distance from which on the swarm scatters
    const uint32_t enemy = Call(ctx, base, prop_reference_get_state, target), search = frame.Address(0);
    const double nearby = Single(Real(character + 4) * Real(kThreeQuarters));
    // Go through the creatures, until one is near
    Store32(search + 4, kNone);
    Store32(search, Load32(TlsElement(ctx, tls::kSwarms, swarm, 52) + 24));
    while (const uint32_t creature = Call(ctx, base, creature_second_list_iterator_next, search))
    {
        const uint32_t part = creature + SignedShort(creature + 374);
        if (Load32(creature + 368) != 0 || part == 0)
            continue;
        // By Pythagoras
        const double x = Single(Real(enemy + 4) - Real(part + 20)), y = Single(Real(enemy + 8) - Real(part + 24)),
                     z = Single(Real(enemy + 12) - Real(part + 28));
        if (Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z))))) < nearby)
            return kGoOn;
    }
    // None is near: from now on the time counts
    Store8(state + 36, 1);
    return kGoOn;
})

// Has a flood creature that is a tank walk when it is near its goal and run otherwise, and lets it hold up its arms for a while when it was hit
// hard.
//   In:  r3 actor {+1012 how much it is under fire, +1150 for how many ticks it still protects itself, +1624 and the highest bit of +1720: it
//          walks}
//   Out: r3 = NONE
H3_REPLACE_INT(82573CA0, impulse_tank_throttle_control, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kWalks = 0x80000000;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, actorId), character = Call(ctx, base, character_get_morph_properties, Load32(actor + 92));
    const uint32_t depth = Signed16(Call(ctx, base, actor_find_behavior_depth, actorId, behaviors::kPerimeter));
    // What the character says, or a usual number
    const auto Setting = [&](uint32_t offset, uint32_t usual) {
        return Real(character + offset) > Real(kZero) ? Real(character + offset) : Real(usual);
    };
    bool walks = false;
    if (depth == kNone && character != 0 && Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1 && Load32(actor + 1196) != kNone)
    {
        // It has a way to go, and an enemy. How far is it still?
        Call(ctx, base, ai_point_distance_squared_to_position, actor + 1856, actor + 856);
        const double distance = Single(std::sqrt(ctx.f1.f64));
        // It begins to walk when it is near, and only stops when it is a good deal farther away: so it doesn't change all the time
        const bool walksNow = (Load32(actor + 1720) & kWalks) != 0;
        walks = walksNow ? !(distance > Setting(128, kRealFive)) : distance < Setting(132, kRealThree);
        Store8(actor + 1624, walks ? 1 : 0);
    }
    const uint32_t flags = Load32(actor + 1720);
    Store32(actor + 1720, walks ? flags | kWalks : flags & ~kWalks);
    // Protect itself? Not without enough damage
    if (character == 0 || !(Real(actor + 1012) > Setting(136, kRealFifth)))
        return kNone;
    // Seconds times ticks per second, plus a half to round to the nearest
    const uint32_t rate = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store64(frame.Address(0), int32_t(rate));
    const uint32_t ticks = ToWhole(Single(ToReal(rate) * Setting(140, kRealThree) + Real(kHalf)));
    Store32(frame.Address(0), ticks);
    Store16(actor + 1150, ticks);
    return kNone;
})
