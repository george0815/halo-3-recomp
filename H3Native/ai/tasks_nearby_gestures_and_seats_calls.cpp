// Tasks that begin near each other, what an actor sees and is shot by, small commands to a unit, actors in vehicles, and finding a place in the
// walkable surfaces.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/string_names.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AA268, squad_iterator_next);
H3_GAME_FUNCTION(820AAB70, scenario_tree_query_new);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFE20, actor_get_perception_properties);
H3_GAME_FUNCTION(820B2420, bsp2d_find_leaf_large);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(824FBA58, command_script_order_begin);
H3_GAME_FUNCTION(824FDF70, actor_create_for_unit);
H3_GAME_FUNCTION(82500580, actor_set_team);
H3_GAME_FUNCTION(825006F0, actor_set_active);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(82503138, actor_change_squad);
H3_GAME_FUNCTION(82510700, ai_task_begin_now);
H3_GAME_FUNCTION(82510C10, ai_task_get_middle);
H3_GAME_FUNCTION(82513B38, actor_notice_danger);
H3_GAME_FUNCTION(82513DD8, actor_note_target_seen);
H3_GAME_FUNCTION(82514268, actor_notice_shot);
H3_GAME_FUNCTION(82515218, destination_record_set_point);
H3_GAME_FUNCTION(8251DA98, place_is_free_of_friends);
H3_GAME_FUNCTION(8254E4F8, squad_get_distance_to_actor);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::ForgetDestination;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kNoPoint = 0x8272D274;
    constexpr uint32_t kForwards = 0x8203AACC;  // (1, 0, 0)
    constexpr uint32_t kObjectiveStateSize = 10, kTaskStateSize = 56;
    constexpr uint32_t kObjectiveSize = 20, kTaskSize = 204;

    uint32_t Extended(uint32_t value) { return uint32_t(int32_t(int16_t(value))); }

    bool ActorsAreOn(const PPCContext& ctx) { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; }

    // What is known now about a task: {+0 when it began, or -1, +8 its order, +10 flags, +20 when it was done, +28 how many actors}
    uint32_t TaskState(const PPCContext& ctx, uint32_t objective, uint32_t task)
    {
        const uint32_t first = Load16(TlsElement(ctx, tls::kObjectives, objective, kObjectiveStateSize) + 2);
        return TlsSlot(ctx, tls::kTaskRecords) + Extended(first + task) * kTaskStateSize;
    }

    // Two directions point away from each other
    bool AreOpposite(uint32_t a, uint32_t b)
    {
        const double x = Single(LoadFloat(a) * LoadFloat(b));
        const double xy = Single(Real(a + 4) * Real(b + 4) + x);
        return Single(Real(a + 8) * Real(b + 8) + xy) < Real(kZero);
    }
    // The same, added up in another order, which changes how it is rounded
    bool AreOppositeFromZ(uint32_t a, uint32_t b)
    {
        const double z = Single(LoadFloat(a + 8) * LoadFloat(b + 8));
        const double yz = Single(Real(a + 4) * Real(b + 4) + z);
        return Single(Real(a) * Real(b) + yz) < Real(kZero);
    }

    // Tells a unit to do something: 52 bytes that begin with what it is
    uint32_t BeginAction(uint32_t action, uint32_t what)
    {
        for (uint32_t i = 0; i < 52; i += 4)
            Store32(action + i, 0);
        Store32(action, what);
        return action;
    }
}

