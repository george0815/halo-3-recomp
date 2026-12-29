// How creatures get to a goal (finding a way there, and how far it is from somebody), going through groups of creatures, and the small steps that
// move objects: which weapon comes next, which movement may begin, how vehicles move, and what pulls a body down.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820B8070, object_get_aim_point);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CCBF8, group_find_used_hints);
H3_GAME_FUNCTION(820CCF60, actor_wish_get_goal);
H3_GAME_FUNCTION(820CD3D8, actor_get_path_settings);  // actor_get_movement
H3_GAME_FUNCTION(820CD5F0, path_search_prepare);
H3_GAME_FUNCTION(820CD758, path_search_start);
H3_GAME_FUNCTION(820CD968, path_search_get_way);
H3_GAME_FUNCTION(820CE180, path_node_find);
H3_GAME_FUNCTION(820D0FB8, actor_update_player_in_path);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(820D3370, flock_delete);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DC038, motor_state_find_task);  // emitter_find_type
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);
H3_GAME_FUNCTION(820E9AD8, body_store_positions);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820EBE68, creature_slope_slow);
H3_GAME_FUNCTION(820EC098, physics_body_part_add_velocity);
H3_GAME_FUNCTION(820ED628, object_start_overlay_animation);
H3_GAME_FUNCTION(820EEB00, object_get_motion_part);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(82195C50, vehicle_change_contact_speed);
H3_GAME_FUNCTION(823291B0, unit_may_hold_weapon);
H3_GAME_FUNCTION(823556B0, unit_get_weapon_flags);
H3_GAME_FUNCTION(823557A8, unit_stimulus_is_active);
H3_GAME_FUNCTION(8236FF40, tank_get_function_value);
H3_GAME_FUNCTION(82370C30, vehicle_overlay_animations_play);
H3_GAME_FUNCTION(82370E88, car_get_function_value);
H3_GAME_FUNCTION(82372388, unit_seat_animation_play2);
H3_GAME_FUNCTION(823727B8, plane_get_function_value);  // object_get_function_value
H3_GAME_FUNCTION(82373A70, unit_seat_animation_play);
H3_GAME_FUNCTION(82373B80, object_get_physics_function_value);
H3_GAME_FUNCTION(82376DA0, object_update_two_axis_animations);
H3_GAME_FUNCTION(82376F48, function_value_from_byte_quads);
H3_GAME_FUNCTION(823784D0, vehicle_update_speed_animations);
H3_GAME_FUNCTION(82378690, chopper_get_function_value);
H3_GAME_FUNCTION(825061D8, ai_reference_iterator_new);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(8250CCC8, object_marker_point_get);
H3_GAME_FUNCTION(82515870, actor_has_arrived);
H3_GAME_FUNCTION(825160A8, actor_check_ordered_way);
H3_GAME_FUNCTION(825182D8, actor_check_target_reached);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(8255C5B8, flock_tick);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82563808, actor_prop_set_noticed);
H3_GAME_FUNCTION(8256F510, actor_plan_way);
H3_GAME_FUNCTION(8263B5A0, havok_body_is_awake);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;


    // The way that a creature goes now, a part of it {(bool) there is one, +1 .., +2 .., ..}, and about it
    constexpr uint32_t kWay = 1836, kWayState = 1828, kDestination = 1724;
    enum : uint32_t { kNoWay = 0, kHasWay = 1, kIsThere = 2, kFoundNone = 3 };

    // Two numbers that mean "no place"
    constexpr uint32_t kNoPlace = 0x8272D274, kNoOrderedPlace = 0x8272D278;

    // The four things that an object can do at once, 28 bytes each {task, +4 action, +8 state, +12 (bool) it was told to end, .., +24 bits, +26
    // (bool)}
    constexpr uint32_t kSlotSize = 28;
}

// Tells how brave a group is by the task that it has in the mission.
//   In:  r3 one of its creatures
//   Out: r3 = 1 while the task is on its first stage, 2 on the second, 0 otherwise
// (name unconfirmed)
H3_REPLACE_INT(820CB558, actor_get_task_stage, {
    constexpr uint32_t kSquadSize = 176, kObjectiveSize = 10, kTaskSize = 56;
    const uint32_t actor = Actor(ctx, ctx.r3.u32), squad = Load32(actor + 48);
    GuestFrame frame(ctx, base, 16);
    // It needs a squad, and one of at least two
    if (squad == kNone || Short(actor + 770) <= 1)
        return 0;
    const uint32_t entry = TlsElement(ctx, tls::kSquads, squad, kSquadSize);
    // Its squad has a task in the mission {.., +96 which goal, +98 which task of it}
    if (!True(Call(ctx, base, objective_task_reference_valid, entry)))
        return 0;
    // All tasks of the mission are in one table, and each goal knows its first one
    const uint32_t firstTask = Load16(Element(TlsSlot(ctx, tls::kObjectives), Load16(entry + 96), kObjectiveSize) + 2);
    const int32_t task = int16_t(firstTask + Load16(entry + 98));
    const int32_t stage = Short(TlsSlot(ctx, tls::kTaskRecords) + uint32_t(task) * kTaskSize + 48);
    return stage == 0 ? 1 : stage == 1 ? 2 : 0;
})

