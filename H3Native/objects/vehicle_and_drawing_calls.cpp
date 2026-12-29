// Medium-sized functions from many places: vehicles and who sits in them, what AI characters do in a fight, new decals and
// particle emitters, what the renderer is told, and how a trigger is pulled.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/string_names.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_menus.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82084AF0, game_is_interrupted);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C990, teams_are_friendly);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820CD8D0, zone_pair_differs);
H3_GAME_FUNCTION(820E9298, animation_update_walking_rate);
H3_GAME_FUNCTION(820E95C8, animation_overlay_step);
H3_GAME_FUNCTION(820ED738, object_play_animation);
H3_GAME_FUNCTION(820F0608, real_approach);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(82142B98, effect_parameters_set_real_source);
H3_GAME_FUNCTION(82142CD8, effect_parameters_refresh);
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(821806B8, lens_flare_find);
H3_GAME_FUNCTION(8219D448, point2d_is_near_line);
H3_GAME_FUNCTION(821E1EC0, game_or_film_position_get);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(82223240, player_get_team);
H3_GAME_FUNCTION(822308C8, decal_sprite_randomize);
H3_GAME_FUNCTION(8228E7A8, animation_find);
H3_GAME_FUNCTION(82327AB0, unit_find_driver_seat);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(82353DB8, animation_advance);
H3_GAME_FUNCTION(8245C0B0, point_table_insert);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(8251C5C8, actor_get_velocity);
H3_GAME_FUNCTION(8252F338, behavior_vehicle_ram_wants);
H3_GAME_FUNCTION(8252F9E0, actor_sees_target_facing);
H3_GAME_FUNCTION(8252FAF8, actor_vehicle_lead_get);
H3_GAME_FUNCTION(82551F78, ai_heap_sift_up);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::LookAt;
    namespace wishes = h3::native::ai::wishes;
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

    // More slots of the thread's own storage

    constexpr uint32_t kByteScale = 0x82000A2C;  // 255: makes 0..1 to a color's 0..255

    // Which team is a character on? In the campaign that is in its own data; in multiplayer it is its player's team
    uint32_t TeamOf(PPCContext& ctx, uint8_t* base, uint32_t unit)
    {
        const uint32_t mode = Load32(objects::TlsSlot(ctx, kGame) + 16), data = Data(ctx, unit);
        if (mode == 1)
            return Load32(data + 376);
        const uint32_t player = Load32(data + 380);
        if (mode != 2 || player == kNone)
            return kNone;
        return Call(ctx, base, player_get_team, player);
    }

    // Makes a direction in the plane one unit long, unless it is almost nothing
    void Normalize2(double& x, double& y)
    {
        double length = Single(std::sqrt(Single(y * y + Single(x * x))));
        if (std::fabs(length) < Real(kAlmostNothing))
            return;
        double scale = Single(Real(kOne) / length);
        x = Single(scale * x);
        y = Single(scale * y);
    }

    // Counts how fast something changes from off to on and back. Remembers in one bit whether it is on, and sets another bit
    // when it was just switched on, or just switched off
    void NoteButtonChange(uint32_t changes, uint32_t held, bool now, bool before, uint32_t onBit, uint32_t offBit, uint32_t heldBit)
    {
        Store16(changes, now && !before ? Load16(changes) | onBit : Load16(changes) & ~onBit);
        Store16(changes, !now && before ? Load16(changes) | offBit : Load16(changes) & ~offBit);
        Store16(held, now ? Load16(held) | heldBit : Load16(held) & ~heldBit);
    }
}

// Makes a new particle emitter: the thing that lets particles out.
//   In:  r3 which view it is for; r4 the effect that it belongs to; r5 which emitter in the effect's tag; r6 its random seed
//   Out: r3 its handle, or -1 when this view has used up its emitters
// (name unconfirmed)
H3_REPLACE_INT(822B5308, particle_emitter_new, {
    const uint32_t view = ctx.r3.u32 & 0xFF, effect = ctx.r4.u32, which = ctx.r5.u32, seed = ctx.r6.u32;
    constexpr uint32_t kMade = 0x8319A440;  // the last: one byte per view, 1 = there was room
    ppc::FlushModeOff flushModeOff(ctx);
    // May this view have one more?
    const uint32_t emitters = objects::TlsSlot(ctx, tls::kContrailsSecond);
    const uint32_t limit = Load32(Load32(Load32(kEffectLimits) + 4) + 232) + view * 16;
    if (Load32(emitters + 60) + 1 > Load32(limit + 12))
    {
        Store8(kMade + view, 0);
        return kNone;
    }
    // Make it, and note whose it is
    const uint32_t handle = Call(ctx, base, datum_new, emitters);
    const uint32_t emitter = TlsElement(ctx, tls::kContrailsSecond, handle, 76);
    Store32(emitter + 20, effect);
    Store32(emitter + 16, which);
    Store32(emitter + 4, kNone);
    Store32(emitter + 12, kNone);
    // It also needs a list for its particles, which is empty at first and points back to the emitter
    const uint32_t list = Call(ctx, base, datum_new, objects::TlsSlot(ctx, tls::kContrailGpu));
    const uint32_t group = TlsElement(ctx, tls::kContrailGpu, list, 16);
    Store16(group + 12, 0);
    Store16(group + 14, 0);
    Store32(group + 4, handle);
    Store32(group + 8, kNone);
    Store32(emitter + 8, list);
    // From the effect to its place, to the tag that describes the emitter (620 bytes each)
    const uint32_t owner = Load32(TlsElement(ctx, tls::kContrails, Load32(emitter + 20), 96) + 8);
    const uint32_t tag = Load32(TlsElement(ctx, tls::kContrailSystems, owner, 48) + 16);
    const uint32_t definition = Load32(TagData(tag) + 4) + Load32(emitter + 16) * 620;
    Store32(emitter + 24, 0);
    Store32(emitter + 28, seed);
    // Two random numbers from its own seed
    for (uint32_t i = 0; i < 8; i += 4)
        StoreFloat(emitter + 32 + i, NextRandomUnit(emitter + 28));
    StoreFloat(emitter + 40, Real(kZero));
    StoreFloat(emitter + 56, Real(kZero));
    Copy(emitter + 44, kZeroVector, 12);
    // Bits 3 and 4 of the settings: begin at a random time instead of at 0
    const uint32_t flags = Load16(definition + 300);
    StoreFloat(emitter + 68, (flags >> 3 & 1) != 0 ? Real(emitter + 32) : Real(kZero));
    StoreFloat(emitter + 72, (flags >> 4 & 1) != 0 ? Real(emitter + 36) : Real(kZero));
    Store32(emitter + 60, kNone);
    Store32(emitter + 64, kNone);
    Store8(kMade + view, 1);
    return handle;
})

// Puts the place where a character stands into a search for a way, as the first place to go on from.
//   In:  r3 the search: +12 the place {x, y, z, ..}, +28 the piece of floor {which part of the level, which piece}, +80 the
//        goal, +116 whether there is one, +178 how many places were looked at, +180 those places (68 bytes each), and further
//        behind the "heap", which always has the place with the least cost on top
//   Out: r3 = 1 when the search can begin, 0 when it is of no use
// (name unconfirmed)
H3_REPLACE_INT(825510C0, path_search_add_start, {
    const uint32_t search = ctx.r3.u32, floor = search + 28;
    ppc::FlushModeOff flushModeOff(ctx);
    // The place has to be on a piece of floor that exists, and the way may not be endless or nothing
    if (!True(Call(ctx, base, pathfinding_sector_reference_valid, floor)) || !(Real(search + 20) > Real(0x82000944)))
        return 0;
    // How far is it to the goal in a straight line? The way can't be shorter than that. 0 when it isn't known
    double distance = Real(kZero);
    int32_t cost = 0;
    if (Load8(search + 116) != 0)
    {
        Call(ctx, base, ai_point_distance_squared, search + 12, search + 80);
        distance = Single(std::sqrt(ctx.f1.f64));
        cost = objects::TruncateToInt32(Single(distance * Real(0x82022850)));
        // Too far away for the 16 bits that a cost has
        if (cost >= 32767)
            return 0;
        // In another zone of the level the straight line says nothing
        if (True(Call(ctx, base, zone_pair_differs, uint32_t(Load16(search + 24)), uint32_t(Load16(search + 92)))))
            return 0;
    }
    // What the level says about this piece of floor
    const uint32_t part = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(floor)));
    const uint32_t info = Load32(part + 4) + uint32_t(Short(floor + 2)) * 8;
    // Add the place to the list
    const uint32_t index = Load16(search + 178);
    const uint32_t place = search + 180 + uint32_t(int32_t(int16_t(index))) * 68;
    Store16(search + 178, index + 1);
    Store16(place + 2, 0xFFFF);  // it has none before it
    Store16(place + 4, 0xFFFF);
    Store16(place + 6, 0xFFFF);
    Copy(place + 8, floor, 4);
    Copy(place + 24, search + 12, 16);
    StoreFloat(place + 40, Real(kZero));  // the way so far
    StoreFloat(place + 48, Real(kZero));
    Store16(place + 60, uint32_t(cost));
    StoreFloat(place + 44, Real(kLargest));
    Store16(place + 62, 0);
    StoreFloat(place + 52, Real(kZero));
    StoreFloat(place + 56, distance);  // the way that is left at least
    Store8(place + 12, Load16(info) >> 12 & 1);
    Store8(place + 13, (Load16(info) & 0x3E0) != 0);
    Store16(place + 16, 0xFFFF);
    Store32(place + 20, kNone);
    // With a goal: this is also the nearest place to it so far
    if (Load8(search + 116) != 0)
    {
        StoreFloat(search + 152, distance);
        StoreFloat(search + 156, distance);
        Store16(search + 148, index);
        Copy(search + 160, search + 12, 16);
    }
    // Pieces of floor that were visited are found again through a table; note this one there
    Store16(search + 0x240BA + ((uint32_t(Load16(place + 10)) << 4) & 0x3FF0), index);
    // And onto the heap {which place, its cost}, if that has room
    const uint32_t waiting = search + 0x220B4, last = Load16(waiting);
    if (int16_t(last) >= 2048)
        return 1;
    Store16(waiting, last + 1);
    const uint32_t entry = search + uint32_t(int32_t(int16_t(last))) * 4;
    Store16(entry + 0x220B6, index);
    Store16(entry + 0x220B8, uint32_t(cost));
    Call(ctx, base, ai_heap_sift_up, search, last);
    return 1;
})

