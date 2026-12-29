// Functions for AI characters: making a squad appear, choosing targets, driving around things, dodging, points and tasks.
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
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AA188, ai_task_actor_iterator_new);
H3_GAME_FUNCTION(820AA338, ai_task_actor_iterator_next);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820C1570, actor_unit_is_busy);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C94A0, path_find_obstacle);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(82198E60, place_get_cluster_reference);
H3_GAME_FUNCTION(8219D360, angles_to_directions);
H3_GAME_FUNCTION(82302FC0, bits_set_first);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(823550D8, unit_get_animation_movement);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(824FBA58, command_script_order_begin);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(82504EE8, actor_begin_at_place);
H3_GAME_FUNCTION(82505120, actor_begin_first_actions);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(82516360, actor_find_way_to_dodge);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251A178, actor_set_vehicle_seat);
H3_GAME_FUNCTION(8251F900, speech_try_rule);
H3_GAME_FUNCTION(82528238, creature_second_list_iterator_next);
H3_GAME_FUNCTION(8253BE58, actor_guess_where_enemy_is);
H3_GAME_FUNCTION(8254A780, vehicle_find_free_seat);
H3_GAME_FUNCTION(8254A8F8, vehicle_find_seat_to_place);
H3_GAME_FUNCTION(8254AC70, scenario_vehicle_get_object);
H3_GAME_FUNCTION(8254ADA8, squad_vehicle_is_ready);
H3_GAME_FUNCTION(8254AE80, squad_find_closed_places);
H3_GAME_FUNCTION(8254BDD0, squad_member_begin_script);
H3_GAME_FUNCTION(8254D1C8, squad_place_at_start);
H3_GAME_FUNCTION(8254D410, squad_starting_place_pick);
H3_GAME_FUNCTION(825618E8, actor_has_firing_position_near);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace actions = h3::native::actions;
    namespace names = h3::native::names;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::ShiftBit;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kActorSize = 2700, kSquadSize = 176;

    constexpr uint32_t kUnits = 4099;                              // the kinds of objects that are characters or vehicles, one bit each

    // Half a number, signed
    uint32_t SignedHalf(uint32_t value) { return uint32_t(int32_t(int16_t(value))); }


    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Lets a task of an AI objective begin at once, and all characters that work on it remember that for a while.
//   In:  r3 objective; r4 which of its tasks
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82510700, ai_task_begin_now, {
    constexpr uint32_t kBegun = 4 | 512 | 2048, kKind = 15;            // settings of a task; what a character remembers
    const uint32_t objective = ctx.r3.u32, which = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t cursor = frame.Address(0);  // {actor, ..}
    const uint32_t first = uint32_t(Short(TlsElement(ctx, tls::kObjectives, objective, 10) + 2));
    const uint32_t task = TlsSlot(ctx, tls::kTaskRecords) + SignedHalf(first + which) * 56;  // {.., +10 (2 bytes) settings, +12 when it began, ..}
    Store32(task + 12, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store16(task + 10, Load16(task + 10) | kBegun);
    Call(ctx, base, ai_task_actor_iterator_new, objective, which, cursor);
    while (Call(ctx, base, ai_task_actor_iterator_next, cursor) != 0)
    {
        const uint32_t actor = Load32(cursor);
        Call(ctx, base, actor_key_slot_set, actor, kKind, 1u, 3u);
        Store8(TlsElement(ctx, kActors, actor, kActorSize) + 833, 1);
    }
    return 0;
})

// A script lets a character play an animation, at a certain point if there is one.
//   In:  r3 actor: the character
//        r4 script: its command script
//        r5 hasToFinish: handed on to the script
//        r6 goesOn: 1 = the script doesn't wait for the end (byte)
//        r7 first, r8 second: the names of the animation
//        r9 ninth: handed on (byte)
//        r10 the point, or -1
//        on the stack last: handed on (byte)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82512CE0, command_script_play_animation, {
    constexpr uint32_t kPlay = 1, kWaitOrder = 23, kScriptSize = 392;
    const uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, hasToFinish = ctx.r5.u32, goesOn = ctx.r6.u32, first = ctx.r7.u32, second = ctx.r8.u32;
    const uint32_t ninth = ctx.r9.u32, point = ctx.r10.u32, last = Load8(ctx.r1.u32 + 87);
    if (script == kNone || actor == kNone)
        return actor;
    const uint32_t unit = Load32(TlsElement(ctx, kActors, actor, kActorSize) + 20);
    if (unit == kNone)
        return actor;
    GuestFrame frame(ctx, base, 128);
    // {what to do, +4, +8 names, +12, +13 (bytes), +16, +20 goes on, +21 has a place, +24 the place, +36 the direction there, +48}
    const uint32_t order = frame.Address(0);
    for (uint32_t at = 0; at < 52; at += 4)
        Store32(order + at, 0);
    Store32(order + 4, first);
    Store32(order + 8, second);
    Store8(order + 12, ninth);
    Store8(order + 20, goesOn);
    Store32(order + 16, kNone);
    Store32(order, kPlay);
    Store8(order + 13, 1);
    Store8(order + 48, last);
    if (True(Call(ctx, base, cs_point_reference_valid, point)))
    {
        // {.., +32 place, .., +52 angles}, 60 bytes for each point; 52 for each set of points
        const uint32_t sets = Load32(Load32(Load32(kScenario) + 1064) + 4);
        const uint32_t record = Load32(sets + (point >> 16) * 52 + 36) + (point & 0xFFFF) * 60;
        Call(ctx, base, ai_point_get_world_position, record + 32, order + 24);
        Call(ctx, base, vector3d_from_angles, order + 36, record + 52);
        Copy(order + 44, kZero, 4);
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, order + 36);
        if (ctx.f1.f64 > Real(kZero))
            Store8(order + 21, 1);
    }
    // Now the character gets the order. If it takes it, the script may have to wait until it is done
    uint32_t result = Call(ctx, base, object_submit_action, unit, order);
    if (!True(result))
        return result;
    if (!True(goesOn))
        result = Call(ctx, base, command_script_order_begin, script, kWaitOrder, hasToFinish);
    Store8(TlsElement(ctx, tls::kCommandScripts, script, kScriptSize) + 279, 1);
    return result;
})