// Looks after how a creature gets to its goal: when there is a new one it finds a way, straight or around things. Then it says so to those who want
// to know it.
//   In:  r3 creature; r4 (bool) it is the first time in this tick; r5 a search for a way that somebody has begun, or 0
//   Out: r3 (bool) all is well: it has a way, or needs none
// (name unconfirmed)
H3_REPLACE_INT(820CC5B0, creature_find_way_and_tell, {
    enum : int32_t { kToPlace = 3, kToSomebody = 4 };  // kinds of goals
    enum : uint32_t { kNeedsSearch = 0, kGoesStraight = 1 };
    constexpr uint32_t kPropSize = 60, kIsShort = 0x10000000, kPointSize = 36;
    constexpr uint32_t kThree = 0x820242D4, kTen = 0x82022850, kFlees = 27;
    const uint32_t handle = ctx.r3.u32, begunSearch = ctx.r5.u32;
    const bool isFirst = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 336);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    const uint32_t actor = Actor(ctx, handle);
    // {kind, +2 bits, +4 place or prop, .., +24 which object is in the way anyway, ..}
    const uint32_t destination = actor + kDestination, way = actor + kWay;
    const auto ForgetWay = [&] {
        Store8(way, 0);
        Store32(actor + 1892, kNone);
        Store16(actor + 1896, 0);
        Store16(actor + kWayState, kNoWay);
    };
    const auto ForgetGoal = [&] {
        ForgetWay();
        Store16(actor + 2012, 0);
        Store16(actor + 2014, 0);
        Call(ctx, base, destination_initialize, destination);
    };

    uint32_t isWell = 1;
    bool isNear = false;  // the way ends right at the goal
    const auto FindWay = [&] {
        const uint32_t kindAt = frame.Address(0), from = frame.Address(16), point = frame.Address(128);
        // Forget the old way, and find out where the goal is and how it can be reached
        Call(ctx, base, group_find_used_hints, handle, from);
        ForgetWay();
        isWell = Call(ctx, base, actor_wish_get_goal, destination, handle, point, kindAt);
        if (!True(isWell))
            return;
        // Follows the way that a search has found
        const auto TakeWayFrom = [&](uint32_t search) {
            isWell = Call(ctx, base, path_search_get_way, handle, search, way);
            if (!True(isWell))
                return false;
            Call(ctx, base, actor_update_player_in_path, handle, search);
            isNear = Real(search + 152) == zero;
            return true;
        };
        const uint32_t kind = Load32(kindAt);
        if (kind == kGoesStraight)
        {
            // Things that may be in the way: the vehicle in which the goal sits
            uint32_t allowed = kNone, place = Load32(kNoPlace);
            if (Short(destination) == kToPlace)
                place = Load32(destination + 4);
            else if (Short(destination) == kToSomebody)
                for (uint32_t next = Load32(TlsElement(ctx, kProps, Load32(destination + 4), kPropSize) + 16); next != kNone;)
                {
                    allowed = next;
                    next = Load32(Data(ctx, next) + 16);
                }
            if (const uint32_t given = Load32(destination + 24); given != kNone)
                allowed = given;
            const uint32_t vehicle = Load32(actor + 904);
            Call(ctx, base, object_get_aim_point, vehicle != kNone ? vehicle : Load32(actor + 20), from);
            const uint32_t corners = begunSearch != 0 ? begunSearch + 0x280EA : 0;
            isWell = Call(ctx, base, actor_plan_way, handle, destination, from, point, place, corners, allowed, way);
            isNear = isNear || True(isWell);
        }
        else if (kind != kNeedsSearch)
            isWell = 0;
        else if (begunSearch != 0 && Short(begunSearch + 178) > 0)
        {
            Copy(begunSearch + 80, point, kPointSize);
            Store8(begunSearch + 116, 1);
            TakeWayFrom(begunSearch);
        }
        else
        {
            // {.., +8 which object may be in the way, .., +32 a danger: place, +44 its object, +48 and +52 how far, +56 how bad, +71 and +72 (bool)}
            const uint32_t settings = frame.Address(48), more = frame.Address(176), searchAt = frame.Address(0), last = actor + 2012;
            isWell = 0;
            Call(ctx, base, actor_get_path_settings, handle, settings);
            if (const uint32_t given = Load32(destination + 24); given != kNone)
                Store32(settings + 8, given);
            if (Short(actor + 1220) > 0 && Load8(actor + 1227) == 0)
            {
                const double reach = Real(actor + 1240);
                Store8(settings + 72, 1);
                Store8(settings + 71, 1);
                StoreFloat(settings + 56, Real(kTen));
                StoreFloat(settings + 48, reach);
                Store32(settings + 44, Load32(actor + 1228));
                StoreFloat(settings + 52, reach);
                Copy(settings + 32, actor + 1244, 12);
            }
            Call(ctx, base, actor_get_pathfinding_settings, handle, more);
            const uint32_t search = Call(ctx, base, shared_buffer_take);
            Store32(searchAt, search);
            Call(ctx, base, path_search_prepare, settings, search, last, 0u, more, from);
            Copy(search + 80, point, kPointSize);
            Store8(search + 116, 1);
            if (!True(Call(ctx, base, path_search_start, search)))
                Copy(last, search + 120, 28);
            else if (!TakeWayFrom(search) && Load8(way + 2) != 0 && Load16(destination) == kToPlace)
                Call(ctx, base, actor_recent_value_add, handle, Load32(destination + 4), 0u);  // this place can't be reached
            Call(ctx, base, shared_buffer_release, searchAt);
        }
        Store8(actor + 1830, 1);
    };

    // It can't go anywhere now, or it moves in another way (+1621): what each means isn't known for sure
    if (Load8(actor + 916) != 0)
    {
        ForgetGoal();
        isWell = 0;
    }
    else if (Load8(actor + 1621) == 0)
    {
        // It was there already: is it still near enough (three times as far as usual)?
        const auto IsStillThere = [&] {
            if (Load16(actor + kWayState) != kIsThere)
                return false;
            Call(ctx, base, actor_get_destination_radius, handle);
            ctx.f1.f64 = Single(ctx.f1.f64 * Real(kThree));
            return True(Call(ctx, base, actor_has_arrived, handle));
        };
        if (IsStillThere())
            Call(ctx, base, actor_check_target_reached, handle, 0u);
        // No goal
        else if (Load16(destination) == 0)
            ForgetGoal();
        else
        {
            FindWay();
            if (True(isWell))
            {
                Store16(actor + kWayState, kHasWay);
                Store16(actor + 2054, 0);
            }
            else
            {
                // No way there. The number of failures decides later whether it gives up
                Store8(way, 0);
                Store16(actor + kWayState, kFoundNone);
                Store16(actor + 1832, Load16(actor + 1832) + 1);
            }
        }
    }

    if (isFirst)
    {
        // For a short way it doesn't run
        const auto IsShort = [&] {
            if (!True(isWell) || Load8(actor + 834) != 0 || int16_t(Call(ctx, base, actor_find_behavior_depth, handle, kFlees)) != -1)
                return false;
            const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
            if (movement == 0)
                return false;
            const double shortWay = Real(movement + 40);
            if (shortWay < zero || Load8(actor + 1837) == 0)
                return false;
            Call(ctx, base, actor_path_get_length, handle, kNone);
            return ctx.f1.f64 != zero && ctx.f1.f64 < shortWay;
        };
        const bool isShort = IsShort();
        // Other parts of the game look at this bit
        const uint32_t bits = Load32(actor + 1720);
        Store32(actor + 1720, isShort ? bits | kIsShort : bits & ~kIsShort);
    }

    // Tells those who want to know it
    if (Short(destination) == kToPlace)
    {
        const uint32_t place = Load32(destination + 4);
        if (isFirst && (Load16(destination + 6) & 0x8000) == 0 && place != Load32(kNoOrderedPlace))
            Call(ctx, base, actor_check_ordered_way, handle, place);
    }
    else if (Short(destination) == kToSomebody && (!True(isWell) || isNear))
        Call(ctx, base, actor_prop_set_noticed, handle, Load32(destination + 4), True(isWell) ? 0u : 1u, 1u);
    return isWell;
})