// Is a player on foot close to a vehicle that is moving?
//   In:  r3 where to put that vehicle
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82354410, players_are_near_moving_vehicle, {
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);  // +0 a velocity, +4 the walk through the players, +16 the search through the vehicles
    // Collect the bodies of all players that aren't in or on something else
    uint32_t bodies[16];
    double places[16][3];
    uint32_t count = 0;
    BeginTableSearch(frame.Address(4), objects::TlsSlot(ctx, kPlayers));
    for (uint32_t player; (player = Call(ctx, base, data_iterator_next, frame.Address(4))) != 0 && count < 16;)
    {
        const uint32_t body = Load32(player + 40);
        if (body == kNone || Load32(Data(ctx, body) + 16) != kNone)
            continue;
        bodies[count] = body;
        for (uint32_t axis = 0; axis < 3; ++axis)
            places[count][axis] = Real(Data(ctx, body) + 32 + axis * 4);
        ++count;
    }
    if (count == 0)
        return 0;
    // Type 1 is a vehicle
    const uint32_t search = frame.Address(16);
    BeginObjectSearch(search, 1 << 1);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t data = Load32(search);
        // Bit 9: a kind that doesn't count
        if ((Load32(TagData(Load32(data)) + 780) >> 9 & 1) != 0)
            continue;
        const uint32_t vehicle = Load32(search + 20);
        for (uint32_t i = 0; i < count; ++i)
        {
            Call(ctx, base, object_get_velocities, vehicle, frame.Address(0), 0u);
            // Not the vehicle that the player has got into meanwhile
            if (Load32(Data(ctx, bodies[i]) + 16) == vehicle)
                continue;
            double y = Single(Real(data + 36) - places[i][1]), z = Single(Real(data + 40) - places[i][2]);
            double x = Single(Real(data + 32) - places[i][0]);
            double distance = Single(x * x + Single(z * z + Single(y * y)));
            if (!(distance < Real(0x82022BA4)))
                continue;
            // Close enough. Does it move?
            double vx = Real(frame.Address(0)), vy = Real(frame.Address(4)), vz = Real(frame.Address(8));
            double speed = Single(vx * vx + Single(vy * vy + Single(vz * vz)));
            if (!(speed < Real(kOne)))
            {
                Store32(out, vehicle);
                return 1;
            }
        }
    }
    return 0;
})

// Moves the animations of a vehicle that show how it turns, drives and floats, on top of its other ones.
//   In:  r3 state: +20, +24, +28 which animations, +44, +48, +52 how far each is; r4 the vehicle; r6 passed on; r7 where to
//        put the result; r8 whether to look the animations up again
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82370C30, vehicle_overlay_animations_play, {
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, passed = ctx.r6.u32, target = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, vehicle), animation = data + uint32_t(Short(data + 336));
    // The vehicle's own tag, and through its model the tag with the skeleton
    const uint32_t tag = TagData(Load32(data));
    const uint32_t speeds = Load32(tag + 800), skeleton = TagData(Load32(TagData(Load32(tag + 64)) + 12));
    uint32_t result = state;
    GuestFrame frame(ctx, base, 96);
    if ((ctx.r8.u32 & 0xFF) != 0)
    {
        // Find the three animations by their names, for how the vehicle stands now
        constexpr uint32_t kCurrent = names::kCurrent, kNames[3] = {names::kGroundSpeed, names::kGroundSpeedRear, names::kSteering};
        for (uint32_t i = 0; i < 3; ++i)
        {
            result = Call(ctx, base, animation_find, frame.Address(0), animation, kCurrent, kCurrent, kNames[i]);
            Store16(state + 20 + i * 4, Load16(result));
            Store16(state + 22 + i * 4, Load16(result + 2));
        }
    }
    for (uint32_t i = 0; i < 3; ++i)
    {
        // Is there such an animation, and can it start?
        if (Load16(state + 22 + i * 4) >= 0x8000)
            continue;
        result = Call(ctx, base, object_play_animation, animation, target, Load32(state + 20 + i * 4), 0u);
        if (!True(result))
            continue;
        // How far to move it on: the first two are measured in parts of the vehicle's full speed
        double part = Real(state + 44 + i * 4);
        if (i < 2)
        {
            double full = Real(speeds + 56);
            part = full > Real(kZero) ? Single(part / full) : Real(kZero);
        }
        ctx.f1.f64 = part;
        ctx.f2.f64 = Real(kZero);
        ctx.f3.f64 = Real(kOne);
        ctx.r9.u64 = passed;  // the 7th place, because each float takes one too
        result = Call(ctx, base, animation_advance, vehicle, skeleton, target);
    }
    return result;
})

// Notes that one of a group of AI characters has finished its part of a common order. When all have, the order is deleted.
//   In:  r4 the member: +36 the order, +42 its place in the order
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(825592F0, ai_order_member_done, {
    const uint32_t member = ctx.r4.u32, handle = Load32(member + 36), order = TlsElement(ctx, tls::kJointStates, handle, 204);
    // In the first kind each member has an entry of 12 bytes {.., +4 who, +8 done}
    if (Load32(order + 132) == 1)
    {
        Store32(order + uint32_t(Short(member + 42)) * 12 + 4, kNone);
        Store16(order + uint32_t(Short(member + 42)) * 12 + 8, 1);
    }
    // How many are left?
    const int32_t left = int16_t(Load16(order + 126) - 1);
    Store16(order + 126, uint32_t(left));
    if (left > 0)
        return ctx.r3.u32;

    // Frees an entry of 16 bytes that names this order: {part of the order, .., +4, +8 the order, +12}
    auto clear = [](uint32_t entry) {
        Store16(entry, 0xFFFF);
        Store32(entry + 12, 0);
        Store32(entry + 8, kNone);
        Store16(entry + 2, 0xFFFF);
        Store32(entry + 4, 0);
    };
    const uint32_t kind = Load32(order + 132);
    if (kind == 1)
    {
        // Every member that wasn't done forgets the order; a character remembers up to 4
        for (uint32_t i = 0; i < 10; ++i)
        {
            const uint32_t who = Load32(order + i * 12 + 4);
            if (who == kNone || Load16(order + i * 12 + 8) != 0)
                continue;
            const uint32_t actors = objects::TlsSlot(ctx, kActors);
            if (Call(ctx, base, datum_try_and_get, actors, who) == 0)
                continue;
            const uint32_t remembered = Element(actors, who, 2700) + 648;
            for (uint32_t j = 0; j < 4; ++j)
            {
                if (Load16(remembered + j * 16) == 0xFFFF || Load32(remembered + j * 16 + 8) != Load32(member + 36))
                    continue;
                clear(remembered + j * 16);
                break;
            }
        }
    }
    else if (kind == 2 && Load32(order + 136) != kNone)
    {
        // The whole squad forgets it; a squad remembers up to 10
        const uint32_t remembered = TlsElement(ctx, kActorSquads, Load32(order + 136), 264) + 104;
        for (uint32_t i = 0; i < 10; ++i)
        {
            if (Load16(remembered + i * 16) == 0xFFFF || Load32(remembered + i * 16 + 8) != handle || handle == kNone)
                continue;
            clear(remembered + i * 16);
            break;
        }
    }
    return Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kJointStates), handle);
})