// Tells a driver by which angle to turn so that the vehicle passes beside a place, in the direction in which it shall go on from there.
//   In:  r3 actor: the driver
//        r4 the vehicle
//        r5: 0 = pass on the outside, 1 = cut the corner (2 bytes)
//        r6 from: where the vehicle is {x, y}
//        r7 the place
//        r8 after: the direction after it
//        r9 sector: the vehicle's sector
//   Out: f1 = the angle, 0 when there is nothing to do or something is in the way
// (name unconfirmed)
H3_REPLACE_FLOAT(82518688, actor_get_turn_to_pass_place, {
    constexpr uint32_t kNear = 0x82058B4C, kFar = 0x8273D02C, kRange = 0x82058B48, kPush = 0x82026484;
    const uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, from = ctx.r6.u32, place = ctx.r7.u32, after = ctx.r8.u32, sector = ctx.r9.u32;
    const int32_t way = int16_t(ctx.r5.u32);
    const uint32_t record = TlsElement(ctx, kActors, actor, kActorSize);
    GuestFrame frame(ctx, base, 304);
    const uint32_t turned = frame.Address(64), direction = frame.Address(72), start = frame.Address(88), hit = frame.Address(112);
    // {.., +36 how wide, .., +56 how large its turns are}
    const uint32_t driving = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(Data(ctx, vehicle)));
    const double nothing = Real(kZero), one = Real(kOne), radius = Real(driving + 56);
    const double placeX = Real(place), placeY = Real(place + 4), fromX = Real(from), fromY = Real(from + 4);

    // The direction to the place, with length 1
    double x = Single(placeX - fromX), y = Single(placeY - fromY);
    const double distance = Single(std::sqrt(Single(x * x + Single(y * y))));
    if (!(std::fabs(distance) < Real(kAlmostNothing)))
    {
        const double scale = Single(one / distance);
        x = Single(scale * x);
        y = Single(scale * y);
    }
    // Is the way after the place to the left?
    const double afterX = Real(after), afterY = Real(after + 4), minusY = -y;
    const bool isLeft = Single(afterX * minusY + Single(afterY * x)) > nothing;

    // A point beside the place
    double goalX = 0;
    double goalY = 0;
    if (way == 0)
    {
        goalX = isLeft ? Single(-afterY * radius + placeX) : Single(-radius * -afterY + placeX);
        goalY = isLeft ? Single(afterX * radius + placeY) : Single(-radius * afterX + placeY);
    }
    else
    {
        if (way != 1)
            return nothing;
        StoreFloat(turned, Single(x - afterX));
        StoreFloat(turned + 4, Single(y - afterY));
        Call(ctx, base, vector2d_normalize, turned);
        goalX = Single(Real(turned) * -radius + placeX);
        goalY = Single(Real(turned + 4) * -radius + placeY);
    }
    goalX = isLeft ? Single(-radius * minusY + goalX) : Single(minusY * radius + goalX);
    goalY = isLeft ? Single(-radius * x + goalY) : Single(x * radius + goalY);

    // How far that is ahead of the vehicle, and to the side. If it is too near, it goes on straight ahead. From far away it aims further to the side
    const double ahead = Single(Single(goalX * x + Single(goalY * y)) - Single(fromY * y + Single(fromX * x)));
    const double aside = Single(Single(goalY * x + Single(goalX * minusY)) - Single(fromY * x + Single(fromX * minusY)));
    const double near = Single(radius * Real(kNear));
    if (!(ahead > near))
        return nothing;
    const double part = ahead > Single(radius * Real(kFar)) ? one : Single(Single(ahead - near) / Single(radius * Real(kRange)));
    // The point goes to the side, so that the vehicle has room for its turn
    const double push = Single(Single(part * Real(kPush) - one) * aside);
    goalX = Single(push * minusY + goalX);
    goalY = Single(push * x + goalY);
    StoreFloat(turned, Single(goalX - fromX));
    StoreFloat(turned + 4, Single(goalY - fromY));
    Call(ctx, base, vector2d_normalize, turned);
    const double length = ctx.f1.f64, toGoalX = Real(turned), toGoalY = Real(turned + 4);

    // Is the way there free?
    const uint32_t ground = Load16(record + 932), home = record + 936;
    Copy(start + 8, record + 864, 4);
    StoreFloat(direction, toGoalX);
    StoreFloat(direction + 4, toGoalY);
    StoreFloat(direction + 8, nothing);
    StoreFloat(start, fromX);
    StoreFloat(start + 4, fromY);
    Call(ctx, base, reference_frame_vector_to_local, ground, direction, direction);
    Call(ctx, base, reference_frame_point_to_local, ground, start, start);
    if (True(Call(ctx, base, pathfinding_sector_reference_valid, home)))
    {
        Store32(frame.Address(4), direction);
        Store8(frame.Address(31), 0);
        Store8(frame.Address(39), 0);
        Store8(frame.Address(47), 0);
        Store32(frame.Address(52), 0);
        Store32(frame.Address(60), hit);
        ctx.f1.f64 = Real(driving + 36);
        ctx.f2.f64 = length;
        if (True(Call(ctx, base, path_find_obstacle, 0u, sector, kNone, 2u, 1u, start, Load32(home), Load32(kUsualPathSettings))))
            return nothing;
    }
    // The angle between the straight way and the way to that point
    double cosine = Single(toGoalX * x + Single(toGoalY * y));
    if (cosine > one)
        cosine = 1.0;
    ctx.f1.f64 = cosine;
    Call(ctx, base, arc_cosine_clamped);
    return isLeft ? -ctx.f1.f64 : ctx.f1.f64;
})