// How near does a way pass by an object?
//   In:  r3 a search for a way {.., +12 where it begins, .., +180 its points, 68 bytes each {.., +2 the point before it, .., +24 place}}; r4 its end;
//        r5 at which point it ends; r6 the object
//   Out: f1 = the distance, or the largest number if there is no way
// (name unconfirmed)
H3_REPLACE_FLOAT(820D10F0, way_get_distance_to_object, {
    constexpr uint32_t kPoints = 180, kPointSize = 68;
    const uint32_t search = ctx.r3.u32, end = ctx.r4.u32, last = ctx.r5.u32, object = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t point = frame.Address(0), before = frame.Address(16), step = frame.Address(32), place = frame.Address(48);
    // Which point of the search belongs to the end?
    int32_t index = int16_t(Call(ctx, base, path_node_find, search, last));
    // The way is looked at from its end, since each point only knows the one before
    Call(ctx, base, ai_point_get_world_position, end, before);
    Call(ctx, base, object_get_origin, object, place);
    const double most = Real(kLargest);
    double nearest = most;
    // From the end to the beginning, one straight part after the other
    while (index != -1)
    {
        const uint32_t entry = search + kPoints + uint32_t(index) * kPointSize, at = index == 0 ? search + 12 : entry + 24;
        const uint32_t on = Load16(at + 12);  // a point on something that moves
        if (on == 0xFFFF || !True(Call(ctx, base, object_marker_point_get, on, at, point)))
            Copy(point, at, 12);
        // How far is the object from this part?
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(step + axis, Single(Real(point + axis) - Real(before + axis)));
        Call(ctx, base, point_segment_distance_squared, place, before, step);
        Copy(before, point, 12);
        if (!(ctx.f1.f64 > nearest))
            nearest = ctx.f1.f64;
        index = Short(entry + 2);
    }
    return nearest == most ? most : Single(std::sqrt(nearest));
})