// One tick of an AI character that stands and shoots: may it still wait, does it turn to somebody else, how does it aim?
//   In:  r3 character; r4 state of this behavior: +36, +38 ticks to wait, +41, +42, +43 yes or no
//   Out: r3 is what the last function left
// (name from the game's own list of behaviors: "fight")
H3_REPLACE_INT(82533E68, behavior_fight_act, {
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = handle;
    GuestFrame frame(ctx, base, 96);  // the original has one too; what it returns can depend on where that is
    // The first wait: when it is over, forget where to go
    if (Short(state + 38) > 0)
    {
        const int32_t left = int16_t(Load16(state + 38) - 1);
        Store16(state + 38, uint32_t(left));
        if (left == 0 && Load8(actor + 822) != 0 && Load8(actor + 825) == 0)
        {
            Store8(actor + 1836, 0);
            Store32(actor + 1892, kNone);
            Store16(actor + 1896, 0);
            Store16(actor + 2012, 0);
            Store16(actor + 2014, 0);
            Store16(actor + 1828, 0);
            result = Call(ctx, base, destination_initialize, actor + 1724);
        }
    }
    // The second wait, while its way is blocked (2) or it was told to
    if (Load16(actor + 1828) == 2 || Load8(state + 42) != 0)
    {
        const int32_t left = Short(state + 36);
        if (left > 0)
            Store16(state + 36, uint32_t(left - 1));
        else if (True(result = Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), 1u)))
        {
            // It is over, and this is an enemy of the player: go on, or remember the target as one that can't be reached
            if (Load8(state + 42) != 0)
                Store8(state + 42, 0);
            else if (Load32(actor + 1488) != Load32(0x8272D274) && Load8(actor + 1444) == 0)
                result = Call(ctx, base, actor_recent_value_add, handle, Load32(actor + 1488), 0u);
            Store8(state + 43, 0);
        }
    }
    // Nobody to shoot at: just look around
    if (Load32(actor + 1196) == kNone)
    {
        Store8(actor + 1627, 1);
        return result;
    }
    const int32_t seen = int32_t(Load32(actor + 1212));
    // Look and aim at the target
    LookAt(actor, wishes::kAims, wishes::kEnemy);
    Store8(actor + 1663, 1);
    // One second in ticks
    const double second = Single(double(Short(objects::TlsSlot(ctx, kGameTime) + 4)));
    if (seen < objects::TruncateToInt32(Single(second + Real(kHalf))))
    {
        // Seen for less than that: it is surprised
        Store8(actor + 1636, 1);
        Store32(actor + 1516, 2);
        Store16(actor + 1512, 4);
    }
    else
    {
        // Is it on a way that is still long?
        constexpr uint32_t kLongWay = 0x820242D8;  // 2.0
        bool far = false;
        if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1)
        {
            result = Call(ctx, base, actor_path_get_length, handle, kNone);
            far = !(ctx.f1.f64 < Real(kLongWay));
        }
        if (!far)
        {
            Store32(actor + 1516, 2);
            Store16(actor + 1512, 4);
        }
        if (Load8(actor + 825) != 0)
            Store8(actor + 1623, 1);
    }
    // Bit 0: it can shoot now
    if ((Load32(actor + 1720) & 1) != 0)
        Store8(state + 41, 0);
    Store8(actor + 1627, 1);
    return result;
})

// Tells the renderer about a lens flare (the glow around a light) that has to be drawn. It keeps up to 256, found again by
// what they belong to, so that a flare can fade in and out.
//   In:  r3 its tag; r4 the object; r5 and r6 which marker and which part of it; f1 how faint, f2 how bright, f3 passed on;
//        r7 position; r8 direction; r9 color {red, green, blue}; on the stack: 1 = always visible, and one more number
//   Out: r3 its number in the table, or -1 when that is full
// (name unconfirmed)
H3_REPLACE_INT(8245AA78, lens_flare_submit, {
    const uint32_t tag = ctx.r3.u32, object = ctx.r4.u32, marker = ctx.r5.u32, part = ctx.r6.u32 & 0xFFFF;
    const uint32_t position = ctx.r7.u32, direction = ctx.r8.u32, color = ctx.r9.u32;
    const uint32_t always = Load8(ctx.r1.u32 + 103), extra = Load32(ctx.r1.u32 + 108);
    ppc::FlushModeOff flushModeOff(ctx);
    const double faint = ctx.f1.f64, third = ctx.f3.f64;
    double bright = ctx.f2.f64;
    // Is it in the table already? If not, add it
    uint32_t index = Call(ctx, base, lens_flare_find, kLensFlares, object, marker, part);
    if (index == kNone)
    {
        index = Call(ctx, base, point_table_insert, kLensFlares, object, marker, part);
        if (index == kNone)
            return kNone;
        const uint32_t added = kLensFlares + 4 + index * 80;
        Store32(added, tag);
        Store32(added + 48, 1);
        Store8(added + 60, 0);
    }
    const uint32_t flare = kLensFlares + 4 + index * 80;
    double red = Real(color), green = Real(color + 4), blue = Real(color + 8);
    // A color can't be brighter than 1: move what is too much into the brightness
    const double one = Real(kOne);
    double most = green > blue ? green : blue;
    if (red > most)
        most = red;
    if (most > one)
    {
        double scale = Single(one / most);
        bright = Single(most * bright);
        red = Single(scale * red);
        green = Single(scale * green);
        blue = Single(scale * blue);
    }
    // One that belongs to no object fades by getting darker, unless its tag says otherwise (bit 7)
    if (object == 0 && (Load16(TagData(Load32(flare)) + 48) & 0x80) == 0)
    {
        double rest = Single(one - faint);
        red = Single(rest * red);
        green = Single(rest * green);
        blue = Single(rest * blue);
    }
    // Pack the color into 32 bits: a full first byte, then red, green and blue
    const double scale = Real(kByteScale);
    uint32_t packed = uint32_t(objects::TruncateToInt32(Single(red * scale))) << 8 | 0x00FF0000;
    packed = (packed | uint32_t(objects::TruncateToInt32(Single(green * scale)))) << 8;
    packed |= uint32_t(objects::TruncateToInt32(Single(blue * scale)));
    Store32(flare + 28, packed);
    // And note everything else
    Copy(flare + 4, position, 12);
    Copy(flare + 16, direction, 12);
    StoreFloat(flare + 32, faint);
    StoreFloat(flare + 36, bright);
    StoreFloat(flare + 40, third);
    Store32(flare + 56, object);
    Store32(flare + 52, marker);
    Store32(flare + 64, extra);
    Store32(flare + 44, Load32(kLensFlares + 21508));  // when it was last submitted
    Store8(flare + 60, always != 0 ? Load8(flare + 60) | 1 : Load8(flare + 60) & ~1u);
    return index;
})

// In which direction does an AI character throw or jump now, and with how much force?
//   In:  r3 character; r4 from where; r5 where to put the direction; r6 where to put one more number, or 0; r7 where to put the
//        force; r8 where to put the target's object, or 0
//   Out: r3 = 1 when it does anything like that
// (name unconfirmed)
H3_REPLACE_INT(8251C360, actor_get_launch_direction, {
    const uint32_t handle = ctx.r3.u32, from = ctx.r4.u32, out = ctx.r5.u32, extra = ctx.r6.u32, force = ctx.r7.u32;
    const uint32_t targetOut = ctx.r8.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t target = kNone, isKnown = 0;
    const int32_t phase = Short(actor + 2314);
    if (phase == 4)
        isKnown = 1;
    else if (phase == 2)
    {
        isKnown = 1;
        // Bit 3 of its weapon: only the target matters
        const uint32_t weapon = Call(ctx, base, actor_get_current_weapon_properties, handle);
        const bool onlyTarget = weapon != 0 && (Load32(weapon) & 8) != 0;
        // Who is it aimed at? Only somebody that it has seen
        const uint32_t prop = Load32(actor + 2344);
        if (Load16(actor + 2342) == 1 && prop != kNone)
        {
            const uint32_t known = TlsElement(ctx, kProps, prop, 60);
            if (Byte(known + 28) >= 1)
                target = Load32(known + 16);
        }
        if (!onlyTarget)
        {
            // Bit 24: the direction was worked out before. Otherwise straight at the place
            if ((Load32(actor + 1720) & 0x01000000) != 0)
            {
                Copy(out, actor + 2476, 12);
                if (extra != 0)
                    StoreFloat(extra, Real(actor + 2472));
            }
            else
            {
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(out + i, Single(Real(actor + 2460 + i) - Real(from + i)));
                Call(ctx, base, vector3d_normalize, out);
            }
            // It can't throw further to the side of where it looks than 30 degrees (this is the cosine)
            GuestFrame frame(ctx, base, 144);  // +0 where it looks, +16 the axis to turn around
            const uint32_t looks = frame.Address(0), axis = frame.Address(16);
            Call(ctx, base, actor_get_velocity, handle, looks);
            double x = Real(out), y = Real(out + 4), z = Real(out + 8);
            double lx = Real(looks), ly = Real(looks + 4), lz = Real(looks + 8);
            const double limit = Real(0x82022160);
            if (Single(z * lz + Single(x * lx + Single(y * ly))) < limit)
            {
                // The axis stands on both directions
                StoreFloat(axis, Single(z * ly - Single(y * lz)));
                StoreFloat(axis + 4, Single(x * lz - Single(z * lx)));
                StoreFloat(axis + 8, Single(y * lx - Single(x * ly)));
                Call(ctx, base, vector3d_normalize, axis);
                bool turn = ctx.f1.f64 != Real(kZero);
                if (!turn)
                {
                    // Exactly backwards: any axis will do
                    Call(ctx, base, vector3d_perpendicular, looks, axis);
                    Call(ctx, base, vector3d_normalize, axis);
                    turn = ctx.f1.f64 != Real(kZero);
                }
                // From where it looks, as far to that side as it can
                Copy(out, looks, 12);
                if (turn)
                {
                    ctx.f1.f64 = Real(kHalf);
                    ctx.f2.f64 = limit;
                    Call(ctx, base, vector3d_rotate_about_axis, out, axis);
                }
            }
        }
        StoreFloat(force, Real(actor + 2488));
    }
    if (targetOut != 0)
        Store32(targetOut, target);
    return isKnown;
})