// Can the gun of a vehicle be turned to an enemy without turning the whole vehicle? Only for one kind of vehicle.
//   In:  r4 the vehicle; r5 the enemy, as its driver knows them
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251B1D8, vehicle_gun_reaches_target, {
    constexpr uint32_t kKind = 5, kNeedsNobody = 1, kSeatSize = 228, kShoots = 8;  // a kind of vehicle; settings of a vehicle and of a seat
    const uint32_t vehicle = ctx.r4.u32, enemy = ctx.r5.u32, data = Data(ctx, vehicle), definition = TagOf(Load32(data));
    GuestFrame frame(ctx, base, 96);
    const uint32_t toEnemy = frame.Address(0), forward = frame.Address(16), origin = frame.Address(32);
    if (enemy == kNone || Call(ctx, base, vehicle_get_physics_type, vehicle) != kKind)
        return 0;
    if ((Load32(definition + 248) & kNeedsNobody) != 0)
        return 1;
    // Does it hang on a character or on another vehicle that has somebody to steer?
    if (const uint32_t carrier = Load32(data + 16); carrier != kNone)
    {
        const uint32_t its = Data(ctx, carrier);
        const bool isUnit = (ShiftBit(Load8(its + 154)) & kUnits) != 0;
        if (isUnit && (Load32(its + 364) != kNone || Load32(its + 664) != kNone))
            return 1;
    }

    // The last seat with a gun
    uint32_t seat = 0;
    for (int32_t i = 0; i < int32_t(Load32(definition + 672)); i = int16_t(i + 1))
        if (const uint32_t each = Load32(definition + 676) + uint32_t(i) * kSeatSize; (Load32(each) & kShoots) != 0)
            seat = each;
    if (seat == 0)
        return 1;
    const uint32_t place = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, enemy, 60));
    Call(ctx, base, object_get_origin, vehicle, origin);
    Call(ctx, base, object_get_orientation, vehicle, forward, 0u);
    const double nothing = Real(kZero);
    StoreFloat(forward + 8, nothing);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, forward);
    if (!(ctx.f1.f64 > nothing))
        return 1;
    StoreFloat(toEnemy, Single(Real(place + 4) - Real(origin)));
    StoreFloat(toEnemy + 4, Single(Real(place + 8) - Real(origin + 4)));
    StoreFloat(toEnemy + 8, nothing);
    Call(ctx, base, vector3d_normalize, toEnemy);
    if (!(ctx.f1.f64 > nothing))
        return 1;
    Call(ctx, base, vector2d_angle_between, forward, toEnemy);
    return ctx.f1.f64 > Real(seat + 180) && !(ctx.f1.f64 > Real(seat + 184)) ? 1 : 0;
})

// Is a point in one of the places of the level that a list with its number names?
//   In:  r3 {(2 bytes) which list, .. the point}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251E920, ai_point_is_in_listed_place, {
    // where the level's structure is {.., +200 how many, +204 {.., +120 tag with the places}}
    constexpr uint32_t kPlaceSize = 52;
    const uint32_t point = ctx.r3.u32, level = Load32(kGameGlobalsTag);
    if (level == 0 || int32_t(Load32(level + 200)) <= 0)
        return 0;
    const uint32_t tag = Load32(Load32(level + 204) + 120);
    const uint32_t places = tag != kNone ? TagOf(tag) : 0;  // {.., +32 the places, .., +52 how many lists, +56 lists {first, how many}, 2 bytes each}
    const int32_t which = Short(point);
    if (places == 0 || which < 0 || which >= int32_t(Load32(places + 52)))
        return 0;
    GuestFrame frame(ctx, base, 48);
    const uint32_t list = Load32(places + 56) + uint32_t(which) * 4;
    uint32_t result = 0;
    for (int32_t i = Short(list); i < int32_t(Short(list)) + int32_t(Short(list + 2)); i = int16_t(i + 1))
    {
        result = Call(ctx, base, speech_try_rule, places, point, Load32(places + 32) + uint32_t(i) * kPlaceSize, 0u, 0u, 0u);
        if (True(result))
            return result;
    }
    return result;
})

// Lets the creatures of a swarm go: they don't belong to the character that led them any more, nor to each other.
//   In:  r3 actor: the character
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(82524D80, actor_release_swarm, {
    const uint32_t actor = ctx.r3.u32, record = TlsElement(ctx, kActors, actor, kActorSize), which = Load32(record + 24);
    if (which == kNone)
        return actor;
    // The character and its swarm forget each other
    const uint32_t swarm = TlsElement(ctx, tls::kSwarms, which, 52);
    Store32(record + 24, kNone);
    Store32(swarm + 4, kNone);
    // Each creature keeps {.., +4 whose it is, .., +12 the next one} at a place in its data that +374 gives
    for (uint32_t creature = Load32(swarm + 24); creature != kNone;)
    {
        const uint32_t data = Data(ctx, creature);
        const uint32_t member = Load32(data + 368) == 0 ? data + uint32_t(Short(data + 374)) : 0;
        creature = member != 0 ? Load32(member + 12) : kNone;
        if (member != 0)
            Store32(member + 4, kNone);
    }
    return actor;
})

// Can the infection forms of the flood do something to a unit now? Not while it is changing its form or is taken over already.
//   In:  r3 the unit
//        r4 canBeInfectedAt: where to put 1 if one of them could take it over right now (byte): a living character of the game with less than
//                            40 percent of its health, and none whose tag forbids it. May be 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825271E8, unit_is_not_being_taken_over, {
    constexpr uint32_t kLittle = 0x82022DB8, kNeverInfected = 128;  // 0.4 of its health; a flag of a kind of character
    const uint32_t unit = ctx.r3.u32, canBeInfectedAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (canBeInfectedAt != 0)
    {
        Store8(canBeInfectedAt, 0);
        // +248 is its health, +380 its player, +364 who thinks for it
        const uint32_t entry = ObjectEntry(ctx, unit), data = Load32(entry + 12);
        if (Load8(entry + 3) == 0 && Real(data + 248) < Real(kLittle) && Load32(data + 380) == kNone)
        {
            uint32_t kind = 0;
            if (const uint32_t actor = Load32(data + 364); actor != kNone)
                kind = Call(ctx, base, character_get_general_properties, Load32(TlsElement(ctx, kActors, actor, kActorSize) + 92));
            if (kind == 0 || (Load32(kind) & kNeverInfected) == 0)
                Store8(canBeInfectedAt, 1);
        }
    }
    // Does it do one of these now?
    for (const uint32_t action : {actions::kGetInfected, actions::kHostileMorph, actions::kMorph})
        if (True(Call(ctx, base, unit_does_action, unit, action)))
            return 0;
    return 1;
})