// Looks after the flocks (birds, fish and other small animals): lets new animals appear in them, and then moves all.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D30C8, flocks_update, {
    constexpr uint32_t kFlockSize = 72;
    GuestFrame frame(ctx, base, 80);
    const uint32_t scenario = Load32(kScenario), search = frame.Address(0);
    const auto AiIsOn = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };
    // Does something with each flock, as long as creatures may act at all
    const auto ForEachFlock = [&](auto&& Do) {
        if (AiIsOn())
            BeginTableSearch(search + 4, TlsSlot(ctx, tls::kFlocks));
        while (AiIsOn())
        {
            const uint32_t flock = Call(ctx, base, data_iterator_next, search + 4);
            const uint32_t handle = Load32(search + 8);
            Store32(search, flock);
            ctx.r3.u64 = handle;  // also stays there at the end, as in the original
            if (flock == 0)
                break;
            Do(flock, handle);

        }
    };
    // First take away those that are switched off or empty and that the level doesn't want any more
    ForEachFlock([&](uint32_t flock, uint32_t handle) {
        const int32_t which = Short(flock + 2);
        if (Load8(flock + 18) != 0 || Load16(flock + 12) != 0 || which < 0 || which >= int32_t(Load32(scenario + 1548)))
            return;
        if (Load16(Load32(scenario + 1552) + uint32_t(which) * kFlockSize + 66) == 0)
            Call(ctx, base, flock_delete, handle);
    });
    // Then one step of each
    ForEachFlock([&](uint32_t, uint32_t handle) { Call(ctx, base, flock_tick, handle); });
    return ctx.r3.u32;
})

// Begins to go through all creatures that a script means: one, a squad, or several squads.
//   In:  r3 which ones: the upper 3 bits tell what it is; r4 the state of the search {creature, +4 (bool) only one, +5 (bool) at the end, .., +8
//        search for squads, .., +48 search for creatures in the squad}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D4F60, ai_reference_search_begin, {
    const uint32_t reference = ctx.r3.u32, search = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Nothing is found yet, and it isn't at the end
    Store8(search + 4, 0);
    Store8(search + 5, 0);
    const auto Begin = [&] {
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
            return false;
        switch (reference >> 29)
        {
        case 1:
        case 2:
        case 5:
            // Squads
            Call(ctx, base, ai_reference_iterator_new, reference, search + 8);
            Store8(search + 4, 0);
            Store32(search, kNone);
            if (Call(ctx, base, squad_iterator_next_filtered, search + 8) == 0)
                return false;
            Call(ctx, base, squad_actor_iterator_new, search + 48, Load32(search + 32), 0u);
            return true;
        case 3:
        case 4:
            // One creature
            Store32(search, Call(ctx, base, ai_handle_get_actor, reference));
            Store8(search + 4, 1);
            return true;
        default:
            return false;
        }
    };
    // Nobody is meant, or creatures don't act at all
    if (!Begin())
        Store8(search + 5, 1);
    return ctx.r3.u32;
})