// Finds out about what a player aims at: is it a friend, does it sit well protected, is it a spot that can be locked on to?
//   In:  r3 where to put it: +1136 bits (0 a friend, 2 a weapon can lock on, 4 a weak spot), +1148 the target; r4 the player's
//        body
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8212F6A8, player_aim_target_describe, {
    const uint32_t out = ctx.r3.u32, body = Data(ctx, ctx.r4.u32);
    uint32_t result = out;
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(out + 1136, 0);
    Store32(out + 1148, kNone);
    // What the player aims at, if anything
    const uint32_t target = Load32(body + 536);
    if (target == kNone || (Load32(body + 564) & 1) != 0)
        return result;
    const uint32_t data = result = Call(ctx, base, object_try_and_get_and_verify_type, target, kNone);
    if (data == 0)
        return result;
    const uint32_t tag = TagData(Load32(data));
    Store32(out + 1148, target);

    // Is it on the same side? Three kinds of objects have a team, each at another place
    const uint32_t type = objects::ShiftBit(uint32_t(Byte(data + 154)));
    bool covered = false, friendly = false;
    if ((type & 0x1003) != 0)
    {
        // A character or a vehicle
        friendly = True(result = Call(ctx, base, teams_are_friendly, Load32(body + 376), Load32(data + 376)));
        // One that a player steers can't be hit at a weak spot in some game modes
        const uint32_t player = Load32(data + 380);
        if (player != kNone)
        {
            const uint32_t mode = Load32(objects::TlsSlot(ctx, kGame) + 16);
            covered = mode == 1 || (mode == 2 && Load8(TlsElement(ctx, kPlayers, player, 880) + 723) == 1);
        }
        // Nor one in a seat that protects (bit 23)
        const uint32_t vehicle = Load32(data + 16);
        const int32_t seat = Short(data + 582);
        if (vehicle != kNone && seat != -1)
        {
            const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
            covered |= (Load32(seats + uint32_t(seat) * 228) >> 23 & 1) != 0;
        }
    }
    else if ((type & 0x800) != 0)
        friendly = True(result = Call(ctx, base, teams_are_friendly, Load32(body + 376), uint32_t(Short(data + 366))));
    else if ((type & 8) != 0)
        friendly = True(result = Call(ctx, base, teams_are_friendly, Load32(body + 376), uint32_t(Byte(data + 392))));
    if (friendly)
        Store32(out + 1136, Load32(out + 1136) | 1);

    // The spot of the target's model that is aimed at (32 bytes each), when it is aimed at exactly
    const uint32_t model = Load32(tag + 64), spot = Load32(body + 540);
    if (model == kNone || spot == kNone || Real(body + 544) < Real(kOne))
        return result;
    const uint32_t spots = TagData(model);
    if (int32_t(spot) >= int32_t(Load32(spots + 148)))
        return result;
    const uint32_t flags = Load32(spots + 152) + spot * 32 + 24;
    if ((Load32(flags) & 4) != 0 && !covered)
        Store32(out + 1136, Load32(out + 1136) | 16);
    if ((Load32(flags) & 8) != 0)
        Store32(out + 1136, Load32(out + 1136) | 4);
    return result;
})

// Collects everything about something that hits an object, for the functions that work out the damage.
//   In:  r3 where to put it; r4 what hits: +2 its kind; r5 passed on; r6 the object; r7 passed on; r8, r9, r10 and four more on
//        the stack: yes or no, one bit each; then four places and directions
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8210B600, object_hit_describe, {
    const uint32_t out = ctx.r3.u32, kind = ctx.r4.u32, object = ctx.r6.u32, stack = ctx.r1.u32;
    // Who holds or carries the object now: only some objects have that (bits 1 and 2), and bit 3 says that it is the owner
    const uint32_t data = Data(ctx, object), flags = Load32(data + 172);
    const uint32_t holder = (flags & 6) != 0 ? Load32(data + 164) : kNone;
    Store32(out + 8, (flags & 8) != 0 ? holder : kNone);
    Store32(out + 4, holder);
    Store32(out, ctx.r5.u32);
    Store32(out + 84, object);
    Store32(out + 88, ctx.r7.u32);
    Store32(out + 12, Load8(kind + 2));
    Store8(out + 16, 0);
    // One bit for each yes. Bit 4 stays 0
    uint32_t bits = 0;
    bits |= True(ctx.r8.u32) ? 1 : 0;
    bits |= True(ctx.r9.u32) ? 2 : 0;
    bits |= True(ctx.r10.u32) ? 4 : 0;
    bits |= Load8(stack + 87) != 0 ? 8 : 0;
    bits |= Load8(stack + 103) != 0 ? 32 | 64 : 0;
    bits |= Load8(stack + 111) != 0 ? 256 : 0;
    Store32(out + 20, bits);
    const uint32_t places[4] = {Load32(stack + 124), Load32(stack + 132), Load32(stack + 140), Load32(stack + 148)};
    // How is the object moved by what it stands on? Work that out for its center
    GuestFrame frame(ctx, base, 96);  // +0 the center, +16 a result that isn't used
    Call(ctx, base, object_get_center_of_mass, object, frame.Address(0));
    const uint32_t result = Call(ctx, base, object_early_mover_transform_point, object, frame.Address(0), out + 72, frame.Address(16), 1u,
        1u);
    if (True(result))
        Store32(out + 20, Load32(out + 20) | 128);
    else
        Copy(out + 72, kZeroVector, 12);
    for (uint32_t i = 0; i < 4; ++i)
        Copy(out + 24 + i * 12, places[i], 12);
    return result;
})

// Chooses only the parts of one object out of the things to draw, and leaves out all others.
//   In:  r3 object; r4 whether its parts are drawn both ways
//   Out: r3 = 1 when there is something to draw
// (name unconfirmed)
H3_REPLACE_INT(8217D478, visible_parts_select_object, {
    const uint32_t object = ctx.r3.u32, both = ctx.r4.u32 & 0xFF;
    // An object without a model has no parts
    if (Load32(TagData(Load32(Data(ctx, object))) + 64) == kNone)
        return 0;
    // Lists of 16 bytes for each thing; the view that is drawn now has only those from its own first one on (18 bytes for
    // each view)
    const uint32_t starts = kRenderListBegins + Load32(kRenderListLevel) * 18;
    uint32_t found = 0;
    // Parts of objects {+0 bits, +4 which one of the drawn objects, +8 how many of these}
    for (int32_t i = Load16(starts); i < int32_t(Load16(kRenderObjects + 2)); ++i)
    {
        const uint32_t part = kRenderObjects + 4 + uint32_t(i) * 16;
        const uint32_t bits = Load16(part);
        if ((bits & 8) == 0 || Load16(part + 8) == 0)
            continue;
        if (Load32(kRenderObjects + 12372 + Load32(part + 4) * 88) == object)
        {
            // Bit 1: draw it here. Bit 0: also in the other way
            Store16(part, bits | 2 | (both != 0 ? 1 : 0));
            found = 1;
        }
        else
            Store16(part, (bits & ~3u) | 1);
    }
    // Two more lists (their number, the list, and where the view's own ones begin) of things that aren't objects
    constexpr uint32_t kOthers[2][3] = {{0x1DC12, 0x1DC14, 8}, {0x1940E, 0x19410, 6}};
    for (const auto& list : kOthers)
        for (int32_t i = Load16(starts + list[2]); i < int32_t(Load16(kRenderObjects + list[0])); ++i)
        {
            const uint32_t entry = kRenderObjects + list[1] + uint32_t(i) * 16;
            Store16(entry, (Load16(entry) & ~3u) | 1);
        }
    return found;
})