// Works out how far the animation of a blow would move a character.
//   In:  r3 the character; r4, r6 and r7 (bytes) 1: a leap, a blow with the other hand, a tackle; r8, r9, r10 and one on the stack: where
//        to put the results
//   Out: r3 = 1, or 0 when there is no such animation
// (name unconfirmed)
H3_REPLACE_INT(8252CE60, actor_get_melee_movement, {
    // The game's own names for the animations: how the character stands, and what it does
    enum Stance : uint32_t { kBerserk = names::kBerserk, kCombat = names::kCombat, kArmored = names::kArmored };
    enum Action : uint32_t { kMelee = names::kMelee, kLeapMelee = names::kLeapMelee, kMeleeOffHand = names::kMeleeOffHand,
        kMeleeTackle = names::kMeleeTackle };
    const uint32_t actor = ctx.r3.u32, isLeap = ctx.r4.u32, isOffHand = ctx.r6.u32, isTackle = ctx.r7.u32;
    const uint32_t eighth = ctx.r8.u32, secondTo = ctx.r9.u32, ticksTo = ctx.r10.u32, eleventh = Load32(ctx.r1.u32 + 84);
    const uint32_t record = TlsElement(ctx, kActors, actor, kActorSize);
    GuestFrame frame(ctx, base, 80);
    const uint32_t charge = Call(ctx, base, actor_get_charge_properties, actor);  // {bits: 4 has no animations for being berserk, ..}
    const bool isBerserk = Load8(record + 834) != 0 && (charge == 0 || (Load32(charge) & 4) == 0);
    const uint32_t stance = isBerserk ? kBerserk : Load8(record + 1148) != 0 ? kArmored : kCombat;
    const uint32_t action = True(isLeap) ? kLeapMelee : True(isOffHand) ? kMeleeOffHand : True(isTackle) ? kMeleeTackle : kMelee;
    Store32(frame.Address(4), eighth);
    return Call(ctx, base, unit_get_animation_movement, Load32(record + 20), stance, action, 0u, 0u, eleventh, ticksTo, secondTo);
})

// Lets a character that has lost an enemy look for a place from which to search.
//   In:  r3 actor: the character
//        r4: the enemy, as the character knows them
//   Out: r3 = 1 when it found one, else 0
// (name unconfirmed)
H3_REPLACE_INT(82536BA0, actor_find_place_to_search, {
    constexpr uint32_t kUsualRadius = 0x820242D4, kWideRadius = 0x820397E4, kKnownSize = 256;
    const uint32_t actor = ctx.r3.u32, prop = TlsElement(ctx, kProps, ctx.r4.u32, 60), record = TlsElement(ctx, kActors, actor, kActorSize);
    GuestFrame frame(ctx, base, 64);
    const uint32_t which = Load32(prop + 20);
    if (which == kNone)
        return 0;
    // {.., +4 where it was seen last {.., +72 sector, +76 place}, .., +116 where the search is {.., +76 (2 bytes) has begun, +80 sector,
    // +84 place}}
    const uint32_t known = TlsSlot(ctx, tls::kTrackings);
    const uint32_t entry = Load32(known + 68) + (which & 0xFFFF) * kKnownSize, seen = entry + 4, search = entry + 116;
    const uint32_t manner = Call(ctx, base, actor_get_search_properties, actor);
    if (manner == 0)
        return 0;
    double radius = Real(kUsualRadius);
    if (Load32(record + 904) != kNone)
        radius = Real(kWideRadius);
    else if (Real(manner + 12) > Real(kZero))
        radius = Real(manner + 12);
    const auto Look = [&](uint32_t place, uint32_t sector) {
        ctx.f1.f64 = radius;
        ctx.f2.f64 = Real(kZero);
        return Call(ctx, base, actor_has_firing_position_near, actor, place, sector);
    };
    // The search hasn't begun: where was the enemy seen last? If that isn't known, the character has to guess
    if (Load16(search + 76) == 0)
    {
        if (Load32(seen + 72) != kNone)
            return Look(seen + 76, Load32(seen + 72));
        if (!True(Call(ctx, base, record_object_is_creature, record))
            || !True(Call(ctx, base, actor_guess_where_enemy_is, actor, Load32(record + 1196)))) return 0;
    }
    return Look(search + 84, Load32(search + 80));
})