// Moves an object by one tick with the functions of its kind. An object is made of several layers (object, unit, biped ..): first every layer does
// its first step, from the most general one on, and then every layer its second step, the other way round.
//   In:  r3 object
//   Out: r3 (bool) one of them has moved it
// (name unconfirmed)
H3_REPLACE_INT(820D64C8, object_move_by_type, {
    constexpr uint32_t kLayers = 172, kFirstStep = 76, kSecondStep = 80;
    constexpr int32_t kMostLayers = 16;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    // {.., +172 its layers, up to 16, the most general one first}
    const uint32_t type = Load32(kObjectTypes + uint32_t(int32_t(int8_t(Load8(Data(ctx, object) + 154)))) * 4);
    uint32_t hasMoved = 0;
    // Not every layer has such a step
    const auto Do = [&](uint32_t function) {
        if (function != 0)
            hasMoved |= CallIndirect(ctx, base, function, object) & 0xFF;
    };
    uint32_t layers[kMostLayers];
    int32_t count = 0;
    while (count < kMostLayers)
    {
        const uint32_t layer = Load32(type + kLayers + uint32_t(count) * 4);
        if (layer == 0)
            break;
        layers[count++] = layer;
        Do(Load32(layer + kFirstStep));
    }
    // Back again, from the most special one to the most general one
    while (--count >= 0)
        Do(Load32(layers[count] + kSecondStep));
    return hasMoved;
})

// Finds the memory of one of the channels in which an object's animations are played: its body has one, and some kinds of objects have up to three
// more behind it.
//   In:  r3 object; r4 which channel, 0 to 3
//   Out: r3 = its address, or 0 if the object has none
// (name unconfirmed)
H3_REPLACE_INT(820D76B8, object_get_animation_channel, {
    // {.., +0x20 how many channels, ..}, 300 bytes for each kind; and for each kind of skeleton how large the first one is
    constexpr uint32_t kChannelCounts = 0x8279D478, kKindSize = 300, kHeaderSize = 88, kFixedSize = 0x8273DDF8;
    const uint32_t entry = ObjectEntry(ctx, ctx.r3.u32), which = ctx.r4.u32, data = Load32(entry + 12);
    const uint32_t kind = Load32(Load32(kObjectTypes + Load8(entry + 3) * 4) + 20);
    const int32_t count = kind == kNone ? 0 : int32_t(int16_t(Load32(kChannelCounts + kind * kKindSize)));
    // The first one is as large as its kind of skeleton says; the others all have the same size
    const uint32_t first = data + uint32_t(Short(data + 336));
    const auto SizeOfFirst = [&] {
        const uint32_t skeleton = Load32(first + 116);
        return Load32((skeleton > 2 ? 0 : kMixingBoards + skeleton * kKindSize) + 28);
    };
    switch (which)
    {
    case 0:
        return first;
    case 1:
        return count <= 2 ? 0 : first + SizeOfFirst() + (Load32(kFixedSize) + kHeaderSize) * 2;
    case 2:
        return count <= 0 ? 0 : first + SizeOfFirst() + kHeaderSize * 2;
    case 3:
        return count <= 1 ? 0 : first + SizeOfFirst() + Load32(kFixedSize) + kHeaderSize * 2;
    default:
        return 0;
    }
})

// How well does an object fit to another one? When a place is given, it must be in that; otherwise it must be nearer than ten units.
//   In:  r3 {.., +32 the place, or -1}; r4 and r5 the objects
//   Out: f1 = a number: the higher, the better; 0 if it doesn't fit
// (name unconfirmed)
H3_REPLACE_FLOAT(820D7C60, object_pair_get_fitness, {
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0
    const uint32_t volume = Load32(ctx.r3.u32 + 32), data = Data(ctx, ctx.r4.u32), place = Data(ctx, ctx.r5.u32) + 32;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    if (volume != kNone && !True(Call(ctx, base, marker_volume_contains_point, volume, place)))
        return Real(kZero);
    const double x = Single(Real(data + 32) - Real(place)), y = Single(Real(data + 36) - Real(place + 4));
    const double z = Single(Real(data + 40) - Real(place + 8));

    const double square = Single(y * y + Single(x * x + Single(z * z)));
    if (volume != kNone)
        return square;
    return square < Real(kHundred) ? Single(Real(kHundred) - square) : Real(kZero);
})