// When a task of the level's plan begins, the tasks within 10 units that wait for the same team begin too.
//   In:  r3 objective: the plan (2 bytes)
//        r4 task: which task of it (2 bytes)
//        r5 team: whose it is (2 bytes)
//        r6 order: its order; only tasks that come before it can begin (2 bytes)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825107E8, task_begin_others_nearby, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kNear = 0x82022BA4, kIsOff = 1 << 2;  // 100, the square of 10
    const uint32_t team = Extended(ctx.r5.u32);
    const int32_t order = ctx.r6.s16;
    GuestFrame frame(ctx, base, 176);
    // A task without places has no middle, so nothing can be near it
    const uint32_t middle = Call(ctx, base, ai_task_get_middle, ctx.r3.u32, ctx.r4.u32), search = frame.Address(0);
    if (middle == 0)
        return 0;
    const uint32_t count = Load32(kScenario) + 1820;
    for (int32_t objective = 0; objective < int32_t(Load32(count)); objective = int16_t(objective + 1))
    {
        const uint32_t entry = Load32(Load32(kScenario) + 1824) + uint32_t(objective) * kObjectiveSize;
        for (int32_t task = 0; task < int32_t(Load32(entry + 8)); task = int16_t(task + 1))
        {
            const uint32_t state = TaskState(ctx, uint32_t(objective), uint32_t(task));
            const uint32_t other = Call(ctx, base, ai_task_get_middle, uint32_t(objective), uint32_t(task));
            // Leave out those that have begun, those without actors, those that come later, and those that are switched off
            if (other == 0 || Load32(state) != kNone || Short(state + 28) <= 0 || Short(state + 8) >= order
                || (Load16(state + 10) & kIsOff) != 0)
                continue;
            // Is there a squad of the team, or of its friends?
            bool hasFriends = false;
            Call(ctx, base, scenario_tree_query_new, search, uint32_t(objective), uint32_t(task), 1u, 1u);
            for (uint32_t squad = Call(ctx, base, squad_iterator_next, search); squad != 0 && !hasFriends;)
            {
                const uint32_t its = uint32_t(Byte(squad + 122));
                hasFriends = its == team || True(Call(ctx, base, teams_are_allied, its, team));
                if (!hasFriends)
                    squad = Call(ctx, base, squad_iterator_next, search);
            }
            if (!hasFriends)
                continue;
            // Is it near enough?
            const double x = Single(LoadFloat(other) - LoadFloat(middle)), y = Single(LoadFloat(other + 4) - LoadFloat(middle + 4));
            const double z = Single(LoadFloat(other + 8) - LoadFloat(middle + 8));
            if (Single(z * z + Single(x * x + Single(y * y))) < LoadFloat(kNear))
                Call(ctx, base, ai_task_begin_now, uint32_t(objective), uint32_t(task));
        }
    }
    return ctx.r3.u32;
})

// Marks a task as done. One that hasn't begun yet will not begin any more.
//   In:  r3 objective: the plan (2 bytes)
//        r4 task: which task of it (2 bytes)
//        r5 (byte): 1 = also a task that never ends by itself
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(825109F8, task_set_done, {
    constexpr uint32_t kNeverEnds = 1 << 4, kIsDone = 1 << 11;
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32;
    // The level's makers can say that a task never ends
    if (!True(ctx.r5.u32))
    {
        const uint32_t tasks = Load32(Load32(Load32(kScenario) + 1824) + Extended(objective) * kObjectiveSize + 12);
        if ((Load16(tasks + Extended(task) * kTaskSize) & kNeverEnds) != 0)
            return objective;
    }
    const uint32_t state = TaskState(ctx, objective, task), flags = Load16(state + 10);
    // Not begun yet: a mark is enough. Otherwise note the time, unless it is known already
    if (Load32(state) == kNone)
    {
        Store16(state + 10, flags | kIsDone);
        Store32(state + 20, kNone);
    }
    else if ((flags & kIsDone) == 0 && Load32(state + 20) == kNone)
        Store32(state + 20, Load32(TlsSlot(ctx, kGameTime) + 12));
    return objective;
})