// Makes a new decal: a picture on a surface, such as a bullet hole or blood.
//   In:  r3 which view it is for; r4 the group of decals that it belongs to; r5 which decal in the group's tag
//   Out: r3 its handle, or -1 when there is no room
// (name unconfirmed)
H3_REPLACE_INT(82230150, decal_new, {
    const uint32_t view = ctx.r3.u32, group = ctx.r4.u32, which = ctx.r5.u32;
    constexpr uint32_t kMade = 0x8319A41C;  // the last: one byte per view, 1 = there was room
    ppc::FlushModeOff flushModeOff(ctx);
    // Decals of the level itself (bit 0) are counted apart, and may be more: 448 instead of 256
    const uint32_t ofLevel = Load32(TlsElement(ctx, tls::kDecalSystems, group, 80) + 12) & 1;
    const uint32_t counter = objects::TlsSlot(ctx, tls::kDecalCounts) + ofLevel * 16 + 4;
    bool room = Load32(counter) < (ofLevel != 0 ? 448u : 256u);
    if (room && ofLevel == 0)
    {
        // The others also have a limit for each view
        const uint32_t limit = Load32(Load32(Load32(kEffectLimits) + 4) + 292) + ((view << 4) & 0xFF0);
        room = Load32(counter) + 1 <= Load32(limit + 12);
    }
    if (!room)
    {
        Store8(kMade + (view & 0xFF), 0);
        return kNone;
    }
    Store32(counter, Load32(counter) + 1);
    const uint32_t handle = Call(ctx, base, datum_new, objects::TlsSlot(ctx, tls::kDecals));
    const uint32_t decal = TlsElement(ctx, tls::kDecals, handle, 196);
    Store32(decal + 8, group);
    Store32(decal + 4, which);
    // The tag says between which two numbers each property lies (116 bytes for each decal)
    const uint32_t definition = Load32(TagData(Load32(TlsElement(ctx, tls::kDecalSystems, group, 80) + 4)) + 24) + which * 116;
    StoreFloat(decal + 32, Real(kZero));  // how old it is
    Store32(decal + 12, kNone);
    Store32(decal + 28, 1);
    const uint32_t seed = h3::hooks::LocalRandomSeedAddress();
    auto between = [&](uint32_t range) {
        double least = Real(range), most = Real(range + 4);
        return Single(NextRandomUnit(seed) * Single(most - least) + least);
    };
    // Its size, and another size that depends on it
    double size = between(definition + 72);
    StoreFloat(decal + 48, size);
    StoreFloat(decal + 44, Single(Real(definition + 112) * size));
    // How long it stays, and how long it takes to vanish
    StoreFloat(decal + 40, between(definition + 80));
    double vanishes = between(definition + 88);
    Store32(decal + 16, kNone);
    Store32(decal + 20, kNone);
    StoreFloat(decal + 36, vanishes);
    Copy(decal + 52, kZeroVector, 8);
    StoreFloat(decal + 64, Real(kOne));
    StoreFloat(decal + 60, Real(kOne));
    // Which of the pictures in the tag it shows
    Call(ctx, base, decal_sprite_randomize, decal);
    Store8(kMade + (view & 0xFF), 1);
    return handle;
})

// Lets gravity and air work on all particles of a list.
//   In:  r3 settings: +8 the particle type's properties, +16 one bit for each of the three that is the same for all particles;
//        r4 which values to use as an input; r6 the first particle; f1 seconds since the last time
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8214AC58, particles_apply_physics, {
    const uint32_t settings = ctx.r3.u32, source = ctx.r4.u32, properties = Load32(settings + 8) + 4;
    uint32_t particle = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double seconds = ctx.f1.f64;
    GuestFrame frame(ctx, base, 288);  // +16 the inputs that the properties are worked out from
    const uint32_t inputs = frame.Address(16);
    // How much gravity, how much the air slows it down, and how much it slows its turning
    double values[3] = {Real(kZero), Real(kZero), Real(kZero)};
    StoreFloat(inputs + 80, Real(kZero));
    Store32(inputs + 108, Load32(kEffectSources));
    Store32(inputs + 112, 0x00100000);  // which inputs are known already
    for (uint32_t i = 116; i <= 128; i += 4)
        Store32(inputs + i, 0);
    uint32_t same = Load32(settings + 16);
    uint32_t result = Call(ctx, base, effect_parameters_set_real_source, inputs, source);
    // A property is a function of 36 bytes; gives its value for the inputs
    auto evaluate = [&](uint32_t i) {
        result = Call(ctx, base, effect_property_get, properties + i * 36, inputs);
        values[i] = ctx.f1.f64;
    };
    // Those that are the same for all have to be worked out only once
    for (uint32_t i = 0; i < 3 && same != 0; ++i)
        if ((same >> i & 1) != 0)
        {
            evaluate(i);
            same &= ~(1u << i);
        }
    uint32_t known = Load32(inputs + 112);
    while (particle != kNone)
    {
        const uint32_t data = TlsElement(ctx, tls::kParticles, particle, 124);
        const uint32_t flags = Load16(data + 2);
        particle = Load32(data + 4);
        // Not for those that lie still or are attached (bits 3 and 6), or whose life is over
        if ((flags & 0x48) != 0 || Real(data + 16) > Real(kOne))
            continue;
        // Forget the inputs that belong to the particle before, and get those that are needed
        constexpr uint32_t kOfParticle = 0x01EE84F1;
        Store32(inputs + 128, data);
        known &= ~kOfParticle;
        Store32(inputs + 112, known);
        const uint32_t needed = Load32(inputs + 108) & ~known & kOfParticle;
        if (needed != 0)
        {
            result = Call(ctx, base, effect_parameters_refresh, inputs, needed);
            known = Load32(inputs + 112) | needed;
            Store32(inputs + 112, known);
        }
        for (uint32_t i = 0; i < 3; ++i)
            if ((Load32(settings + 16) >> i & 1) == 0)
                evaluate(i);
        // What is left of the speed after the air has slowed it down
        double keep = Single(Real(kOne) - ClampToUnit(Single(values[1] * seconds)));
        double keepTurning = Single(Real(kOne) - ClampToUnit(Single(values[2] * seconds)));
        // Gravity pulls down first
        double pull = Single(Real(objects::TlsSlot(ctx, tls::kPhysicsConstants)) * values[0]);
        StoreFloat(data + 64, Single(-(pull * seconds - Real(data + 64))));
        for (uint32_t i = 56; i <= 64; i += 4)
            StoreFloat(data + i, Single(Real(data + i) * keep));
        StoreFloat(data + 68, Single(keepTurning * Real(data + 68)));
    }
    return result;
})

// Gives the graphics chip the numbers for the effects that cover the whole picture.
//   In:  r3 the numbers: four colors with four floats each, then more
//   Out: nothing
// (name unconfirmed)
H3_REPLACE_INT(82167510, screen_effect_constants_set, {
    const uint32_t from = ctx.r3.u32, device = Load32(kGraphicsDevice);
    // Four numbers at a time go into one of the chip's constants (the first is at +2304). A bit at the start of the device
    // tells that a group of constants has changed
    constexpr uint64_t kFirstGroup = 1ull << 57, kSecondGroup = 1ull << 56, kEarlierGroup = 1ull << 58;
    auto changed = [&](uint64_t group) {
        const uint64_t before = h3::GuestRef<uint64_t>(device);
        h3::GuestRef<uint64_t>(device) = before | group;
    };
    Copy(device + 2304, from, 64);
    changed(kFirstGroup);
    // Two more in another order
    constexpr uint32_t kOrder[8] = {72, 80, 76, 84, 104, 108, 96, 100};
    for (uint32_t i = 0; i < 8; ++i)
        Store32(device + 2368 + i * 4, Load32(from + kOrder[i]));
    // The size of the picture in whole dots, and two numbers that belong to it
    double width = Single(Real(kDisplayNow + 100) - Real(kDisplayNow + 96)), height = Single(Real(kDisplayNow + 108) - Real(kDisplayNow + 104));
    StoreFloat(device + 2288, Single(double(objects::TruncateToInt32(width))));
    StoreFloat(device + 2292, Single(double(objects::TruncateToInt32(height))));
    Copy(device + 2296, kDisplayNow + 136, 8);
    changed(kEarlierGroup);
    // How the depth of a dot becomes a distance
    Copy(device + 2416, kPictureZoomX, 8);
    Copy(device + 2424, kPictureMoveX, 8);
    changed(kSecondGroup);
    return from;
})

// Reads one dot of a compressed picture (DXT1: 4 x 4 dots are kept as two colors and which mix of them each dot has).
//   In:  r3 the 8 bytes of these dots, or 0 for black; r4 where to put it {blue, green, red, 255}; r5 column, r6 row, 0 to 3;
//        r7 whether dots can be transparent
//   Out: nothing
// (name unconfirmed)
H3_REPLACE_INT(82161C58, dxt1_block_get_color, {
    const uint32_t block = ctx.r3.u32, out = ctx.r4.u32;
    if (block == 0)
    {
        for (uint32_t i = 0; i < 4; ++i)
            Store8(out + i, 0);
        return block;
    }
    const uint32_t first = Load16(block), second = Load16(block + 2);
    // A smaller first color says that the 4th choice is transparent, and the 3rd is the middle of both
    const bool transparent = (ctx.r7.u32 & 0xFF) != 0 && first <= second;
    // The two colors have 5, 6 and 5 bits. To make 8 of them, repeat the upper bits below
    uint8_t colors[4][4];
    const uint32_t both[2] = {first, second};
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t blue = both[i] & 31, green = both[i] >> 5 & 63, red = both[i] >> 11;
        colors[i][0] = uint8_t(blue << 3 | blue >> 2);
        colors[i][1] = uint8_t(green << 2 | green >> 4);
        colors[i][2] = uint8_t(red << 3 | red >> 2);
        colors[i][3] = 255;
    }
    // The two mixtures
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t a = colors[0][i], b = colors[1][i];
        colors[2][i] = uint8_t(transparent ? (a + b) / 2 : (2 * a + b + 1) / 3);
        colors[3][i] = uint8_t(transparent ? 0 : (2 * b + a + 1) / 3);
    }
    colors[2][3] = 255;
    colors[3][3] = transparent ? 0 : 255;
    // Two bits for each dot. The console keeps the lower two rows in front, so turn that around (8 dots)
    const int32_t column = int16_t(ctx.r5.u32), row = int16_t(ctx.r6.u32);
    const uint32_t dot = uint32_t((row * 4) ^ 8) + uint32_t(column);
    const uint32_t choice = ShiftRight(Load32(block + 4), dot * 2) & 3;
    for (uint32_t i = 0; i < 4; ++i)
        Store8(out + i, colors[choice][i]);
    return block;
})