// Makes the characters of a squad's group appear in the level, each at one of the group's places, with their vehicles.
//   In:  r3 the squad; r4 which of its groups; r5 (2 bytes) the place, or NONE to choose; r6 (2 bytes) how many, or NONE for as many as
//        the level says; r7 (byte) 1: even where one is already; r8 and r9 (bytes) passed on; r10 where to put (byte) 1 when all were
//        already there, or 0
//   Out: r3 = how many places were used
// (name unconfirmed)
H3_REPLACE_INT(8254B578, squad_place_group, {
    constexpr uint32_t kHasOtherTask = 4, kTaskSize = 204, kPlaceSize = 136, kGroupSize = 96, kSquadDefinitionSize = 64;
    enum Seat : uint32_t { kVehicleOnly = 6, kNoVehicle = 7 };
    enum Order : uint32_t { kEnterSeat = 17, kAppearFrom = 35 };
    enum Setting : uint32_t { kStaysOpen = 16, kKeeps = 32 };  // of a place
    const uint32_t squad = ctx.r3.u32, group = ctx.r4.u32, wantedPlace = ctx.r5.u32, isForced = ctx.r7.u32 & 0xFF, eighth = ctx.r8.u32 & 0xFF;
    const uint32_t isSilent = ctx.r9.u32 & 0xFF, allThereAt = ctx.r10.u32, squadNumber = SignedHalf(squad);
    uint32_t wanted = ctx.r6.u32;
    const uint32_t level = Load32(kScenario), record = TlsElement(ctx, tls::kSquads, squad, kSquadSize);
    const uint32_t squadDefinition = Load32(level + 912) + (squad & 0xFFFF) * kSquadDefinitionSize;
    // {.., +4 how many, +18 (2 bytes) vehicle, +20, .., +84 how many places, +88 the places}
    const uint32_t definition = Load32(squadDefinition + 52) + SignedHalf(group) * kGroupSize;
    GuestFrame frame(ctx, base, 736);
    const uint32_t seatAt = frame.Address(8), takenAt = frame.Address(12), leftAt = frame.Address(20);
    const uint32_t enter = frame.Address(48), appear = frame.Address(112), description = frame.Address(176);
    if (allThereAt != 0)
        Store8(allThereAt, 1);
    const bool isOnePlace = int16_t(wantedPlace) != -1;
    if (isOnePlace)
        wanted = 1;
    int32_t objective = -1, task = -1;
    if ((Load16(record + 2) & kHasOtherTask) != 0)
    {
        objective = Short(record + 96);
        task = Short(record + 98);
    }
    if (int16_t(wanted) == -1)
        wanted = Load16(definition + 4);

    // Which places can still be used?
    Call(ctx, base, bits_set_first, leftAt, Load32(definition + 84));
    Store32(takenAt, 0);
    if (isOnePlace)
    {
        if (isForced == 0 && !True(Call(ctx, base, squad_vehicle_is_ready, squadNumber, group, wantedPlace)))
            wanted = 0;
    }
    else
        Call(ctx, base, squad_find_closed_places, squadNumber, group, takenAt);
    const int32_t total = int16_t(wanted);
    if (total <= 0)
        return 0;

    // Finds or makes the vehicle that belongs to a place. `seat` gets where the character sits in it
    uint32_t lastVehicle = kNone;
    const auto GetVehicle = [&](uint32_t place, uint32_t& seat) -> uint32_t {
        const uint32_t wantedSeat = Load16(place + 50);
        Store16(seatAt, 0xFFFF);
        int32_t kind = Short(place + 48);
        if (kind == -1)
            kind = Short(definition + 18);
        if (kind < 0 || kind >= int32_t(Load32(level + 248)) || wantedSeat == kNoVehicle)
            return kNone;
        const uint32_t found = Call(ctx, base, vehicle_find_seat_to_place, uint32_t(kind), wantedSeat, lastVehicle, seatAt);
        if (found != kNone)
        {
            seat = Load16(seatAt);
            return found;
        }

        // None is there: make a new one
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        Call(ctx, base, object_description_begin, description, Load32(Load32(level + 252) + uint32_t(kind) * 48 + 12), kNone, 0u);
        Call(ctx, base, ai_point_get_world_position, place + 8, description + 28);
        Call(ctx, base, angles_to_directions, description + 40, description + 52, place + 24);
        Store32(description + 12, Load32(place + 60) != 0 ? Load32(place + 60) : Load32(definition + 20));
        Store8(description + 320, isSilent);
        uint32_t vehicle = Call(ctx, base, object_new, description);
        if (vehicle == kNone)
            return vehicle;
        const uint32_t before = lastVehicle, data = Data(ctx, vehicle);  // {.., +1280 squad, +1284 the one made before, +1288 name}
        lastVehicle = vehicle;
        Store32(data + 1280, squad);
        Store32(data + 1284, before);
        Store32(data + 1288, Load32(place + 4));
        if (const uint32_t team = Load8(record + 122); team != 0)
            Store32(data + 376, uint32_t(int32_t(int8_t(team))));
        else if (const uint32_t usual = Load16(TagOf(Load32(data)) + 252); usual != 0)
            Store8(record + 122, usual);
        Call(ctx, base, game_mode_objects_attach, vehicle);
        if (Load16(place + 50) != kVehicleOnly)
        {
            Store32(seatAt, kNone);
            seat = Call(ctx, base, vehicle_find_free_seat, vehicle, Load16(place + 50), seatAt, 0u);
            if (int16_t(seat) != -1)
                vehicle = Load32(seatAt);  // it may be a gun on the vehicle
        }
        if ((Load32(place + 36) & kKeeps) != 0)
            Store32(data + 372, Load32(data + 372) | 0x40000000);
        return vehicle;
    };

    uint32_t used = 0;
    for (int32_t i = 0; i < total; i = int16_t(i + 1))
    {
        const uint32_t which = isOnePlace ? wantedPlace : Call(ctx, base, squad_starting_place_pick, squadNumber, group, leftAt, takenAt);
        const int32_t number = int16_t(which);
        if (number < 0 || number >= int32_t(Load32(definition + 84)))
            continue;
        // {.., +4 name, +8 position, +24 angles, .., +36 settings, .., +48 (2 bytes) vehicle, +50 (2 bytes) seat, .., +68 (2 bytes) what
        // it comes out of}
        const uint32_t place = Load32(definition + 88) + uint32_t(number) * kPlaceSize;
        used = (used + 1) & 0xFFFF;

        // Something like a drop ship can let the character out by itself
        uint32_t source = kNone;
        if (const uint32_t name = Load16(place + 68); name != 0xFFFF)
        {
            source = Call(ctx, base, scenario_vehicle_get_object, name);
            if (isForced == 0 && source != kNone)
            {
                for (uint32_t at = 0; at < 52; at += 4)
                    Store32(appear + at, 0);
                Store16(appear + 4, squad);
                Store16(appear + 6, group);
                Store16(appear + 8, which);
                Store32(appear, kAppearFrom);
                if (True(Call(ctx, base, object_submit_action, source, appear)))
                    continue;
            }
        }
        if (allThereAt != 0)
            Store8(allThereAt, 0);
        uint32_t seat = kNone;
        const uint32_t vehicle = GetVehicle(place, seat);
        if (vehicle != kNone)
        {
            const uint32_t data = Data(ctx, vehicle);
            if ((Load32(place + 36) & kStaysOpen) != 0)
            {
                // Note it at the vehicle that carries all this
                uint32_t carrier = vehicle;
                while (Load32(Data(ctx, carrier) + 16) != kNone)
                    carrier = Load32(Data(ctx, carrier) + 16);
                const uint32_t entry = ObjectEntry(ctx, carrier);
                const uint32_t noted = (ShiftBit(Load8(entry + 3)) & kUnits) != 0 ? Load32(entry + 12) : data;
                Store32(noted + 1024, Load32(noted + 1024) | 2);
            }
            if ((Load32(squadDefinition + 32) & 32) != 0)
                Store32(data + 372, Load32(data + 372) | 4096);
        }
        if (Load16(place + 50) == kVehicleOnly)
            continue;

        // Now the character
        const uint32_t actor = Call(ctx, base, squad_place_at_start, squadNumber, group, which, source, eighth, isSilent);
        if (actor == kNone)
            continue;
        Store16(record + 44, Load16(record + 44) + 1);
        if (objective != -1)
        {
            if (task == -1)
                Call(ctx, base, actor_begin_at_place, actor, 0u, 0u);
            else
            {
                Call(ctx, base, actor_begin_first_actions, actor,
                     Load32(Load32(Load32(kScenario) + 1824) + uint32_t(objective) * 20 + 12) + uint32_t(task) * kTaskSize);
            }
        }
        if (vehicle != kNone && int16_t(seat) != -1)
        {
            const uint32_t actorRecord = TlsElement(ctx, kActors, actor, kActorSize);
            for (uint32_t at = 0; at < 52; at += 4)
                Store32(enter + at, 0);
            Store32(enter + 4, vehicle);
            Store16(enter + 8, seat);
            Store32(enter, kEnterSeat);
            Store8(enter + 10, 1);
            if (True(Call(ctx, base, object_submit_action, Load32(actorRecord + 20), enter)))
            {
                const uint32_t whole = Call(ctx, base, object_or_carrying_vehicle, vehicle);
                Store32(Data(ctx, vehicle) + 376, uint32_t(Short(actorRecord + 32)));
                Call(ctx, base, actor_set_vehicle_to_enter, actor, whole, 1u);
                ctx.f1.f64 = Real(kZero);
                Call(ctx, base, actor_set_vehicle_seat, actor, vehicle, seat, 0u, 1u);
            }
        }
        Call(ctx, base, squad_member_begin_script, actor, squadNumber, group, which);
    }

    // Put the new vehicles on the squad's list
    while (lastVehicle != kNone)
    {
        const uint32_t vehicle = lastVehicle, data = Data(ctx, vehicle);
        lastVehicle = Load32(data + 1284);
        Store32(data + 1284, Load32(record + 116));
        Store32(record + 116, vehicle);
    }
    return used;
})