// Chooses the weapon that a unit takes next.
//   In:  r3 unit; r4 passed on; r5 the present weapon's place, 0 to 3, or -1; r6 1 the next one, -1 the one before, 0 the one that was used last
//   Out: r3 = the place of the weapon, or -1
// (name unconfirmed)
H3_REPLACE_INT(820D9470, unit_choose_next_weapon, {
    constexpr int32_t kPlaces = 4;
    constexpr uint32_t kWeapons = 608, kUsedAt = 624, kHasPriority = 1u << 3 | 1u << 13;  // the last ones are bits of the weapon's tag
    const uint32_t unit = ctx.r3.u32, stand = ctx.r4.u32, data = Data(ctx, unit);
    const int32_t present = ctx.r5.s16, direction = ctx.r6.s16;
    GuestFrame frame(ctx, base, 128);
    const int32_t first = present == -1 ? 0 : int16_t((direction + present + kPlaces) % kPlaces);
    int32_t best = -1, bestTime = 0;
    bool bestHasPriority = false;
    // Go once around all four places
    int32_t place = first;
    do
    {
        const uint32_t weapon = Load32(data + kWeapons + uint32_t(place) * 4);
        if (weapon != kNone && True(Call(ctx, base, unit_may_hold_weapon, unit, stand, weapon)) && place != int8_t(Load8(data + 603)))
        {
            const int32_t usedAt = int32_t(Load32(data + kUsedAt + uint32_t(place) * 4));
            const uint32_t tag = TagData(Load32(Data(ctx, Load32(data + kWeapons + uint32_t(place) * 4))));
            const bool hasPriority = (Load32(tag + 428) & kHasPriority) != 0;
            // Some weapons (those with one of two bits) come before all others; else the one that was used last, if that is wanted
            const bool isBetter = best == -1 || (!bestHasPriority && (hasPriority || (direction == 0 && usedAt > bestTime)));
            if (isBetter)
            {
                best = place;
                bestTime = usedAt;
                bestHasPriority = hasPriority;
            }
        }
        place = int16_t((place + (direction < 0 ? kPlaces - 1 : 1)) % kPlaces);
    } while (place != first);
    return uint32_t(best);
})

// Plays the animations of a vehicle that belong to its way of moving: wheels, tracks, wings ..
//   In:  r3 the state of that in the vehicle; r4 vehicle; r5 to r8 and f1 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820DB930, vehicle_update_animations_by_type, {
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32, fourth = ctx.r7.u32, fifth = ctx.r8.u32;
    const double number = ctx.f1.f64;
    GuestFrame frame(ctx, base, 32);
    const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    // Each function gets everything just as it came
    const auto Play = [&](auto& function) {
        ctx.f1.f64 = number;
        return Call(ctx, base, function, state, vehicle, second, third, fourth, fifth);
    };
    // 1 car, 2 plane, 3 scout such as the Ghost, 4 fighter such as the Banshee, 7 flyer that rises straight up (Hornet), 8 chopper
    switch (kind)
    {
    case 1:
        return Play(vehicle_overlay_animations_play);
    case 2:
        return Play(object_start_overlay_animation);
    case 3:
        return Play(unit_seat_animation_play2);
    case 4:
        return Play(unit_seat_animation_play);
    case 7:
        return Play(object_update_two_axis_animations);
    case 8:
        return Play(vehicle_update_speed_animations);
    // Tanks, turrets and the others have none of their own
    default:
        return kind;
    }
})

// Gives a value of a vehicle by its name, for effects and moving parts: its speed, how far it turns, and so on. Each way of moving has its own
// values.
//   In:  r3 the state of its movement; r4 vehicle; r5 the value's name; r6 where to put it; r7 where to put more
//   Out: r3 (bool) there is such a value
// (name unconfirmed)
H3_REPLACE_INT(820DC638, vehicle_movement_get_value, {
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, name = ctx.r5.u32, out = ctx.r6.u32, more = ctx.r7.u32;
    const double number = ctx.f1.f64;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    // Each function gets everything just as it came
    const auto Get = [&](auto& function) {
        ctx.f1.f64 = number;
        return Call(ctx, base, function, state, vehicle, name, out, more);
    };
    // 0 tank, 1 car, 2 plane, 3 scout such as the Ghost, 4 fighter such as the Banshee, 7 flyer that rises straight up (Hornet), 8 chopper
    switch (kind)
    {
    case 0:
        return Get(tank_get_function_value);
    case 1:
        return Get(car_get_function_value);
    case 2:
        return Get(object_get_motion_part);
    case 3:
        return Get(plane_get_function_value);
    case 4:
        return Get(object_get_physics_function_value);
    case 7:
        return Get(function_value_from_byte_quads);
    case 8:
        return Get(chopper_get_function_value);
    // Turrets (5), the mantis (6) and the guardian (9) have no values
    default:
        return kind == 5 || kind == 6 || kind == 9 ? 0 : kind;
    }
})