// Moves the animations of an object that show where it looks or aims, once per tick.
//   In:  r3 object
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820E8FE8, object_aim_animations_update, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    // Only objects with animations have this part
    if (Load16(data + 336) == 0xFFFF)
        return object;
    const uint32_t animation = data + uint32_t(Short(data + 336)), overlay = animation + 52;
    const uint32_t mode = Load8(0x828C443D);  // passed on
    const uint32_t type = objects::ShiftBit(uint32_t(Byte(data + 154)));
    uint32_t result = object;
    GuestFrame frame(ctx, base, 144);  // +0 a direction, +16 the same as the object sees it, +32 how the object is turned

    // Characters and vehicles aim by themselves, except for a kind of character that turns as a whole (bit 2 of its tag)
    const bool unit = (type & 0x1003) != 0;
    bool whole = !unit;
    if ((type & 1) != 0)
        whole = (Load32(TagData(Load32(data)) + 908) >> 2 & 1) != 0;
    if (!whole)
    {
        // An AI character may turn only so fast
        double speed = Real(kZero);
        const uint32_t actor = Load32(data + 364);
        if (actor != kNone)
        {
            ctx.f1.f64 = speed;
            const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(Actor(ctx, actor) + 92));
            if (movement != 0)
                speed = Real(movement + 36);
        }
        // +496 where it wants to aim, +508 where the animation aims now
        if (AnimationIsPlaying(overlay))
            Copy(data + 508, data + 496, 12);
        else
        {
            // Without an animation for that, get there little by little. The number that says how slowly is for all objects;
            // keep it between 0 and 1
            constexpr uint32_t kSlowness = 0x8273CC30;
            double slowness = Real(kSlowness);
            if (!(slowness > Real(kZero)) || slowness >= Real(kOne))
            {
                slowness = ClampToUnit(slowness);
                StoreFloat(kSlowness, slowness);
            }
            double part = Single(Real(kOne) - slowness);
            double wants[3] = {Real(data + 496), Real(data + 500), Real(data + 504)};
            for (uint32_t i = 0; i < 3; ++i)
            {
                double now = Real(data + 508 + i * 4);
                StoreFloat(data + 508 + i * 4, Single(Single(wants[i] - now) * part + now));
            }
        }
        const uint32_t steps = (Load32(data + 392) >> 17 & 1) | mode;
        ctx.f1.f64 = speed;
        result = Call(ctx, base, animation_update_walking_rate, animation, object, data + 508, 0u, steps);
    }
    if (!whole)
        return result;

    // Everything else: the direction in which it moves, seen from the object
    Copy(frame.Address(0), data + 120, 12);
    Call(ctx, base, matrix4x3_from_forward_and_up, frame.Address(32), data + 96, data + 108);
    Call(ctx, base, matrix4x3_inverse_transform_vector, frame.Address(32), frame.Address(0), frame.Address(16));
    // Give it to the overlay if one is playing, else to the animations below
    ctx.f1.f64 = Real(kZero);
    return Call(ctx, base, animation_overlay_step, AnimationIsPlaying(overlay) ? overlay : animation, frame.Address(16), 0u, mode);
})

// Who sits in a vehicle? Counts those that are enemies of a player, and looks whether the driver is one.
//   In:  r3 vehicle; r4 only count passengers with a player; r5 count all seats, also those that are only for cargo; r6 the
//        player, or -1; r7 where to put whether the driver is an enemy, or 0; r8 where to put how many are, or 0
//   Out: r3 = 1 when anybody (that counts) sits in it
// (name unconfirmed)
H3_REPLACE_INT(8233BFA8, vehicle_find_passengers, {
    const uint32_t vehicle = ctx.r3.u32, player = ctx.r6.u32, driverOut = ctx.r7.u32, countOut = ctx.r8.u32;
    const bool onlyPlayers = True(ctx.r4.u32), allSeats = True(ctx.r5.u32);
    // One bit for the type: 1 is a character, 2 a vehicle
    const uint32_t type = objects::ShiftBit(Load8(ObjectEntry(ctx, vehicle) + 3));
    const uint32_t team = player == kNone ? kNone : Call(ctx, base, player_get_team, player);
    // Is somebody of this team an enemy? Only teams from 0 to 15 can be
    auto enemies = [&](uint32_t other) { return team <= 15 && other <= 15 ? Call(ctx, base, teams_are_enemies, team, other) : 0; };

    uint32_t found = 0, count = 0;
    if (driverOut != 0)
    {
        Store8(driverOut, 0);
        if ((type & 2) != 0)
        {
            // Which seat is the driver's, and who sits there?
            const int32_t seat = int16_t(Call(ctx, base, unit_find_driver_seat, vehicle));
            const uint32_t driver = seat == -1 ? kNone : Call(ctx, base, unit_rider_in_seat, vehicle, uint32_t(seat));
            if (driver != kNone)
                Store8(driverOut, enemies(TeamOf(ctx, base, driver)));
        }
    }
    if ((type & 2) != 0)
    {
        // Go through everybody in it: {.., +12 which vehicle (it can carry another one), +16 who, +20 which seat}
        GuestFrame frame(ctx, base, 128);
        const uint32_t search = frame.Address(0);
        Call(ctx, base, vehicle_passenger_iterator_new, search, vehicle);
        while (True(Call(ctx, base, object_passenger_iterator_next, search)))
        {
            const int32_t seat = Short(search + 20);
            if (seat == -1)
                continue;
            if (!allSeats)
            {
                // Bit 11: a seat that doesn't count
                const uint32_t seats = Load32(TagData(Load32(Data(ctx, Load32(search + 12)))) + 676);
                if ((Load32(seats + uint32_t(seat) * 228) >> 11 & 1) != 0)
                    continue;
            }
            const uint32_t unit = Load32(search + 16);
            if (onlyPlayers)
            {
                const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, unit, 0x1003u);
                if (data == 0 || Load32(data + 380) == kNone)
                    continue;
            }
            found = 1;
            // Nobody wants to know how many: one is enough
            if (countOut == 0)
                return 1;
            if (unit != kNone && True(enemies(TeamOf(ctx, base, unit))))
                ++count;
        }
    }
    if (countOut != 0)
        Store32(countOut, count);
    return found;
})

// What an actor does that charges at its enemy with a vehicle: goes on, rams it, or takes cover.
//   In:  r3 actor; r4 the behavior's state {+36 how close the target has to be}
//   Out: r3 = 110 (vehicle_ram), 111 (vehicle_cover), -2 (go on) or -1 (over)
// (name from the game's own list of behaviors: "vehicle_charge")
H3_REPLACE_INT(82530130, behavior_vehicle_charge_check, {
    const uint32_t handle = ctx.r3.u32, settings = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    // What a character of this kind does in this vehicle
    const uint32_t vehicle = Load32(actor + 904);
    const uint32_t habits = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(Data(ctx, vehicle)));
    const uint32_t target = Load32(actor + 1196);
    if (habits == 0 || target == kNone)
        return kNone;
    // What it knows about its target
    const uint32_t prop = TlsElement(ctx, kProps, target, 60), tracking = Load32(prop + 20);
    if (tracking == kNone)
        return kNone;
    const uint32_t memory = TlsElement(ctx, kTrackings, tracking, 256);
    if (memory == 0 || memory + 116 == 0 || vehicle == kNone)
        return kNone;
    // Too far away (some don't care), or not seen well enough
    if (Real(habits + 160) != Real(kZero) && !(Real(prop + 52) < Real(settings + 36)))
        return kNone;
    if (Short(memory + 118) < 6)
        return kNone;
    // Where will the target be when we get there? Closer than half of what it likes is too close for that
    GuestFrame frame(ctx, base, 80);
    bool leads = True(Call(ctx, base, actor_vehicle_lead_get, handle, frame.Address(0), target));
    if (Real(prop + 52) < Single(Real(habits + 36) * Real(0x820242D8)))
        leads = false;
    // It has to see the target, and the vehicle has to point there
    ctx.f1.f64 = Real(frame.Address(0));
    if (!True(Call(ctx, base, actor_sees_target_facing, handle, habits, 0u, Load32(actor + 1196), 1u)))
        return kNone;
    if (leads)
        return uint32_t(-2);

    // It is close now. Does it ram the enemy? Not if that behavior is switched off
    auto special = [&]() {
        const uint32_t state = Load32(0x8272D880), needed = Load32(kBehaviorMask);
        if (Load32(state + 8) == Load32(kBehaviorRound) || (Load32(state + 4) & needed) != needed)
            return false;
        // Is it allowed in this level, and is anybody there to do it?
        if ((Load32(0x8315FBC0) >> 14 & 1) == 0 || int16_t(Call(ctx, base, behavior_vehicle_ram_wants, handle)) <= 0)
            return false;
        // Always against a target in the air or without a shield
        if (Load32(Call(ctx, base, prop_reference_position, prop) + 68) != kNone)
            return true;
        if (Load8(TlsElement(ctx, kTargets, Load32(prop + 12), 196) + 45) == 0)
            return true;
        // Otherwise by chance; how often depends on the difficulty. This is the game's own seed: it changes what happens
        double chance = NextRandomUnit(objects::TlsSlot(ctx, kRandomSeed));
        const uint32_t game = objects::TlsSlot(ctx, kGame);
        const int32_t difficulty = Load32(game + 16) == 1 ? Short(game + 332) : 1;
        Call(ctx, base, game_difficulty_get_real_value, 31u, uint32_t(difficulty));
        return chance < ctx.f1.f64;
    };
    return special() ? behaviors::kVehicleRamBehavior : behaviors::kVehicleCover;
})