// Lets a character dodge to one side when an enemy sees it, unless the enemy is behind it.
//   In:  r3 the character
//   Out: r3 = 1 when it does, else 0
// (name unconfirmed)
H3_REPLACE_INT(8254FA38, actor_evade_from_enemy, {
    constexpr uint32_t kLeastCosine = 0x82022DB8;  // 0.4: left, right, front, back
    enum State : uint32_t { kClimbs = 4, kFlies = 7, kCrouches = 8 };                    // of a unit
    const uint32_t actor = ctx.r3.u32, record = TlsElement(ctx, kActors, actor, kActorSize);
    GuestFrame frame(ctx, base, 96);
    const uint32_t extraAt = frame.Address(0), whichAt = frame.Address(2), flat = frame.Address(16), toEnemy = frame.Address(32);
    if (Load32(record + 904) != kNone || True(Call(ctx, base, actor_unit_is_busy, actor)))
        return 0;
    const uint32_t enemy = Load32(record + 1196), unit = Load32(record + 20);
    if (enemy == kNone || Load8(record + 896) != 0 || unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit), place = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, enemy, 60));
    const double x = Single(Real(place + 4) - Real(record + 856)), y = Single(Real(place + 8) - Real(record + 860));
    const double z = Single(Real(place + 12) - Real(record + 864));
    StoreFloat(toEnemy, x);
    StoreFloat(toEnemy + 4, y);
    StoreFloat(toEnemy + 8, z);
    const auto State = [&] { return Load32(data + uint32_t(Short(data + 358))); };
    if (State() == kClimbs)
        Copy(flat, toEnemy, 12);
    else
    {
        // Only the part of the direction that lies on the ground: up x direction x up
        const double upX = Real(data + 108), upY = Real(data + 112), upZ = Real(data + 116);
        const double sideX = Single(upY * z - Single(upZ * y)), sideY = Single(upZ * x - Single(z * upX)), sideZ = Single(y * upX - Single(upY * x));
        StoreFloat(flat, Single(upZ * sideY - Single(upY * sideZ)));
        StoreFloat(flat + 4, Single(sideZ * upX - Single(upZ * sideX)));
        StoreFloat(flat + 8, Single(upY * sideX - Single(sideY * upX)));
    }
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, flat);
    Call(ctx, base, vector3d_normalize, toEnemy);
    const bool isFree = State() == kFlies || State() == kCrouches;
    if (!isFree)
    {

                   const double part = Single(Real(record + 948) * Real(flat + 8) + Single(Real(record + 944) * Real(flat + 4)));
        const double cosine = Single(Real(record + 940) * Real(flat) + part);
        if (!(cosine > Real(kLeastCosine)))
            return 0;
    }
    Store16(whichAt, isFree ? 5 : 4);
    ctx.f1.f64 = Real(kZero);
    ctx.r8.u64 = extraAt;
    if (!True(Call(ctx, base, actor_find_way_to_dodge, actor, toEnemy, flat, whichAt)))
        return 0;
    return Call(ctx, base, actor_make_gesture, actor, names::kEvadeLeft + uint32_t(Short(whichAt)), 0u, flat);
})