// Finds the player that is nearest to an actor: one that it knows of, or else any player.
//   In:  r3: the actor
//   Out: r3 = the player's body, or -1
// (name unconfirmed)
H3_REPLACE_INT(825123B8, actor_find_nearest_player, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kHead = names::kHead;  // the name of a marker
    const uint32_t data = Actor(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 176);
    uint32_t nearest = kNone;
    double least = LoadFloat(kLargest);
    // First those that it knows of. The distance is known there, too
    for (uint32_t prop = Load32(data + 100); prop != kNone;)
    {
        const uint32_t entry = TlsElement(ctx, kProps, prop, 60);
        prop = Load32(entry + 36);
        if (Byte(entry + 28) < 1 || Load8(TlsElement(ctx, kTargets, Load32(entry + 12), 196) + 45) == 0)
            continue;
        if (LoadFloat(entry + 52) < least)
        {
            nearest = Load32(entry + 16);
            least = LoadFloat(entry + 52);
        }
    }
    if (nearest != kNone)
        return nearest;

    const uint32_t playerAt = frame.Address(0), search = frame.Address(4), marker = frame.Address(16);
    least = LoadFloat(kLargest);
    // None: take all players
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    for (;;)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(playerAt, player);
        if (player == 0)
            return nearest;
        if (Load32(player + 40) == kNone)
            continue;
        // From the actor's eyes to the player's head
        Call(ctx, base, object_markers_get, Load32(player + 40), kHead, marker, 1u, 0u);
        const double x = Single(LoadFloat(data + 844) - LoadFloat(marker + 96)), y = Single(LoadFloat(data + 848) - LoadFloat(marker + 100));
        const double z = Single(LoadFloat(data + 852) - LoadFloat(marker + 104));
        const double distance = Single(y * y + Single(z * z + Single(x * x)));
        if (distance < least)
        {
            nearest = Load32(player + 40);
            least = distance;
        }
    }
})

// A script orders an actor to look at something.
//   In:  r3 actor: who
//        r4 script: the script that runs
//        r6 target: what to look at, 20 bytes: {its kind, or -1 for nothing, which one, ..}
//        r7 way: in which way, 0 to 20 (2 bytes)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82512878, command_script_look_at, {
    constexpr uint32_t kWays = 0x82024008, kLookOrder = 13, kMostImportant = 5;
    const uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, target = ctx.r6.u32;
    const int32_t way = ctx.r7.s16;
    GuestFrame frame(ctx, base, 48);
    if (actor == kNone || Load32(target) == kNone || way < 0 || way >= 21)
        return script;
    // Where the actor keeps what a script wants it to look at, and what this way of looking means
    const uint32_t look = Actor(ctx, actor) + 1672, wayNow = Load32(kWays + uint32_t(way) * 4);
    // First as if it looked at nothing
    Store32(look, 0);
    Store8(look + 4, 0);
    Store8(look + 5, 0);
    Store16(look + 6, 0);
    Store32(look + 8, 0);
    Copy(look + 12, kZeroVector, 12);
    Store16(look + 24, kNone);
    Store16(look + 26, kNone);
    Store32(look + 28, kNone);
    Copy(look + 32, kForwards, 12);
    Store16(look + 44, kNone);
    Store16(look + 46, kNone);
    Store8(look + 4, 0);
    // Then the order: nothing else it could look at is more important
    Store32(look, kMostImportant);
    Copy(look + 28, target, 20);
    Store32(look + 8, wayNow);
    return Call(ctx, base, command_script_order_begin, script, kLookOrder);
})

// Lets an actor react to something that it has just noticed: it calls out, or it turns around.
//   In:  r3 actor: who
//        r4 prop: what it knows of the other: {.., +2 (byte) how it noticed them: 1 seen, 3 a shot, .., +30 (byte) how well, ..}
//        r5 isNew: 1 = it didn't know of them before (byte)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82513CA8, actor_react_to_noticed, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSeen = 1, kShot = 3;
    const uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32, isNew = ctx.r5.u32;
    const uint32_t data = Actor(ctx, actor), entry = TlsElement(ctx, kProps, prop, 60);
    GuestFrame frame(ctx, base, 64);
    // A shot nearby, or somebody whom it sees well
    if (True(isNew) && Load8(entry + 2) == kShot)
        Call(ctx, base, actor_notice_shot, actor, prop);
    else if (Byte(entry + 30) >= 16)
        Call(ctx, base, actor_note_target_seen, actor, prop, isNew);
    // It only turns to somebody new that it has seen
    if (Load8(entry + 2) != kSeen || !True(isNew) || (Load8(entry + 31) & 1) == 0)
        return ctx.r3.u32;
    // The character's tag says from how near it is startled
    const uint32_t senses = Call(ctx, base, actor_get_perception_properties, actor);
    if (senses == 0)
        return 0;
    if (!(LoadFloat(entry + 52) < LoadFloat(senses + 40)) && Load16(data + 770) != 0)
        return senses;
    // Very near, or the first one: it turns to it
    const uint32_t position = Call(ctx, base, prop_reference_position, entry), direction = frame.Address(0);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(LoadFloat(position + 4 + i) - LoadFloat(data + 856 + i)));
    return Call(ctx, base, actor_notice_danger, actor, 1u, prop, direction);
})