// On which side of a plane does a box lie? Counts its nine points (the center and the corners).
//   In:  r3 which box, r4 which plane, both from the same table (164 bytes each): +20 the plane {x, y, z, distance}, +40 the
//        points
//   Out: r3 the points in front of the plane minus those behind: 9 = all in front, -9 = all behind
// (name unconfirmed)
H3_REPLACE_INT(82463558, box_side_of_plane, {
    const uint32_t box = kTransparentThings + (ctx.r3.u32 & 0xFFFF) * 164, plane = kTransparentThings + (ctx.r4.u32 & 0xFFFF) * 164 + 20;
    ppc::FlushModeOff flushModeOff(ctx);
    const double x = Real(plane), y = Real(plane + 4), z = Real(plane + 8), distance = Real(plane + 12);
    // A small table gives the sign: the first number for a point behind, the second for one in front
    constexpr uint32_t kSigns = 0x820585D0, kMinusOne = 0x82032938;
    double sum = 0;
    for (uint32_t i = 0; i < 9; ++i)
    {
        const uint32_t point = box + 40 + i * 12;
        // How far is the point along the plane's direction? Compared with the plane's distance, that tells the side
        double along = Single(x * Real(point) + Single(z * Real(point + 8) + Single(y * Real(point + 4))));
        const bool behind = Single(along - distance) < Real(kZero);
        const double sign = Real(kSigns + (behind ? 0 : 4)) >= 0 ? Real(kOne) : Real(kMinusOne);
        sum = i == 0 ? sign : Single(sign + sum);
    }
    // The sum was made with floats, as in the original
    return uint32_t(objects::TruncateToInt32(sum));
})

// Finds out how a trigger is pulled: just now, held long enough, or let go.
//   In:  r3 weapon; r4 which trigger; r5, r6, r7 where to put yes or no: pulled, held for long, let go
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8234C730, weapon_trigger_update, {
    const uint32_t weapon = ctx.r3.u32, trigger = ctx.r4.u32, pulled = ctx.r5.u32, held = ctx.r6.u32, letGo = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // +376 how far the trigger is pulled now (0 to 255), +377 how far before, +378 where it last turned around, +379 which way
    // it goes (1 in, -1 out, 0 nothing yet), +380 for how many ticks it is held
    const uint32_t data = Data(ctx, weapon), now = Load8(data + 376), before = Load8(data + 377), turned = data + 378;
    const uint32_t settings = Load32(TagData(Load32(data)) + 1108) + trigger * 144;
    const uint32_t state = data + 540 + trigger * 12;
    Store8(pulled, 0);
    Store8(held, 0);
    Store8(letGo, 0);
    // From when on is it held for long? A number of seconds, and how far it has to be pulled
    const double second = Single(double(Short(objects::TlsSlot(ctx, kGameTime) + 4)));
    const int32_t longTicks = objects::TruncateToInt32(Single(second * Real(settings + 16) + Real(kHalf)));
    const double far = Single(Real(settings + 20) * Real(kByteScale));
    // Only the lowest byte of the whole number is used
    const int32_t longWay = far >= 9.2e18 ? 255 : far >= -9.2e18 ? int32_t(uint8_t(int64_t(far))) : 0;

    const int32_t way = Byte(data + 379);
    // Remembers where the trigger turns around
    auto turn = [&](uint32_t where, int32_t direction) {
        Store8(turned, where);
        Store8(data + 380, 0);
        Store8(data + 379, uint32_t(direction));
    };
    bool holding = false;
    if (now < before)
    {
        // It goes out again: that is a short pull, if it went in far enough
        if (way == 1)
        {
            if (int32_t(before - Load8(turned)) > 20)
                Store8(pulled, 1);
            turn(before, -1);
        }
    }
    else if (now > before)
    {
        if (way == -1)
        {
            // It goes in again: it was let go, if it went out far enough
            if (int32_t(Load8(turned) - before) > 20)
                Store8(letGo, 1);
            turn(before, 1);
        }
        else if (way == 0)
            turn(0, 1);
        else
            holding = true;
    }
    else
        holding = way == 1;
    if (holding)
    {
        // For how long, and how far in?
        const int32_t ticks = int8_t(Byte(data + 380) + 1), distance = int32_t(now - Load8(turned));
        Store8(data + 380, uint32_t(ticks));
        if (ticks >= longTicks)
            Store8(distance >= longWay || now >= 250 ? held : pulled, 1);
    }
    // With an empty battery it doesn't matter how long
    const uint32_t result = Call(ctx, base, weapon_battery_is_empty, weapon);
    if (True(result) && Load8(held) != 0)
    {
        Store8(held, 0);
        Store8(pulled, 1);
    }
    // Not touched at all is the same as let go
    if (now == 0 && Load8(pulled) == 0 && Load8(held) == 0)
        Store8(letGo, 1);
    if (Load8(letGo) == 0)
    {
        // It has fired already: once for each pull (bits 3 and 4 say for which kind of pull)
        const uint32_t bits = Load16(state + 6);
        if (Load8(pulled) != 0 && (bits & 0x18) != 0)
            Store8(pulled, 0);
        if (Load8(held) != 0 && ((bits & 0x10) != 0 || ((Load32(settings) & 1) != 0 && (bits & 8) != 0)))
            Store8(held, 0);
    }
    // For the next tick
    Store8(data + 377, now);
    Store8(data + 376, 0);
    return result;
})

// Puts what a player's controller sends into the player's state: which buttons are down, and which have just changed.
//   In:  r3 player; r4 input: +8 buttons, +52 more buttons, which are changed to what is left after this
//   Out: nothing that is used
// (name unconfirmed)
H3_REPLACE_INT(821DAE10, player_input_note_changes, {
    const uint32_t player = TlsElement(ctx, kPlayers, ctx.r3.u32, 880), input = ctx.r4.u32;
    const uint32_t buttons = Load32(input + 8), more = Load16(input + 52);
    // +52 and +56: what was down last time. These buttons count only at the moment when they go down
    constexpr uint32_t kOnce = 0x78400074;
    Store32(input + 8, buttons & ~(Load32(player + 52) & kOnce));
    Store16(input + 52, more & ~(Load16(player + 56) & 0x1000u));
    Store16(player + 56, (Load16(player + 56) & ~0x1000u) | (more & 0x1000));
    Store32(player + 52, (Load32(player + 52) & ~kOnce) | (buttons & kOnce));
    // Three buttons where both going down and going up matter
    const uint32_t was = Load16(player + 56), is = Load16(input + 52);
    const bool isFirst = (is & 1) != 0, isSecond = (is & 0x10) != 0, isThird = (is & 0x100) != 0;
    NoteButtonChange(input + 52, player + 56, isFirst, (was & 1) != 0, 4, 8, 1);
    NoteButtonChange(input + 52, player + 56, isSecond, (was & 0x10) != 0, 0x40, 0x80, 0x10);
    NoteButtonChange(input + 52, player + 56, isThird, (was & 0x100) != 0, 0x400, 0x800, 0x100);
    // Each of them can be blocked (bits 4 to 6 at +4) until it is let go. The third looks at the second button: that is how the
    // original does it
    const uint32_t blocked = player + 4;
    const struct { uint32_t bit, keep; bool down; } kButtons[3] = {{0x10, 0xFFF0, isFirst}, {0x20, 0xFF0F, isSecond}, {0x40, 0xF0FF, isSecond}};
    for (const auto& button : kButtons)
    {
        if ((Load32(blocked) & button.bit) == 0)
            continue;
        Store16(input + 52, Load16(input + 52) & button.keep);
        if (!button.down)
            Store32(blocked, Load32(blocked) & ~button.bit);
    }
    return was >> 8 & 1;
})