// Tells how important something is as a target for a clump of characters: by what it is, who sits in it, how far away it is, and how well
// it is known.
//   In:  r3 object: what it is about
//        r4: the clump
//        r5 which: the target as the clump knows it, or -1
//        r6 out: where to put what was found {(2 bytes) why, +4 the object, +8 how important, +12 the target}, or 0
//        r7 least: the least importance for some reasons
//   Out: f1 = how important, 0 for not at all
// (name unconfirmed)
H3_REPLACE_FLOAT(82556108, clump_rate_target, {
    constexpr uint32_t kLookedSize = 16392;
    constexpr uint32_t kHighest = 0x820397E4, kPlayer = 0x820397E8, kTwo = 0x820242D8, kThree = 0x820242D4, kUsualSize = 0x82022850;
    constexpr uint32_t kSizeStep = 0x82022DBC, kSizePower = 0x8200097C, kSmall = 0x82022838, kSmallValue = 0x82058828;
    constexpr uint32_t kRest = 0x82058824, kPart = 0x820265BC;
    enum Type : uint32_t { kBiped = 0, kVehicle = 1, kEquipment = 3, kProjectile = 5, kCreature = 11, kGiant = 12 };
    enum Reason : uint32_t { kEnemy = 1, kFriend = 2, kThing = 3, kEmptyVehicle = 4, kDeadEnemy = 6, kDeadFriend = 7 };
    const uint32_t object = ctx.r3.u32, which = ctx.r5.u32, out = ctx.r6.u32;
    const uint32_t clump = TlsElement(ctx, kActorSquads, ctx.r4.u32, 264);
    const int32_t least = int32_t(ctx.r7.u32);
    GuestFrame frame(ctx, base, 176);
    const uint32_t cursor = frame.Address(0);  // also the object's place
    const double nothing = Real(kZero), one = Real(kOne), three = Real(kThree);
    double value = nothing;
    uint32_t reason = 0;
    bool isUnknownKind = false, isSure = false;  // sure: nothing makes it less important

    // Each search looks at everything only once
    const auto Table = [&] { return kObjectSearches + (TlsSlot(ctx, tls::kThreadIndex) - 1) * kLookedSize; };
    const auto NoteLooked = [&](uint32_t what) {
        const uint32_t table = Table();
        Store32(table + ((what & 0xFFFF) + 2) * 4, Load32(table + 4));
    };
    const uint32_t target = which != kNone ? TlsElement(ctx, kTargets, which, 196) : 0;

    // What it is. Gives false when it can't be a target at all
    const auto RateKind = [&](uint32_t data) {
        // Some are at least as important as the caller says, others only if they matter at all
        const auto RaiseToLeast = [&] {
            if (value < Single(double(least)))
            {
                value = Single(double(least));
                isSure = true;
            }
        };
        const auto RaiseIfAny = [&] {
            if (!(value < Real(kPlayer)))  // "Not a number" (NaN) has to go the same way here as on the console
                isSure = true;
            else if (value > nothing)
                RaiseToLeast();
        };
        const auto IsEnemy = [&](uint32_t team) {
            const uint32_t ours = uint32_t(Short(clump + 18));
            return team != ours && True(Call(ctx, base, teams_are_enemies, team, ours));
        };
        uint32_t type = Load8(data + 154);
        if (type == kGiant || (type == kVehicle && Load32(data + 364) != kNone))
            type = kBiped;
        switch (type)
        {
            case kBiped:
            {
                bool isPlayer = false;
                const bool isDead = (Load32(data + 276) >> 2 & 1) != 0;
                uint32_t team;
                if (const uint32_t actor = Load32(data + 364); actor != kNone)
                    team = uint32_t(Short(TlsElement(ctx, kActors, actor, kActorSize) + 32));
                else if (const uint32_t player = Load32(data + 380); player != kNone)
                {
                    isPlayer = true;
                    team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
                }
                else
                    team = Load32(data + 376);
                const bool isEnemy = IsEnemy(team);
                if (isDead)
                {
                    value = one;
                    if (isEnemy)
                    {
                        reason = kDeadEnemy;
                        RaiseToLeast();
                        return;
                    }
                    if (Short(clump + 60) <= 1)
                        value = three;
                    reason = kDeadFriend;
                }
                else
                {
                    if (isEnemy)
                        value = three;
                    reason = isEnemy ? kEnemy : kFriend;
                    if (isPlayer)
                    {
                        value = Real(kPlayer);
                        isSure = true;
                        return;
                    }
                }
                RaiseIfAny();
                return;
            }
            case kVehicle:
                // An empty vehicle, unless another one carries it
                value = Call(ctx, base, object_or_carrying_vehicle, object) == object ? one : nothing;
                reason = kEmptyVehicle;
                RaiseIfAny();
                return;
            case kCreature:
            {
                if (Load32(data + 368) != 0)
                    return;
                const uint32_t member = data + uint32_t(Short(data + 374));
                const bool isEnemy = True(Call(ctx, base, teams_are_enemies, uint32_t(Short(data + 366)), uint32_t(Short(clump + 18))));
                value = isEnemy ? three : nothing;
                reason = isEnemy ? kEnemy : kFriend;
                if (const uint32_t swarm = Load32(member + 8); swarm != kNone)
                {
                    // One stands for its whole swarm
                    Store32(cursor + 4, kNone);
                    Store32(cursor, Load32(TlsElement(ctx, tls::kSwarms, swarm, 52) + 24));
                    while (Call(ctx, base, creature_second_list_iterator_next, cursor) != 0)
                        NoteLooked(Load32(cursor + 4));
                }
                RaiseIfAny();
                return;
            }
            case kProjectile:
                // Only what is dangerous near it, and doesn't stick to something
                if (!(Real(TagOf(Load32(data)) + 264) > nothing))
                    return;
                if (Load32(data + 16) != kNone && (Load32(data + 352) & 32) == 0)
                    return;
                value = three;
                reason = kThing;
                RaiseToLeast();
                return;
            case kEquipment:
                // The same for things such as mines
                if (!(Real(TagOf(Load32(data)) + 440) > nothing))
                    return;
                value = three;
                reason = kThing;
                RaiseToLeast();
                return;
            default: isUnknownKind = true; return;
        }
    };

    const auto Rate = [&] {
        const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        if (data == 0)
            return;
        // Who wants to know the details looks at everything only once in a search
        if (out != 0)
        {
            const uint32_t table = Table(), place = table + ((object & 0xFFFF) + 2) * 4, before = Load32(place), search = Load32(table + 4);
            Store32(place, search);
            if (before == search)
                return;
        }
        if (target != 0)
            isSure = int32_t(Load32(target + 24)) > int32_t(Load32(TlsSlot(ctx, kGameTime) + 12));
        // How far away is it from the middle of the clump?
        Call(ctx, base, object_get_origin, object, cursor);
        const double y = Single(Real(cursor + 4) - Real(clump + 8)), z = Single(Real(cursor + 8) - Real(clump + 12)),
            x = Single(Real(cursor) - Real(clump + 4));
        const double squared = Single(x * x + Single(z * z + Single(y * y))), reach = Real(clump + 68);
        if (target == 0 && !(squared < Single(reach * reach)))
            return;
        RateKind(data);
        if (isSure || !(value > nothing))
            return;

        // Things far away matter less, but that counts less for somebody who is seen right now
        bool isSeen = false;
        if (target != 0)
        {
            isSeen = Short(target + 4) >= 1;
            for (uint32_t prop = Load32(target + 32); !isSeen && prop != kNone;)
            {
                const uint32_t each = TlsElement(ctx, kProps, prop, 60);
                isSeen = int8_t(Load8(each + 28)) >= 1;
                prop = Load32(each + 44);
            }
        }
        const double far = isSeen ? Single(reach * Real(kTwo)) : reach;
        value = -Single(Single(Single(std::sqrt(squared)) / far) * three - value);
        if (!(value > nothing))
            value = nothing;
    };
    Rate();
    // What the clump knows of it raises the number. 6 is the most
    if (!isSure)
    {
        if (target != 0)
            value = Single(Single(Real(target + 16) / Real(clump + 52)) * three + value);
        if (value > nothing)
        {
            if (value >= Real(kHighest))
                value = Real(kHighest);
        }
        else
            value = nothing;
    }

    // The larger the clump's fight already is, the less a new one matters
    double factor = one;
    if (const double size = Real(clump + 20); !(size < Real(kUsualSize)))
    {
        ctx.f2.f64 = Single(Single(size - Real(kUsualSize)) * Real(kSizeStep) + one);
        ctx.f1.f64 = Single(value * Real(kSizePower));
        Call(ctx, base, game_pow);
        factor = Single(ctx.f1.f64);
    }
    double result = Single(factor * value);
    if (value > Real(kSmall) && !(result > Real(kSmall)))
        result = Real(kSmallValue);
    if (target != 0)
    {
        if (const double before = Real(target + 12); result < before)
            result = Single(before * Real(kPart) + Single(result * Real(kRest)));  // it goes down only slowly
    }
    // Tell the details
    if (out == 0)
        return result;
    StoreFloat(out + 8, isUnknownKind ? nothing : result);
    Store16(out, isUnknownKind ? 0 : reason);
    Store32(out + 12, isUnknownKind ? kNone : which);
    Store32(out + 4, isUnknownKind ? kNone : object);
    return result;
})