// May an object begin with an action now, or does it do something more important? Every action has a rank; one with a higher rank may interrupt
// others.
//   In:  r3 object; r4 the action; r5 which of its slots the action needs, one bit each
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(820DD5B0, motor_action_may_begin, {
    constexpr uint32_t kActions = 0x8273CD88, kSlots = 354, kSlotCount = 4;  // {.., +4 rank, +6 bits}, 8 bytes each
    constexpr int32_t kActionCount = 84;
    enum : uint32_t { kBreaksEqual = 1, kGivesWay = 2, kEndsEarly = 4 };          // bits of an action
    const uint32_t object = ctx.r3.u32, needed = ctx.r5.u32;
    const int32_t action = ctx.r4.s32;
    const uint32_t data = Data(ctx, object), slots = data + uint32_t(Short(data + kSlots));
    GuestFrame frame(ctx, base, 80);
    // Two marks of what it holds matter for what its slots do
    Call(ctx, base, unit_get_weapon_flags, object, frame.Address(1), frame.Address(0));
    const uint32_t secondFlag = Load8(frame.Address(0)), firstFlag = Load8(frame.Address(1));
    const auto MayInterrupt = [&](int32_t present, uint32_t channelBits) {
        const bool isLocked = (channelBits & 1) != 0, isAtEnd = (channelBits >> 4 & 1) != 0;
        // Nothing is done there, so all is allowed
        if (present == -1)
            return true;
        if (action == -1)
            return false;
        if (action >= kActionCount || present >= kActionCount)
            return true;
        const uint32_t now = kActions + uint32_t(present) * 8, next = kActions + uint32_t(action) * 8, bits = Load16(now + 6);
        if ((bits & kEndsEarly) != 0 && isAtEnd)
            return true;
        // The higher rank wins. With the same rank it depends on what the bits of both say
        if (Short(now + 4) != Short(next + 4))
            return Short(now + 4) < Short(next + 4);
        if ((Load16(next + 6) & kBreaksEqual) == 0)
            return false;
        return (bits & kGivesWay) == 0 || !isLocked;
    };
    for (uint32_t i = 0; i < kSlotCount; ++i)
    {
        const uint32_t slot = slots + i * kSlotSize;
        const bool isUsed = Load32(slot) != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0;
        if (!isUsed || int16_t(Load16(slot + 24) & needed) == 0)
            continue;
        // Is something still going on there?
        if (!True(Call(ctx, base, unit_stimulus_is_active, object, slot, i, firstFlag, secondFlag)))
            continue;
        const uint32_t channel = Call(ctx, base, object_get_animation_channel, object, i);
        if (!MayInterrupt(int32_t(Load32(slot + 4)), Load16(channel + 48)))
            return 0;
    }
    return 1;
})

// Ends what an object does in one of its slots, because something else begins there. The task and the action are told so.
//   In:  r3 object; r4 the slot; r5 (bool) the animation ends as well; r6 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820DD8D8, motor_slot_interrupt, {
    constexpr uint32_t kActions = 0x8273CC38;  // for each action where its functions are
    const uint32_t object = ctx.r3.u32, slot = ctx.r4.u32, endsAnimation = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const auto EndAnimation = [&] {
        if (True(endsAnimation))
            Call(ctx, base, animation_state_initialize, Call(ctx, base, object_get_definition_of_record, object, slot));
    };
    if (Load8(slot + 12) != 0)
    {
        EndAnimation();  // it is just being ended
        return ctx.r3.u32;
    }
    // The task's function for its end, and after it the one of the action. +12 says meanwhile that it is being ended
    const uint32_t task = Call(ctx, base, motor_state_find_task, Load32(kMotorStates + Load32(slot + 8) * 4), Load32(slot));
    Store8(slot + 12, 1);
    if (task != 0)
        if (const uint32_t onEnd = Load32(task + 24); onEnd != 0)
            CallIndirect(ctx, base, onEnd, object, slot, endsAnimation);
    if (const uint32_t action = Load32(slot + 4); action != kNone)
        if (const uint32_t onEnd = Load32(Load32(kActions + action * 4) + 16); onEnd != 0)
            CallIndirect(ctx, base, onEnd, object, action);
    EndAnimation();
    // Now the slot is free
    Store32(slot, kNone);
    Store32(slot + 4, kNone);
    Store32(slot + 8, kNone);
    Store16(slot + 24, 0);
    Store8(slot + 12, 0);
    return ctx.r3.u32;
})