// Chooses the two animations that show in which direction a character walks, and how to mix them with standing.
//   In:  r3 character; r4 where to put it {animation for the way it turns, one for the way it walks, one more, how much of each
//        of the first two, two more}
//   Out: r3 = 1 when it walks fast enough for that
// (name unconfirmed)
H3_REPLACE_INT(82393460, unit_choose_walk_animations, {
    const uint32_t data = Data(ctx, ctx.r3.u32), out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    // How fast to the front and to the side? A number that isn't one (NaN) counts as 0
    const double front = Real(data + 496), side = Real(data + 500);
    const double frontSpeed = std::fabs(front) > zero ? std::fabs(front) : zero;
    const double sideSpeed = std::fabs(side) > zero ? std::fabs(side) : zero;
    // The larger one decides: forwards, backwards, left or right. Each has an animation for standing and two for walking (the
    // numbers of their names)
    uint32_t standing, walking, turning;
    double speed;
    if (!(frontSpeed < sideSpeed))
    {
        speed = frontSpeed;
        const bool back = front < zero;
        standing = back ? 22 : 21;
        walking = back ? 840 : 838;
        turning = back ? 839 : 837;
    }
    else
    {
        speed = sideSpeed;
        const bool left = side > zero;
        standing = left ? 23 : 24;
        walking = left ? 842 : 844;
        turning = left ? 841 : 843;
    }
    // How far does its body have to turn to where it aims? Only in the plane
    GuestFrame frame(ctx, base, 112);  // +0 where it aims, +8 where its body points
    double bodyX = Real(data + 96), bodyY = Real(data + 100), aimX = Real(data + 400), aimY = Real(data + 404);
    Normalize2(bodyX, bodyY);
    Normalize2(aimX, aimY);
    StoreFloat(frame.Address(0), aimX);
    StoreFloat(frame.Address(4), aimY);
    StoreFloat(frame.Address(8), bodyX);
    StoreFloat(frame.Address(12), bodyY);
    Call(ctx, base, vector2d_angle_between, frame.Address(8), frame.Address(0));
    // As a part of the most that the animations can show, -1 to 1
    double angle = Single(ctx.f1.f64 * Real(0x8202867C));
    if (!(angle > Real(0x820588F0)))
        angle = Real(0x820588F0);
    else if (!(angle < Real(0x820586DC)))
        angle = Real(0x820586DC);
    double turn = Single(angle * Real(0x82058610));
    turn = std::fabs(turn) > zero ? std::fabs(turn) : zero;
    uint32_t turnAnimation = 836;
    if (angle > zero)
    {
        turnAnimation = 835;
        walking = turning;
    }
    // It neither walks nor turns enough. Bit 3: it needs less to begin with turning
    const double enough = Real((Load32(data + 392) & 8) != 0 ? 0x820271BC : 0x82022510);
    if (speed < Real(0x8203385C) && turn < enough)
        return 0;
    // Share it out between standing, walking and turning
    const double slow = Single(one - speed);
    double first, second;
    if (Single(slow + turn) > one)
    {
        first = Single(speed * half);
        double rest = Single(one - turn);
        second = Single((rest > zero ? rest : zero) * half);
    }
    else
    {
        // More standing than turning
        turnAnimation = standing;
        first = Single(turn * half);
        second = Single((slow > zero ? slow : zero) * half);
    }
    // Together they may not be more than 1
    double rest = Single(Single(half - first) - second);
    double sum = Single(Single((rest > zero ? rest : zero) + second) + first);
    if (sum > zero)
    {
        double scale = Single(one / sum);
        first = Single(scale * first);
        second = Single(scale * second);
    }
    StoreFloat(out + 12, first);
    StoreFloat(out + 16, second);
    Store32(out, turnAnimation);
    Store32(out + 4, walking);
    Store32(out + 20, 784);
    Store32(out + 24, 31);
    Store32(out + 8, 834);
    return 1;
})

// Is something flying towards a player, such as a rocket?
//   In:  r3 where to put it
//   Out: r3 = 1 if so, or when a player carries something of that type
// (name unconfirmed)
H3_REPLACE_INT(820F3F40, players_find_incoming_projectile, {
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // +0 a direction, +8 a point, +32 a position, +36 the walk through the players, +48 the search; then lists with an entry
    // for each player: +84 how large, +164 the body, +244 where it is in the plane (two floats)
    GuestFrame frame(ctx, base, 448);
    const uint32_t direction = frame.Address(0), point = frame.Address(8), position = frame.Address(32), search = frame.Address(48);
    const uint32_t sizes = frame.Address(84), bodies = frame.Address(164), places = frame.Address(244);
    // Collect the players with a body
    uint32_t count = 0;
    BeginTableSearch(frame.Address(36), objects::TlsSlot(ctx, kPlayers));
    while (const uint32_t player = Call(ctx, base, data_iterator_next, frame.Address(36)))
    {
        const uint32_t body = Load32(player + 40);
        if (body == kNone)
            continue;
        // Whoever sits in a vehicle is as large as that vehicle, and is where it is: go up to what everything is attached to
        uint32_t top = body;
        while (Load32(Data(ctx, top) + 16) != kNone)
            top = Load32(Data(ctx, top) + 16);
        const uint32_t data = Data(ctx, top);
        // As large as a ball around it, and a bit more
        StoreFloat(sizes + count * 4, Single(Real(data + 44) + Real(0x82022850)));
        Store32(bodies + count * 4, body);
        Copy(places + count * 8, data + 32, 8);
        ++count;
    }
    // Type 5 is a projectile
    BeginObjectSearch(search, 1 << 5);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t data = Load32(search), flags = Load32(data + 352);
        // Bit 3: it doesn't move now. Bit 7: but it isn't at rest
        if ((flags >> 3 & 1) != 0 && (flags >> 7 & 1) == 0)
        {
            const uint32_t tag = TagData(Load32(data)), holder = Load32(data + 16);
            // It sticks to a player
            if (holder != kNone)
                for (uint32_t i = 0; i < count; ++i)
                    if (Load32(bodies + i * 4) == holder)
                        return 1;
            // Bit 15: a kind that is dangerous also when it lies still
            if ((Load32(tag + 248) >> 15 & 1) == 0)
                continue;
        }
        // Where is it, and where does it fly? Only in the plane
        const uint32_t handle = Load32(search + 20);
        Call(ctx, base, object_get_origin, handle, position);
        double x = Real(data + 120), y = Real(data + 124);
        Copy(point, position, 8);
        Normalize2(x, y);
        StoreFloat(direction, x);
        StoreFloat(direction + 4, y);
        // Does that line hit a player?
        for (uint32_t i = 0; i < count; ++i)
        {
            ctx.f1.f64 = Real(sizes + i * 4);
            if (!True(Call(ctx, base, point2d_is_near_line, places + i * 8, point, direction)))
                continue;
            Store32(out, handle);
            return 1;
        }
    }
    return 0;
})

// Makes the sounds of the world louder or quieter little by little, when a level begins or a film jumps.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821A39E8, world_sound_fade_update, {
    // +164 the time of the last call and +168 since the start, in thousandths of a second; +608 seconds since the last call;
    // +616 how loud, 0 to 1; +620 and +624 wait this long before it gets louder or quieter; +628 in seconds; +632 and +636 how
    // long the change takes; +644 and +652 two clocks in seconds
    const uint32_t state = Load32(kSoundSystem), volume = state + 616;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    uint32_t result = now;
    const int32_t passed = int32_t(now - Load32(state + 164));
    const double toSeconds = Real(0x8203AA78), seconds = Single(Single(double(passed)) * toSeconds);
    const double firstClock = Real(state + 644), secondClock = Real(state + 652);
    Store32(state + 164, now);
    Store32(state + 168, Load32(state + 168) + uint32_t(passed));
    StoreFloat(state + 608, seconds);
    StoreFloat(state + 644, Single(firstClock + seconds));
    StoreFloat(state + 652, Single(secondClock + seconds));

    // Moves the volume towards a goal, so that the whole way takes the time at `duration` (never shorter than 1/1000 s)
    auto approach = [&](double goal, double time, uint32_t duration) {
        double takes = Real(duration);
        if (takes < toSeconds)
            takes = toSeconds;
        ctx.f1.f64 = goal;
        ctx.f2.f64 = Single(time / takes);
        result = Call(ctx, base, real_approach, volume);
    };
    // Counts a wait down to 0
    auto countDown = [&](uint32_t wait) {
        const int32_t left = int32_t(Load32(wait));
        if (left > 0)
            Store32(wait, left - passed > 0 ? uint32_t(left - passed) : 0);
        return Load32(wait) == 0;
    };

    // Is a level running, and is it a campaign level (1) or multiplayer (2)?
    const uint32_t game = objects::TlsSlot(ctx, kGame);
    const bool running = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    const uint32_t mode = running ? Load32(game + 16) : 0;
    if (mode == 1)
    {
        if (Load8(game + 63521) != 0)
        {
            // The level is ending: after a wait, down to silence
            if (Load32(state + 624) == kNone)
                Store32(state + 624, uint32_t(objects::TruncateToInt32(Single(Real(state + 628) * Real(0x820336F0)))));
            if (countDown(state + 624))
                approach(Real(kZero), seconds, state + 632);
            return result;
        }
        // Something else keeps it quiet
        result = Call(ctx, base, game_is_interrupted);
        if (True(result))
            return result;
        // After a wait, up again. The time that was still waited doesn't count
        double waited = Real(kZero);
        const int32_t left = int32_t(Load32(state + 620));
        if (left > 0)
            waited = Single(Single(double(left)) * toSeconds);
        if (countDown(state + 620))
        {
            approach(Real(kOne), Single(Real(state + 608) - waited), state + 636);
            Store32(state + 624, kNone);
        }
        return result;
    }
    if (mode == 2 && True(result = Call(ctx, base, game_is_playback)))
    {
        // A film that is still on its way to the place where it should go on is silent
        result = Call(ctx, base, game_or_film_position_get);
        if (result != kNone && int32_t(Load32(kFilmTick)) < int32_t(result))
            StoreFloat(volume, Real(kZero));
        else
            approach(Real(kOne), Real(state + 608), state + 636);
        return result;
    }
    // No level: all sounds as they are
    StoreFloat(volume, Real(kOne));
    return result;
})