// Has an actor come to the place where it goes, or has it run past it?
//   In:  r3: the actor
//        f1: how near is near enough
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82515870, actor_has_arrived, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kStopsThere = 1 << 2;
    const uint32_t data = Actor(ctx, ctx.r3.u32), here = data + 856, there = data + 1856;
    const double radius = ctx.f1.f64;
    GuestFrame frame(ctx, base, 80);
    const uint32_t first = frame.Address(0), second = frame.Address(16);
    // How far is it still?
    Call(ctx, base, ai_point_distance_squared_to_position, there, here);
    const double distance = ctx.f1.f64;
    const bool mayPass = (Load16(data + 1726) & kStopsThere) != 0;
    if (Load32(data + 904) == kNone && mayPass)
    {
        // On foot: only after the last part of the way, when the place is behind it
        const int32_t part = Byte(data + 1899);
        if (part != Byte(data + 1898) - 1)
            return 0;
        Call(ctx, base, marker_points_vector, part - 1 >= 0 ? data + uint32_t(part) * 28 + 1884 : data + 1840, there, first);
        Call(ctx, base, point_to_marker_point_vector, here, there, second);
        return AreOpposite(second, first) ? 1 : 0;
    }
    // In a vehicle, or without this rule, the distance decides
    if (distance < Single(radius * radius))
        return 1;
    if (!mayPass)
        return 0;
    // A little farther away is enough if it moves away from it
    const double farther = Single(radius + LoadFloat(kHalf));
    if (!(distance < Single(farther * farther)))
        return 0;
    Call(ctx, base, point_to_marker_point_vector, here, there, second);
    Call(ctx, base, object_get_velocities, Load32(data + 20), first, 0u);
    return AreOppositeFromZ(second, first) ? 1 : 0;
})

// Lets an actor stay where it is: as its destination, or without one.
//   In:  r3 the actor
//   Out: r3 = 1 if it could
// (name unconfirmed)
H3_REPLACE_INT(82515F70, actor_stay_here, {
    constexpr uint32_t kSearches = 4, kStopsThere = 1 << 2;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 176);
    if (Load16(data + 908) == kSearches && (Load32(data + 1720) & 1) != 0)
    {
        const uint32_t point = frame.Address(0), destination = frame.Address(16);  // {the place, -1, -1}; {.., +2 (2 bytes) flags, ..}
        // Begin with everything 0
        Call(ctx, base, memory_fill, destination + 56, 0u, 48u);
        for (uint32_t i = 0; i < 104; i += 8)
            Store64(destination + i, 0);
        Store16(point + 12, kNone);
        Store16(point + 14, kNone);
        Copy(point, data + 856, 12);
        Call(ctx, base, destination_record_set_point, destination, point);
        Store16(destination + 2, Load16(destination + 2) | kStopsThere);
        return Call(ctx, base, actor_set_destination, actor, destination, 0u);
    }
    Call(ctx, base, actor_take_firing_position, actor, Load32(kNoPoint));
    const uint32_t after = Actor(ctx, actor);
    ForgetDestination(ctx, base, after);
    return 1;
})