// Compares how strong the two sides of a fight are, as one clump of characters sees it.
//   In:  r3: the clump
//   Out: r3 = 0 when the enemies have less than 80 percent of the friends' strength, 2 when they have more, 1 when there are none
// (name unconfirmed)
H3_REPLACE_INT(82557F90, clump_compare_strength, {
    constexpr uint32_t kPlayerTeam = 1, kMuch = 0x82022510;
    enum Result : uint32_t { kWeWin = 0, kNobody = 1, kTheyMayWin = 2 };
    // {.., +16 (2 bytes) strength, +18 (2 bytes) team, .., +36 (byte) fights, ..}
    const uint32_t ours = TlsElement(ctx, kActorSquads, ctx.r3.u32, 264);
    GuestFrame frame(ctx, base, 112);
    const uint32_t found = frame.Address(16), cursor = frame.Address(20);
    // There are two sides in the campaign: those who help the players, and all others
    const auto IsAgainstPlayer = [&](uint32_t clump) {
        const uint32_t team = uint32_t(Short(clump + 18));
        return team != kPlayerTeam && !True(Call(ctx, base, teams_are_allied, team, kPlayerTeam));
    };
    // Add up over all clumps of the same side that fight: their own strength, and that of the enemies that they know
    const bool side = IsAgainstPlayer(ours);
    double friends = Real(kZero), enemies = Real(kZero);
    const auto IsOn = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };
    if (IsOn())
    {
        Store32(cursor, TlsSlot(ctx, kActorSquads));
        Store32(cursor + 8, kNone);
        Store32(cursor + 4, kNone);
    }
    while (IsOn())
    {
        const uint32_t clump = Call(ctx, base, data_iterator_next, cursor);
        Store32(found, clump);
        Store32(found + 16, Load32(cursor + 4));
        if (clump == 0)
            break;
        if (Load8(clump + 36) == 0 || IsAgainstPlayer(clump) != side)
            continue;
        friends = Single(ToReal(Short(clump + 16)) + friends);
        enemies = Single(ToReal(Short(clump + 82)) + enemies);
    }
    // Who is stronger?
    if (enemies == Real(kZero))
        return kNobody;
    return enemies < Single(friends * Real(kMuch)) ? kWeWin : kTheyMayWin;
})

// Adds a place behind a moving object to its list of cover, if there is none with that number yet.
//   In:  r3: the moving cover
//        r4: the number, 0 to 31 (2 bytes)
//        r5 kind: what kind of cover (2 bytes)
//        r6 the place, 16 bytes
//        r7 sector: the sector it belongs to
//        r8 direction: which way it faces, or 0
//   Out: r3 = 1, or 0 when there is no ground there
// (name unconfirmed)
H3_REPLACE_INT(82559CC8, moving_cover_add_place, {
    constexpr uint32_t kCoverSize = 1412, kEntrySize = 40, kCount = 32, kAbove = 0x82022838;
    enum Setting : uint32_t { kFromObject = 64, kStands = 144 };
    const uint32_t cover = TlsElement(ctx, tls::kDynamicFiringPoints, ctx.r3.u32, kCoverSize), kind = ctx.r5.u32, place = ctx.r6.u32,
        sector = ctx.r7.u32;
    const uint32_t direction = ctx.r8.u32;
    const int32_t number = int16_t(ctx.r4.u32);
    if (number < 0 || number >= int32_t(kCount))
        return 0;
    const uint32_t used = cover + 64, bit = 1u << number;
    // It is there already
    if ((Load32(used) & bit) != 0)
        return 1;
    GuestFrame frame(ctx, base, 112);
    const uint32_t point = frame.Address(8);
    // {place, +16 (2 bytes) settings, +18, +20, +22 (2 bytes) which BSP, +24 sector, +28 angles}
    const uint32_t entry = cover + 68 + uint32_t(number) * kEntrySize;
    Call(ctx, base, ai_point_get_world_position, place, point);
    StoreFloat(point + 8, Single(Real(point + 8) + Real(kAbove)));
    const uint32_t ground = Call(ctx, base, place_get_cluster_reference, SignedHalf(sector >> 16), point);
    if ((ground >> 8 & 0xFF) == 0xFF)
        return 0;
    // Write it down
    Store16(entry + 22, ground & 0xFF);
    Store32(used, Load32(used) | bit);
    Store32(entry + 24, sector);
    Copy(entry, place, 16);
    Store16(entry + 16, 0);
    Store16(entry + 18, 0);
    Store16(entry + 20, 0xFFFF);
    if (direction == 0)
    {
        Copy(entry + 28, kZero, 4);
        Copy(entry + 32, kZero, 4);
    }
    else
        Call(ctx, base, vector3d_to_angles, entry + 28, direction);
    // Kinds 1 to 3 are places where one can stand
    Store16(entry + 16, Load16(entry + 16) | (uint32_t(int16_t(kind) - 1) <= 2 ? kFromObject | kStands : kFromObject));
    Store16(cover + (uint32_t(number) + 674) * 2, kind);
    return 1;
})