// Prepares a body for the next step of the physics: keeps it from being too fast, and lets it fall.
//   In:  r3 the body {.., +4 bits, +8 its object, .., +32 its parts, 72 bytes each {.., +64 the body in the physics}, +36 how many}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820DF3F0, physics_body_prepare_step, {
    constexpr uint32_t kIsActive = 1u << 3, kHasNoGravity = 1u << 1;
    constexpr uint32_t kVehicle = 0x2, kItems = 0xC;  // kinds of objects, one bit each
    constexpr uint32_t kPartSize = 72, kFixed = 6, kMovedByKeys = 7;
    constexpr uint32_t kMostSpeed = 0x82022BA4, kMostTurn = 0x82033B90;  // 100 and 50
    const uint32_t body = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    ppc::FlushModeOff flushModeOff(ctx);
    // A body that lies still stays as it is
    if ((Load32(body + 4) & kIsActive) == 0 || !True(Call(ctx, base, physics_any_body_is_active, body)))
        return ctx.r3.u32;
    const double zero = Real(kZero);
    const uint32_t fall = frame.Address(8);
    // How much faster it falls after one tick
    StoreFloat(fall, zero);
    StoreFloat(fall + 4, zero);
    StoreFloat(fall + 8, -Single(Real(TlsSlot(ctx, kGameTime) + 8) * Real(TlsSlot(ctx, tls::kPhysicsConstants))));
    // What hangs on it must move, too
    Call(ctx, base, object_family_wake, Load32(body + 8));
    if ((Load32(body + 4) & kHasNoGravity) == 0)
    {
        // Vehicles have their own gravity, things on a slope slide less, and a kind of game may change all of it
        const uint32_t object = Load32(body + 8), kind = ShiftBit(Load8(ObjectEntry(ctx, object) + 3));
        if ((kind & kVehicle) != 0)
            if (const uint32_t data = Data(ctx, object); Real(data + 684) != zero)
            {
                const double scale = Real(TagData(Load32(data)) + 944);
                for (uint32_t axis = 0; axis < 12; axis += 4)
                    StoreFloat(fall + axis, Single(scale * Real(fall + axis)));
                Call(ctx, base, vehicle_change_contact_speed, data + 1112, object, fall);
            }
        if ((kind & kItems) != 0)
            Call(ctx, base, creature_slope_slow, Load32(body + 8), fall);
        // (The rules may say how heavy a player is)
        if (Call(ctx, base, multiplayer_engine_get) != 0)
        {
            const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
            CallMethod(ctx, base, engine, 212, Load32(body + 8), fall);
        }
    }
    for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
    {
        const uint32_t part = uint32_t(i), speed = frame.Address(24), turn = frame.Address(40);
        const auto Physics = [&] { return Load32(Load32(body + 32) + part * kPartSize + 64); };
        const auto IsTooLong = [&](uint32_t vector, uint32_t most) {
            ctx.f1.f64 = Real(most);
            return True(Call(ctx, base, vector3d_clamp_length, vector));
        };
        // Not faster than 100, and not turning faster than 50
        if (Load8(Physics() + 168) != kFixed)
        {
            Call(ctx, base, physics_body_part_get_velocity, body, part, speed);
            Call(ctx, base, physics_body_part_get_angular_velocity, body, part, turn);
            if (IsTooLong(speed, kMostSpeed))
                Call(ctx, base, body_part_set_speed, body, part, speed);
            if (IsTooLong(turn, kMostTurn))
                Call(ctx, base, body_part_push, body, part, turn);
        }
        Call(ctx, base, body_store_positions, body, part);
        const uint32_t isAwake = Call(ctx, base, havok_body_is_awake, frame.Address(0), Physics());
        if (Load8(isAwake) == 0 || (Load32(body + 4) & kHasNoGravity) != 0)
            continue;
        if (const uint32_t moves = Load8(Physics() + 168); moves != kFixed && moves != kMovedByKeys)
            Call(ctx, base, physics_body_part_add_velocity, body, part, fall);
    }
    return ctx.r3.u32;
})