// Lets an actor make a gesture, unless it sits in a vehicle.
//   In:  r3: the actor
//        r4 which: which gesture
//        r5 flag: handed on to the action (byte)
//        r6 direction: where to, or 0
//   Out: r3 = 1 if the unit does it
// (name unconfirmed)
H3_REPLACE_INT(82516AC0, actor_make_gesture, {
    constexpr uint32_t kGesture = 42;
    const uint32_t data = Actor(ctx, ctx.r3.u32), which = ctx.r4.u32, flag = ctx.r5.u32, direction = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (Load32(data + 904) != kNone)
        return 0;
    // Make the action for the unit: {what, +4 (byte) how important, +5 (byte) with a direction, +8 which, +12 the direction, ..}
    const uint32_t action = BeginAction(frame.Address(0), kGesture);
    Store32(action + 8, which);
    Store8(action + 24, flag);
    if (direction != 0)
    {
        Store8(action + 5, 1);
        Copy(action + 12, direction, 12);
    }
    // Some gestures give way to other actions sooner than the rest
    const bool isShort = (which >= 17 && which <= 20) || which == 45 || which == 46;
    Store8(action + 4, isShort ? 1 : 2);
    return Call(ctx, base, object_submit_action, Load32(data + 20), action);
})

// Finds what a character's tag says about one of its behaviors, for example how often it may happen. What the tag doesn't say is looked up
// in the tag from which it was made.
//   In:  r3: the character's tag
//        r4 kind: which behavior (2 bytes)
//        r5 which: one of the behaviors below it, or -1 (2 bytes)
//   Out: r3 = the entry of 28 bytes: {the name, ..}, or 0
// (name unconfirmed)
H3_REPLACE_INT(82519258, character_get_entry_for, {
    constexpr uint32_t kNames = 0x820231A8, kParts = 0x82023238, kPartNames = 0x820239E4;
    constexpr uint32_t kPartsOfKind = 10, kPartSize = 20, kEntrySize = 28;
    // The tag has names, so look up the names of the two behaviors
    const uint32_t kind = Extended(ctx.r4.u32), name = Load32(kNames + kind * 4);
    const int32_t which = ctx.r5.s16;
    uint32_t partName = kNone;
    if (which >= 0 && which < Short(kBehaviorChildCounts + kind * 2))
        partName = Load32(kPartNames + Load32(kParts + (kind * kPartsOfKind + uint32_t(which)) * 4) * kPartSize);
    // This tag, then the one from which it was made, and so on
    for (uint32_t tag = ctx.r3.u32; tag != kNone;)
    {
        const uint32_t data = TagData(tag);
        // All entries that the tag has
        const int32_t count = int32_t(Load32(data + 456));
        for (int32_t i = 0; i < count; i = int16_t(i + 1))
            if (const uint32_t entry = Load32(data + 460) + uint32_t(i) * kEntrySize; Load32(entry) == name || Load32(entry) == partName)
            {
                if (entry != 0)
                    return entry;
                break;
            }
        tag = Load32(data + 16);
    }
    return 0;
})

// An actor has got into a vehicle: it may join the squad that the vehicle belongs to.
//   In:  r3 the actor, r4 the vehicle, r5 and r6 (2 bytes) from what it came
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82519CF8, actor_entered_vehicle, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kVehicle = 1, kTurret = 5, kKeepsSquad = 1, kNear = 0x82022850;  // 10
    const uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, from = ctx.r5.u32, how = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (!ActorsAreOn(ctx) || Load8(ObjectEntry(ctx, vehicle) + 3) != kVehicle)
        return ctx.r3.u32;
    const uint32_t unit = Data(ctx, vehicle), data = Actor(ctx, actor);
    const auto IsNear = [&](uint32_t squad) {
        Call(ctx, base, squad_get_distance_to_actor, squad, actor, 0u);
        return ctx.f1.f64 < LoadFloat(kNear);
    };
    const auto Join = [&] {
        if (Call(ctx, base, vehicle_get_physics_type, vehicle) == kTurret && Load32(unit + 16) == kNone)
            return;
        const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(unit));
        if ((properties != 0 && Load32(data + 36) != kNone && (Load32(properties + 32) & kKeepsSquad) != 0)
            || (Load32(data + 36) != kNone && IsNear(Load32(data + 36))))
        {
            Call(ctx, base, actor_change_squad, actor, Extended(Load32(data + 36)));
            return;
        }
        if (Load32(unit + 1280) != kNone && IsNear(Load32(unit + 1280)))
            return;
        // No squad nearby has it: for two seconds it asks the others to come too
        Store8(data + 34, 1);
        Store16(data + 42, 0);
        Store16(data + 40, Load16(TlsSlot(ctx, kGameTime) + 4) * 2);
        Call(ctx, base, actor_set_conversation_target, actor, vehicle);
    };
    Join();
    if (Load8(data + 34) == 0)
        Store32(data + 36, kNone);
    Store16(data + 1392, how);
    Store32(data + 1388, from);
    Store16(data + 1394, Load16(TlsSlot(ctx, kGameTime) + 4) * 15);  // for 15 seconds
    return ctx.r3.u32;
})

// Whoever sits in a vehicle and is steered by nobody, such as a gun, gets an actor in the squad of the driver. Without a driver, or with
// one of another team, that actor goes again.
//   In:  r3 the vehicle
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82519E98, vehicle_update_actors_inside, {
    constexpr uint32_t kUnits = 0x1003;  // characters, vehicles and giants
    const uint32_t vehicle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    if (!ActorsAreOn(ctx))
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, vehicle);
    // Go through all that is attached to the vehicle
    for (uint32_t unit = Load32(data + 12); unit != kNone;)
    {
        const uint32_t child = unit, childData = Data(ctx, child);
        const auto Update = [&] {
            // Only units, and none that a player steers
            if ((ShiftBit(uint32_t(Byte(childData + 154))) & kUnits) == 0 || Load16(childData + 582) != 0xFFFF)
                return;
            const uint32_t character = Load32(TagData(Load32(childData)) + 428), driver = Load32(data + 664), actor = Load32(childData + 364);
            if (character == kNone)
                return;
            // Nobody drives: nobody shoots either
            if (driver == kNone)
            {
                if (actor != kNone)
                    Call(ctx, base, actor_delete, actor, 0u);
                return;
            }
            const uint32_t driverData = Data(ctx, driver);
            if (actor != kNone && uint32_t(Short(Actor(ctx, actor) + 32)) != Load32(driverData + 376))
                Call(ctx, base, actor_delete, actor, 0u);
            if (Load32(childData + 364) != kNone)
                return;
            // A new actor, in the squad of the driver
            const uint32_t other = Load32(driverData + 364), squad = other != kNone ? Load32(Actor(ctx, other) + 48) : kNone;
            const uint32_t made = Call(ctx, base, actor_create_for_unit, child, character, Extended(squad), 0u);
            if (made == kNone)
                return;
            Call(ctx, base, actor_set_active, made, 1u);
            Call(ctx, base, actor_set_team, made, Extended(Load32(driverData + 376)));
        };
        Update();
        unit = Load32(childData + 8);
    }
    return ctx.r3.u32;
})

// An actor no longer wants the seat in a vehicle that it had reserved for itself.
//   In:  r3 actor: who: {.., +1364 the vehicle, .., +1372 bits, +1374 (2 bytes) the seat, or -1, ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8251AF98, actor_give_up_seat, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlayerTeam = 1, kForFriends = 326, kForEnemies = 390, kIsReserved = 1 << 2;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 48);
    // It has none
    if (Load16(data + 1374) == 0xFFFF)
        return actor;
    const uint32_t team = uint32_t(Short(data + 32));
    const bool isFriend = team == kPlayerTeam || True(Call(ctx, base, teams_are_allied, team, kPlayerTeam));
    // Each seat has two reservations: one for each side
    const uint32_t vehicle = Data(ctx, Load32(data + 1364)), seat = uint32_t(Short(data + 1374));
    const uint32_t first = vehicle + (seat + kForFriends) * 4, second = vehicle + (seat + kForEnemies) * 4;
    const bool hasFirst = Load32(first) == actor, hasSecond = Load32(second) == actor;
    if (hasFirst && !isFriend)
        Store32(first, kNone);
    else
    {
        if (hasFirst || !hasSecond || !isFriend)
            return ctx.r3.u32;
        Store32(second, kNone);
    }
    // Forget the seat, but not the vehicle: the search for a seat begins again
    const uint32_t flags = Load16(data + 1372);
    Store16(data + 1374, kNone);
    Store32(data + 1364, kNone);
    Store16(data + 1384, 0);
    Store16(data + 1382, 0);
    Store16(data + 1376, 1);
    Store16(data + 1372, flags & ~kIsReserved);
    // Not again for half a second
    const double rate = Single(double(Short(TlsSlot(ctx, kGameTime) + 4))), half = LoadFloat(kHalf);
    Store16(data + 1378, ToWhole(Single(rate * half + half)));
    return ctx.r3.u32;
})

// Finds the surface on which characters can walk at a point of the level.
//   In:  r3 the point
//   Out: r3 = {part of the level (2 bytes), number of the surface (2 bytes)}, or -1
// (name unconfirmed)
H3_REPLACE_INT(8251B8E8, walkable_surface_at_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kALittle = 0x8203385C;  // 0.2: .2
    const uint32_t point = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t place = frame.Address(0), result = frame.Address(4), above = frame.Address(8);
    // Look a little above the ground, so that the point isn't below it by a hair
    StoreFloat(above, LoadFloat(point));
    Store16(result, kNone);
    StoreFloat(above + 4, LoadFloat(point + 4));
    StoreFloat(above + 8, Single(LoadFloat(point + 8) + LoadFloat(kALittle)));
    Store16(result + 2, 0xFFFF);
    // Which part of the map it is in: {part (byte), cluster (byte)}
    const uint32_t leaf = Call(ctx, base, level_find_leaf_of_point, above, place);
    Store16(place, leaf != kNone ? Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(place), leaf) : kNone);
    if (Load8(place) == 0xFF)
        return Load32(result);
    const uint32_t part = uint32_t(Byte(place)), surfaces = Call(ctx, base, structure_bsp_get_pathfinding_data, part);
    // This part of the level has a tree for finding surfaces, or it has none for characters
    if (int32_t(Load32(surfaces + 112)) <= 0 || Load32(Load32(surfaces + 116)) == kNone)
        return Load32(result);
    const uint32_t surface = Call(ctx, base, bsp2d_find_leaf_large, surfaces, Load32(Load32(surfaces + 116)), point) & 0xFFFF;
    // Answer in the usual form
    if (surface == 0xFFFF)
    {
        Store16(result, kNone);
        Store16(result + 2, 0xFFFF);
    }
    else
    {
        Store16(result, part);
        Store16(result + 2, surface);
    }
    return Load32(result);
})

// May an actor get out to pick something up?
//   In:  r3 the actor, r4 (2 bytes) why: 3 for a thing that it has seen
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251C230, actor_may_leave_for_thing, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kForThing = 3, kFar = 0x820397E4;  // 6
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    const int32_t why = ctx.r4.s16;
    GuestFrame frame(ctx, base, 16);
    if (Load8(data + 1661) != 0 || why != int32_t(kForThing))
        return 1;
    if (Load16(data + 2342) != 1)
        return 0;
    const uint32_t entry = TlsElement(ctx, kProps, Load32(data + 2344), 60), position = Call(ctx, base, prop_reference_position, entry);
    if (Load32(position + 68) != kNone)
        return 1;
    if (Load8(TlsElement(ctx, kTargets, Load32(entry + 12), 196) + 45) != 0)
        return 0;
    // At least three ways to it must be free of enemies
    const uint32_t freeAt = frame.Address(0);
    ctx.f1.f64 = LoadFloat(kFar);
    ctx.f2.f64 = LoadFloat(kZero);
    Store16(freeAt, 0);
    Call(ctx, base, place_is_free_of_friends, actor, 0u, 0u, position + 4, freeAt, 0u);
    return Short(freeAt) >= 3 ? 1 : 0;
})
