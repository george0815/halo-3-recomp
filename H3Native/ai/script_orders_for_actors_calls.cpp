// Functions with which scripts ask about computer players and give them orders.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/all_actors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A9A98, squads_update_spawning);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADB80, actor_has_free_unit);
H3_GAME_FUNCTION(820B3780, actor_can_search);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820BF010, character_get_grenade_properties);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CEBD8, reference_frame_vector_to_world);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820F4EE8, object_vitality_pinned);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82320120, object_ids_equal);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82354898, object_get_outermost_vehicle);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(824F9908, actors_update_team_relations);
H3_GAME_FUNCTION(824FDF70, actor_create_for_unit);
H3_GAME_FUNCTION(82500580, actor_set_team);
H3_GAME_FUNCTION(82500AB8, actor_update_after_teleport);
H3_GAME_FUNCTION(825025C8, actor_delete_with_unit);
H3_GAME_FUNCTION(82502650, actor_destroy);
H3_GAME_FUNCTION(82503138, actor_change_squad);
H3_GAME_FUNCTION(825061D8, ai_reference_iterator_new);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(82508660, ai_choose_vehicle_seats);
H3_GAME_FUNCTION(8250AB20, script_point_get_player_distance);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(8250C9E0, object_is_pathfinding_mobile);
H3_GAME_FUNCTION(8250CCC8, object_marker_point_get);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(82522430, unit_get_importance);
H3_GAME_FUNCTION(8254AAE8, squad_place);
H3_GAME_FUNCTION(8254BD20, vehicle_set_squad);
H3_GAME_FUNCTION(8254D6A8, squad_wake_up_for_a_while);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(82567DD8, speech_play_line_at_place);
H3_GAME_FUNCTION(82577D68, unit_find_near_seats);
H3_GAME_FUNCTION(82577E80, object_permitted_in);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace speech = h3::native::speech;
    using namespace h3::native::vars;
    using namespace h3::native::ai::all_actors;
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

    // Places in the game's memory
    constexpr uint32_t kGestureWait = 0x82026480;  // 8.0: how many seconds lie between two gestures
    constexpr uint32_t kTicksPerSecond = 0x8202AF7C;  // 30.0
    constexpr uint32_t kZeroVectorY = 0x8203AA94;  // the second number of the vector 0, 0, 0
    constexpr uint32_t kZeroVectorZ = 0x8203AA98;  // the third one
    constexpr uint32_t kCompareDistances = 0x8250AC38;  // the function that compares two points by how far away they are

    // Sizes of an entry in some lists of the level and of the game
    constexpr uint32_t kSquadSize = 176, kSquadGroupSize = 36, kSquadDefinitionSize = 64, kFireTeamSize = 96, kPlaceSize = 136;
    constexpr uint32_t kPointSetSize = 52, kPointSize = 60;

    // Bits of an object's health, +276 of its data
    enum HealthBit : uint32_t { kIsDead = 1 << 2, kCannotDie = 1 << 16 };

    // A dead body that will stand up again as a creature of the Flood: eight entries of 16 bytes, which begin with the body
    constexpr uint32_t kRisingBodies = 1020, kRisingBodyCount = 8;

    bool IsAiOn(const PPCContext& ctx) { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; }

    // Lists the actors that are meant and could take a seat: those with a body that are active (+9), at most 320. Returns how many
    constexpr uint32_t kMostActors = 320;
    uint32_t ListActors(PPCContext& ctx, uint8_t* base, uint32_t ai, uint32_t search, uint32_t list)
    {
        uint32_t count = 0;
        Call(ctx, base, ai_reference_search_begin, ai, search);
        while (count < kMostActors)
        {
            const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, search);
            if (actor == 0)
                break;
            if (Load32(actor + 20) != kNone && Load8(actor + 9) != 0)
                Store32(list + count++ * 4, Load32(search));
        }
        return count;
    }

    // Begins to go through the actors of one squad, or through those without a squad. search: {squad, this actor, the next one, a byte}
    void BeginSquadSearch(PPCContext& ctx, uint32_t squad, uint32_t search)
    {
        if (!IsAiOn(ctx))
            return;
        Store32(search, squad);
        Store32(search + 4, kNone);
        Store8(search + 12, 0);
        Store32(search + 8, squad == kNone ? Load32(TlsSlot(ctx, tls::kAiGlobals) + 20) : Load32(TlsElement(ctx, tls::kSquads, squad, kSquadSize)
            + 108));
    }

    // Bodies of the meant squads that will stand up again belong to the new squad then. Returns how many
    uint32_t MoveRisingBodies(PPCContext& ctx, uint8_t* base, uint32_t ai, uint32_t newSquad, uint32_t search)
    {
        constexpr uint32_t kSquadOfBody = 1712;
        uint32_t count = 0;
        for (uint32_t i = 0; i < kRisingBodyCount; ++i)
        {
            const uint32_t body = Load32(TlsSlot(ctx, tls::kAiGlobals) + kRisingBodies + i * 16);
            if (body == kNone)
                continue;
            const uint32_t data = Data(ctx, body);
            if ((Load32(data + 276) & kIsDead) == 0)
                continue;
            // Is its squad among those that are meant?
            Call(ctx, base, ai_reference_iterator_new, ai, search);
            uint32_t squad = Call(ctx, base, squad_iterator_next_filtered, search);
            for (const uint32_t itsSquad = SignedShort(data + kSquadOfBody); squad != 0; squad = Call(ctx, base, squad_iterator_next_filtered,
                search))
            {
                if (itsSquad != Load32(search + 24))
                    continue;
                Store16(data + kSquadOfBody, newSquad);
                ++count;
                break;
            }
        }
        return count;
    }

    // Takes hearing or sight away from those who are meant, or gives it back. A squad has a bit for it, a single actor a byte
    uint32_t SetSense(PPCContext& ctx, uint8_t* base, uint32_t ai, uint32_t search, uint32_t byteOfActor, uint32_t bitOfSquad, uint32_t isGone)
    {
        if (ai == kNone)
            return ai;
        const uint32_t meaning = MeaningOf(ai);
        if (meaning == kOneSquad || meaning == kSquadGroup || meaning == kTaskOfObjective)
            ForEachSquad(ctx, base, ai, search, [&](uint32_t, uint32_t handle) {
                if (!IsAiOn(ctx))
                    return;
                const uint32_t bitsAt = TlsElement(ctx, tls::kSquads, handle, kSquadSize) + 2, bits = Load16(bitsAt);
                Store16(bitsAt, True(isGone) ? bits | bitOfSquad : bits & ~bitOfSquad);
            });
        else
            ForEachActor(ctx, base, ai, search, [&](uint32_t actor) { Store8(actor + byteOfActor, isGone); });
        return 0;
    }

    // The record of a task {the character that leads it, .., +10 (2 bytes) bits, .., +24 when it was ordered to attack, ..}. An objective's entry
    // {.., +2 (2 bytes) its first record}
    uint32_t TaskRecord(const PPCContext& ctx, uint32_t objective, uint32_t task)
    {
        constexpr uint32_t kObjectiveSize = 10, kRecordSize = 56;
        const uint32_t firstTask = Load16(TlsElement(ctx, tls::kObjectives, objective, kObjectiveSize) + 2);
        return TlsSlot(ctx, tls::kTaskRecords) + Signed16(firstTask + task) * kRecordSize;
    }

    // The level's set of points to which a handle of a point belongs, or 0 {.., +32 how many points, +36 the points, 60 bytes each: {.., +32 the
    // place, +44 to which moving thing it belongs, .., +52 the direction}}. A point's handle: the set in the upper half, the point in the lower one
    uint32_t PointSetOf(uint32_t point)
    {
        const uint32_t level = Load32(kScenario);
        if (int32_t(Load32(level + 1060)) <= 0)
            return 0;
        const uint32_t sets = Load32(level + 1064), number = uint32_t(int32_t(point) >> 16);
        if (int32_t(number) < 0 || int32_t(number) >= int32_t(Load32(sets)))
            return 0;
        return Load32(sets + 4) + number * kPointSetSize;
    }
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8250AEF4, do_nothing_aef4, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8250C9DC, do_nothing_c9dc, {
    return ctx.r3.u32;
})

// Counts the vehicles that the actors of a group use; each one only once.
//   In:  r3 ai: whom it is about
//   Out: r3 = how many
H3_REPLACE_INT(82506100, ai_vehicle_count, {
    const uint32_t ai = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    if (ai == kNone)
        return 0;
    const uint32_t search = frame.Address(0);
    Call(ctx, base, ai_reference_search_begin, ai, search);
    // Each thread has a table with a mark for every object. With a new number as the mark all of them are unmarked at once
    const uint32_t table = kClusterWalkRuns + TlsSlot(ctx, tls::kThreadIndex) * 0x4008, numberAt = table + (kClusterWalkNumber - kClusterWalkRuns);
    const uint32_t lastNumber = Load32(numberAt);
    Store8(table, 1);
    Store32(numberAt, lastNumber + 1);
    uint32_t count = 0;
    while (const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, search))
    {
        const uint32_t vehicle = Load32(actor + 904);
        if (vehicle == kNone)
            continue;
        // Was it counted already, for another actor?
        const uint32_t markAt = table + 8 + uint16_t(vehicle) * 4, oldMark = Load32(markAt), mark = Load32(numberAt);
        Store32(markAt, mark);
        if (oldMark != mark)
            ++count;
    }
    Store8(table, 0);
    return count;
})

// Gives a unit an actor to steer it, as described for a squad in the map.
//   In:  r3 the unit
//        r4 squad: which squad
// (name unconfirmed)
H3_REPLACE_INT(825066F0, object_attach_actor, {
    const uint32_t unit = ctx.r3.u32, squad = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t number = uint16_t(squad), level = Load32(kScenario);
    if (!IsAiOn(ctx) || unit == kNone || squad == kNone || int32_t(number) >= int32_t(Load32(level + 908)))
        return unit;
    // The squad in the map {.., +32 bits, .., +48 how many teams, +52 the teams: {.., +8 (2 bytes) which character, ..}}
    constexpr uint32_t kBraindead = 3;
    const uint32_t definition = Load32(level + 912) + number * kSquadDefinitionSize;
    if (int32_t(Load32(definition + 48)) <= 0)
        return unit;
    // The level has a list with the kinds of characters
    const uint32_t characterNumber = SignedShort(Load32(definition + 52) + 8);
    if (characterNumber == kNone)
        return unit;
    const uint32_t character = Load32(Load32(level + 948) + characterNumber * 16 + 12);
    if (character == kNone)
        return unit;
    Call(ctx, base, actor_create_for_unit, unit, character, number, (Load32(definition + 32) >> kBraindead) & 1);
    return Call(ctx, base, squads_update_spawning);
})

// Sets whether the actors of a group can die.
//   In:  r3 ai: whom it is about
//        r4 cannotDie: 1 = they can't
//   Out: r3 = nothing of use
H3_REPLACE_INT(82506978, ai_cannot_die, {
    const uint32_t ai = ctx.r3.u32, cannotDie = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // For one object; those that are dead already stay as they are
    const auto Set = [&](uint32_t object) {
        const uint32_t bitsAt = Data(ctx, object) + 276, bits = Load32(bitsAt);
        if ((bits & kIsDead) == 0)
            Store32(bitsAt, True(cannotDie) ? bits | kCannotDie : bits & ~kCannotDie);
    };
    ForEachActor(ctx, base, ai, frame.Address(0), [&](uint32_t actor) {
        if (const uint32_t unit = Load32(actor + 20); unit != kNone)
        {
            Set(unit);
            return;
        }
        // No body of its own: it steers a swarm. Each creature gets it
        for (uint32_t creature = FirstCreature(ctx, actor); creature != kNone;)
        {
            const uint32_t next = NextCreature(ctx, creature);
            Set(creature);
            creature = next;
        }
    });
    return 0;
})

// Tells whether the health of all actors of a group is as low as it can become.
//   In:  r3 ai: whom it is about
//   Out: r3 = 1 if so
H3_REPLACE_INT(82506AE8, ai_vitality_pinned, {
    const uint32_t ai = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t search = frame.Address(0);
    uint32_t isPinned = 1;
    Call(ctx, base, ai_reference_search_begin, ai, search);
    while (const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, search))
    {
        if (const uint32_t unit = Load32(actor + 20); unit != kNone)
            isPinned = Call(ctx, base, object_vitality_pinned, unit);
        else
        {
            // It steers a swarm: ask for each creature
            for (uint32_t creature = FirstCreature(ctx, actor); creature != kNone && True(isPinned);)
            {
                const uint32_t next = NextCreature(ctx, creature);
                isPinned = Call(ctx, base, object_vitality_pinned, creature);
                creature = next;
            }
        }
        // One that isn't is enough
        if (!True(isPinned))
            break;
    }
    return isPinned;
})

// Gives the actor in one of the turrets of a vehicle or of a unit.
//   In:  r3 ai: who uses the vehicle
//        r4 turret: which turret
//   Out: r3 = its handle, or 0
H3_REPLACE_INT(82506C60, ai_get_turret_ai, {
    const uint32_t ai = ctx.r3.u32, turret = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kUnits = 0x1003;  // kinds of objects, one bit each: 0 characters, 1 vehicles, 12 giants
    constexpr uint32_t kSpawnedTurretCharacter = 428, kNoSeat = 0xFFFF;
    if (ai == kNone)
        return 0;
    Call(ctx, base, ai_reference_search_begin, ai, frame.Address(0));
    const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
    if (actor == 0)
        return 0;
    // Look at what hangs on the vehicle in which the actor sits, or on its own body: the first thing at +12, each next one at +8
    const uint32_t vehicle = Load32(actor + 904), carrier = vehicle != kNone ? vehicle : Load32(actor + 20);
    if (carrier == kNone)
        return 0;
    uint32_t number = 0;
    for (uint32_t child = Load32(Data(ctx, carrier) + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
    {
        // A turret is a unit that doesn't sit in a seat (+582), and whose tag names a character that uses it
        const uint32_t data = Data(ctx, child);
        if ((ShiftBit(Signed8(Load8(data + 154))) & kUnits) == 0 || Load16(data + 582) != kNoSeat
            || Load32(TagData(Load32(data)) + kSpawnedTurretCharacter) == kNone)
            continue;
        if (number != Signed16(turret))
        {
            number = Signed16(number + 1);
            continue;
        }
        // Its actor (+364) as a number for scripts
        const uint32_t turretActor = Load32(data + 364);
        return turretActor != kNone ? (turretActor & 0x1FFFFFFF) | (kOneActor << 29) : 0;
    }
    return 0;
})

// Gives the point of a set that is nearest to an object.
//   In:  r3 the object
//        r4 pointSet: the set, as the handle of one of its points
//   Out: r3 = the point's handle, or -1
H3_REPLACE_INT(82507178, ai_nearest_point, {
    const uint32_t object = ctx.r3.u32, pointSet = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (object == kNone)
        return kNone;
    // The set that the script means, and where the object is
    const uint32_t set = PointSetOf(pointSet), position = frame.Address(0);
    if (set == 0)
        return kNone;
    Call(ctx, base, object_get_origin, object, position);
    // Which of its points is the nearest?
    const uint32_t pointCount = Load32(set + 32), points = Load32(set + 36);
    double bestDistance = Real(kLargest);
    uint32_t best = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(pointCount); ++i)
    {
        Call(ctx, base, ai_point_distance_squared_to_position, points + i * kPointSize + 32, position);
        if (ctx.f1.f64 < bestDistance)
        {
            best = i;
            bestDistance = ctx.f1.f64;
        }
    }
    return best != kNone ? (pointSet & 0xFFFF0000) | uint16_t(best) : kNone;
})

// Deletes the actors of a group, and the vehicles of its squads that no player uses. The actor whose script runs now only gets a mark.
//   In:  r3 ai: whom it is about
//   Out: r3 = nothing of use
H3_REPLACE_INT(82507260, ai_erase, {
    const uint32_t ai = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    if (ai == kNone)
        return ai;
    const uint32_t actorSearch = frame.Address(48);
    // First the actors with their bodies. An actor whose script runs now can't be deleted in the middle of it: it gets a mark (+13)
    ForEachActor(ctx, base, ai, actorSearch, [&](uint32_t actor) {
        if (const uint32_t handle = Load32(actorSearch); handle == Load32(kActorNow))
            Store8(actor + 13, 1);
        else
            Call(ctx, base, actor_delete_with_unit, handle, 0u);
    });
    // Then the vehicles of the squads. A squad has a chain of them {vehicle: .., +1280 its squad, +1284 the next one}
    constexpr uint32_t kVehicle = 1 << 1;
    ForEachSquad(ctx, base, ai, frame.Address(0), [&](uint32_t squad, uint32_t) {
        uint32_t kept = kNone;
        for (uint32_t vehicle = Load32(squad + 116); vehicle != kNone;)
        {
            // Does it still exist? {the table: .., +36 the size of an entry, .., +56 how many, .., +68 the entries}
            const uint32_t table = TlsSlot(ctx, tls::kObjects);
            if (int32_t(uint16_t(vehicle)) >= int32_t(Load32(table + 56)))
                break;
            const uint32_t entry = Load32(table + 68) + Load32(table + 36) * uint16_t(vehicle), salt = SignedShort(entry);
            if (salt == 0 || salt != uint32_t(int32_t(vehicle) >> 16) || (ShiftBit(Load8(entry + 3)) & kVehicle) == 0)
                break;
            const uint32_t data = Load32(entry + 12);
            if (data == 0)
                break;
            // One that a player uses stays, and goes into the new chain
            const uint32_t next = Load32(data + 1284);
            if (True(Call(ctx, base, object_involves_player, vehicle)))
            {
                Store32(data + 1284, kept);
                kept = vehicle;
            }
            else
            {
                Store32(data + 1280, kNone);
                Call(ctx, base, object_delete, vehicle);
            }
            vehicle = next;
        }
        Store32(squad + 116, kept);
    });
    return 0;
})

// Sets whether the actors of a group can hear.
//   In:  r3 ai: whom it is about: actors, or squads
//        r4 isDeaf: 1 = they can't
//   Out: r3 = nothing of use
H3_REPLACE_INT(82507798, ai_set_deaf, {
    const uint32_t ai = ctx.r3.u32, isDeaf = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kIsDeaf = 824, kDeafSquad = 2;
    return SetSense(ctx, base, ai, frame.Address(0), kIsDeaf, kDeafSquad, isDeaf);
})

// Sets whether the actors of a group can see.
//   In:  r3 ai: whom it is about: actors, or squads
//        r4 isBlind: 1 = they can't
//   Out: r3 = nothing of use
H3_REPLACE_INT(82507890, ai_set_blind, {
    const uint32_t ai = ctx.r3.u32, isBlind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kIsBlind = 823, kBlindSquad = 1;
    return SetSense(ctx, base, ai, frame.Address(0), kIsBlind, kBlindSquad, isBlind);
})

// Tells how many actors of a group fight now.
//   In:  r3 ai: whom it is about: a squad, a group of squads, or an actor
//   Out: r3 = how many
H3_REPLACE_INT(82507F98, ai_fighting_count, {
    const uint32_t ai = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kFightingCount = 30;  // of a squad and of a group: how many of them fight
    if (!IsAiOn(ctx))
        return 0;
    const uint32_t number = uint16_t(ai);
    switch (MeaningOf(ai))
    {
    case kOneSquad:
        if (int32_t(number) >= int32_t(Load32(Load32(kScenario) + 908)))
            return 0;
        return Load16(TlsElement(ctx, tls::kSquads, ai, kSquadSize) + kFightingCount);
    case kSquadGroup:
        if (int32_t(number) >= int32_t(Load32(Load32(kScenario) + 896)))
            return 0;
        return Load16(TlsElement(ctx, tls::kSquadGroups, ai, kSquadGroupSize) + kFightingCount);
    case kOneActor:
    case kStartingPlace:
    {
        // A single one fights or doesn't
        const uint32_t actor = Call(ctx, base, ai_handle_get_actor, ai);
        return actor != kNone && True(Call(ctx, base, actor_can_search, actor)) ? 1 : 0;
    }
    default: return 0;
    }
})

// Puts the actors on foot of a group into another squad; those who drive stay. Then new ones appear there, if some are missing.
//   In:  r3 ai: whom it is about
//        r4 squad: the new squad
//   Out: r3 = nothing of use
H3_REPLACE_INT(825080B8, ai_migrate_infanty, {
    const uint32_t ai = ctx.r3.u32, squad = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    constexpr int16_t kIsOnTheWay = 3;  // +1376 how far the actor is with taking a seat
    if (!IsAiOn(ctx))
        return ai;
    const uint32_t search = frame.Address(0);
    uint32_t moved = 0;
    ForEachActor(ctx, base, ai, search, [&](uint32_t) {
        // +1360 the vehicle that it wants or has
        const uint32_t handle = Load32(search), actor = Actor(ctx, handle);
        if (Load32(actor + 1360) != kNone && Short(actor + 1376) >= kIsOnTheWay)
            return;
        Call(ctx, base, actor_change_squad, handle, Signed16(squad));
        ++moved;
    });
    moved += MoveRisingBodies(ctx, base, ai, squad, search);
    return int16_t(moved) > 0 && squad != kNone ? Call(ctx, base, squad_place, squad) : ctx.r3.u32;
})

// Puts all actors of a group into another squad, also those who drive, and the vehicles as well.
//   In:  r3 ai: whom it is about
//        r4 squad: the new squad
//   Out: r3 = nothing of use
H3_REPLACE_INT(82508220, ai_migrate_persistent, {
    const uint32_t ai = ctx.r3.u32, squad = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t search = frame.Address(0);
    uint32_t moved = 0;
    ForEachActor(ctx, base, ai, search, [&](uint32_t) {
        Call(ctx, base, actor_change_squad, Load32(search), Signed16(squad));
        ++moved;
    });
    // The vehicles that belong to the squads, each with the next one at +1284
    ForEachSquad(ctx, base, ai, search, [&](uint32_t oldSquad, uint32_t) {
        for (uint32_t vehicle = Load32(oldSquad + 116); vehicle != kNone;)
        {
            const uint32_t next = Load32(Data(ctx, vehicle) + 1284);
            Call(ctx, base, vehicle_set_squad, vehicle, squad);
            vehicle = next;
        }
    });
    moved += MoveRisingBodies(ctx, base, ai, squad, search);
    // New ones appear if some are missing
    if (int16_t(moved) > 0 && squad != kNone)
        Call(ctx, base, squad_place, squad);
    return Call(ctx, base, squads_update_spawning);
})

// Lets the actors of a group get into the vehicles of their squads.
//   In:  r3 ai: whom it is about
//   Out: r3 = nothing of use
H3_REPLACE_INT(82508510, ai_enter_squad_vehicles, {
    const uint32_t ai = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5248);
    constexpr int32_t kMostSeats = 320;
    constexpr uint32_t kSeatSize = 12;
    const uint32_t countAt = frame.Address(0), search = frame.Address(16), actors = frame.Address(80), seats = frame.Address(1360);
    // Collect the seats of all vehicles of the squads
    int32_t seatCount = 0;
    Call(ctx, base, ai_reference_iterator_new, ai, search);
    while (seatCount < kMostSeats)
    {
        const uint32_t squad = Call(ctx, base, squad_iterator_next_filtered, search);
        if (squad == 0)
            break;
        for (uint32_t vehicle = Load32(squad + 116); vehicle != kNone && seatCount < kMostSeats;)
        {
            Store16(countAt, 0);
            const uint32_t data = Data(ctx, vehicle);
            Call(ctx, base, vehicle_list_seats, vehicle, seats + uint32_t(seatCount) * kSeatSize, countAt,
                Signed16(uint32_t(kMostSeats - seatCount)), 0u);
            vehicle = Load32(data + 1284);
            seatCount = int16_t(seatCount + Load16(countAt));
        }
    }
    // Then the actors, who divide them among themselves
    const uint32_t actorCount = ListActors(ctx, base, ai, search, actors);
    return Call(ctx, base, ai_choose_vehicle_seats, actors, actorCount, seats, uint32_t(seatCount), 0u);
})

// Lets the actors of a group get into a vehicle.
//   In:  r3 ai: whom it is about
//        r4 the vehicle
//        r5 seatName: which seats, or 0 for any
//        r6 isAtOnce: 1 if they shall sit there at once
//   Out: r3 = nothing of use
H3_REPLACE_INT(825090E0, ai_vehicle_enter, {
    const uint32_t ai = ctx.r3.u32, vehicle = ctx.r4.u32, seatName = ctx.r5.u32, isAtOnce = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2160);
    constexpr uint32_t kVehicle = 2, kEmptySeats = 2;
    if (ai == kNone)
        return ai;
    if (Call(ctx, base, object_try_and_get_and_verify_type, vehicle, kVehicle) == 0)
        return 0;
    // The free seats, also those of everything that belongs to the vehicle
    const uint32_t search = frame.Address(0), seats = frame.Address(64), actors = frame.Address(832);
    const uint32_t wholeVehicle = Call(ctx, base, object_get_outermost_vehicle, vehicle);
    const uint32_t seatCount = Call(ctx, base, unit_find_near_seats, wholeVehicle, seatName, 0u, kEmptySeats, seats);
    // And the actors, who divide them among themselves
    const uint32_t actorCount = ListActors(ctx, base, ai, search, actors);
    return Call(ctx, base, ai_choose_vehicle_seats, actors, actorCount, seats, Signed16(seatCount), isAtOnce);
})

// Lets the actors of a group get out of their vehicles.
//   In:  r3 ai: whom it is about
//        r4 seatName: only out of these seats, or -1 for any
//   Out: r3 = nothing of use
H3_REPLACE_INT(825091D0, ai_vehicle_exit, {
    const uint32_t ai = ctx.r3.u32, seatName = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    Call(ctx, base, ai_reference_search_begin, ai, frame.Address(64));
    // Go through all characters of the squad
    const uint32_t result = Call(ctx, base, squad_actors_iterator_next, frame.Address(64));
    if (result == 0)
        return 0;
    // All actors that are meant.
    for (uint32_t actor = result; actor != 0; actor = Call(ctx, base, squad_actors_iterator_next, frame.Address(64)))
    {
        const uint32_t seatCheck = seatName + 1;
        uint32_t mustLeave = (seatCheck == 0 ? 1u : 0u);
        if (seatCheck != 0 && Load32(actor + 904) != kNone)
        {
            const uint32_t unitData = Data(ctx, Load32(actor + 20));
            const uint32_t vehicle = Load32(unitData + 16);
            mustLeave = 0;
            if (vehicle != kNone)
            {
                const uint32_t seat = SignedShort(unitData + 582);
                if (seat != kNone)
                    mustLeave = Call(ctx, base, object_permitted_in, vehicle, seat, seatName);
            }
        }
        // Tell the body to get out.
        if (!True(mustLeave) || Load32(actor + 904) == kNone || Load32(actor + 20) == kNone)
            continue;
        SetToZero(frame.Address(0), 52);
        Store32(frame.Address(0), 13);
        Store8(frame.Address(5), 1);
        Call(ctx, base, object_submit_action, Load32(actor + 20), frame.Address(0));
    }
    return ctx.r3.u32;
})

// Gives the actors of a group the number of those whom they shoot at.
//   In:  r3 ai: whom it is about
//        r4 group: the number
//        r5 onlyThese: 1 if they shoot at nobody else
//   Out: r3 = nothing of use
H3_REPLACE_INT(825097F0, ai_set_targeting_group, {
    const uint32_t ai = ctx.r3.u32, group = ctx.r4.u32, onlyThese = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    if (ai == kNone)
        return ai;
    // Targets have such a number, too
    ForEachActor(ctx, base, ai, frame.Address(0), [&](uint32_t actor) {
        Store16(actor + 1216, group);
        Store8(actor + 1218, onlyThese);
    });
    return 0;
})

// Puts actors that aren't in the level any more back to one of the places where their squad began. If there was one, the squad is filled up.
//   In:  r3 ai: whom it is about: a squad or a group of squads
//   Out: r3 = nothing of use
H3_REPLACE_INT(82509868, ai_teleport_to_starting_location_if_outside_bsp, {
    const uint32_t ai = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2592);
    if (MeaningOf(ai) != kOneSquad && MeaningOf(ai) != kSquadGroup)
        return ai;
    constexpr uint32_t kPlaceBits = 40, kMostTries = 2;
    const uint32_t position = frame.Address(0), actorSearch = frame.Address(16), squadSearch = frame.Address(32), taken = frame.Address(80);
    const uint32_t places = frame.Address(128), lost = frame.Address(1408);
    ForEachSquad(ctx, base, ai, squadSearch, [&](uint32_t, uint32_t squad) {
        // The places in the map where its actors begin: {which team of the squad, which place of the team}, 2 bytes each
        const uint32_t definition = Load32(Load32(kScenario) + 912) + uint16_t(squad) * kSquadDefinitionSize;
        const uint32_t teamCount = Load32(definition + 48), teams = Load32(definition + 52);
        uint32_t placeCount = 0;
        for (uint32_t team = 0; int32_t(team) < int32_t(teamCount); ++team)
        {
            const uint32_t placesOfTeam = Load32(teams + team * kFireTeamSize + 84);
            for (uint32_t place = 0; int32_t(place) < int32_t(placesOfTeam); ++place)
            {
                Store16(places + placeCount * 4, team);
                Store16(places + placeCount * 4 + 2, place);
                ++placeCount;
            }
        }
        if (int16_t(placeCount) <= 0)
            return;
        const auto PlaceAt = [&](uint32_t number) {
            const uint32_t team = SignedShort(places + number * 4), place = SignedShort(places + number * 4 + 2);
            return Load32(Load32(definition + 52) + team * kFireTeamSize + 88) + place * kPlaceSize;
        };

        // Whose body isn't in the level? One bit for each place says whether somebody was put there
        SetToZero(taken, kPlaceBits);
        BeginSquadSearch(ctx, squad, actorSearch);
        uint32_t lostCount = 0;
        while (const uint32_t actor = Call(ctx, base, squad_actor_iterator_next, actorSearch))
        {
            const uint32_t handle = Load32(actorSearch + 4);
            if (!True(Call(ctx, base, actor_has_free_unit, handle)) && Load32(actor + 20) != kNone)
                Store32(lost + lostCount++ * 4, handle);
        }

        uint32_t moved = 0;
        for (uint32_t i = 0; int32_t(i) < int16_t(lostCount); ++i)
        {
            const uint32_t handle = Load32(lost + i * 4);
            // The nearest free place. When all are taken, begin again with all of them
            uint32_t best = kNone;
            for (uint32_t tries = 0; tries < kMostTries && best == kNone; ++tries)
            {
                double bestDistance = Real(kLargest);
                for (uint32_t k = 0; int32_t(k) < int16_t(placeCount); ++k)
                {
                    if ((ShiftBit(k & 0x1F) & Load32(taken + k / 32 * 4)) != 0)
                        continue;
                    // (from the last place that the actor knows)
                    Call(ctx, base, ai_point_distance_squared_to_position, PlaceAt(k) + 8, Actor(ctx, handle) + 856);
                    if (ctx.f1.f64 < bestDistance)
                    {
                        best = k;
                        bestDistance = ctx.f1.f64;
                    }
                }
                if (best == kNone)
                    SetToZero(taken, kPlaceBits);
            }
            if (best == kNone)
                continue;
            // The place {.., +8 where, +20 (2 bytes) to which moving thing it belongs, or none}
            const uint32_t actor = Actor(ctx, handle), unit = Load32(actor + 20), data = Data(ctx, unit), place = PlaceAt(best);
            const uint32_t movingThing = Load16(place + 20);
            if (movingThing == 0xFFFF || !True(Call(ctx, base, object_marker_point_get, movingThing, place + 8, position)))
                Copy(position, place + 8, 12);
            // Out of a vehicle first (+16 what it sits in)
            if (Load32(data + 16) != kNone)
                Call(ctx, base, objects_detach, unit);
            Call(ctx, base, object_move_and_tell, Load32(actor + 20), position, 0u, 0u, 0u, 0u);
            Store32(taken + best / 32 * 4, ShiftBit(best & 0x1F) | Load32(taken + best / 32 * 4));
            Call(ctx, base, actor_update_after_teleport, handle);
            ++moved;
        }
        if (int16_t(moved) > 0)
            Call(ctx, base, squad_place, Load32(squadSearch + 24));
    });
    return 0;
})

// Gives the actors of a group their full health and shield, and new grenades.
//   In:  r3 ai: whom it is about
//   Out: r3 = nothing of use
H3_REPLACE_INT(82509FE8, ai_renew, {
    const uint32_t ai = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Of a unit: +240 and +244 how much health and shield it has at most, +248 and +252 how much now (1 = all); +650 and +651 which grenades it
    // throws, +652 how many of each kind
    const uint32_t search = frame.Address(0);
    ForEachActor(ctx, base, ai, search, [&](uint32_t actor) {
        const uint32_t unit = Load32(actor + 20);
        if (unit == kNone)
            return;
        // What its tag says about the grenades that it has now
        const uint32_t self = Actor(ctx, Load32(search)), body = Load32(self + 20);
        const uint32_t grenadeKind = body != kNone ? Load8(Data(ctx, body) + 650) : 0xFFu;
        const uint32_t settings = Signed8(grenadeKind) != kNone ? Call(ctx, base, character_get_grenade_properties, Load32(self + 92),
            Signed8(grenadeKind)) : 0;
        // Full health and shield, if it can have some
        const double nothing = Real(kZero), full = Real(kOne);
        const uint32_t data = Data(ctx, unit);
        const double mostHealth = Real(data + 240), mostShield = Real(data + 244);
        StoreFloat(data + 248, mostHealth > nothing ? full : nothing);
        StoreFloat(data + 252, mostShield > nothing ? full : nothing);
        if (settings == 0)
            return;
        // As many grenades as in the beginning: a random number between two limits {.., +4 which kind, .., +52 at least, +54 at most}
        const uint32_t fewest = SignedShort(settings + 52), most = Load16(settings + 54), random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
        const uint32_t wanted = (((Signed16(most + 1) - fewest) * random) >> 16) + fewest;
        const uint32_t unitData = Data(ctx, Load32(actor + 20)), heldKind = Load8(unitData + 650);
        const uint32_t count = Signed8(heldKind) != kNone ? Signed8(Load8(unitData + 652 + Signed8(heldKind))) : 0;
        if (int16_t(count) >= int16_t(wanted))
            return;
        const uint32_t kind = SignedShort(settings + 4);
        Store8(unitData + 652 + kind, Load8(unitData + 652 + kind) + wanted - count);
        Store8(unitData + 651, kind);
        Store8(unitData + 650, kind);
    });
    return 0;
})

// Lets the squads of a group stay awake even if no player is near.
//   In:  r3 ai: whom it is about
//        r4 isForced: 1 = stay awake
//   Out: r3 = nothing of use
H3_REPLACE_INT(8250A1E8, ai_force_active, {
    const uint32_t ai = ctx.r3.u32, isForced = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Bits of a squad (+2). Squads without the first one stay as they are; what it says isn't known
    constexpr uint32_t kUnknownBit = 1 << 2, kStaysAwake = 1 << 9;
    const uint32_t meaning = MeaningOf(ai);
    if (!IsAiOn(ctx) || ai == kNone || meaning < kOneSquad || meaning > kStartingPlace)
        return ai;
    const auto Force = [&](uint32_t squad) {
        const uint32_t bits = SignedShort(squad + 2);
        if ((bits & kUnknownBit) == 0)
            return false;
        Store16(squad + 2, True(isForced) ? bits | kStaysAwake : bits & ~kStaysAwake);
        return true;
    };
    if (meaning == kOneSquad || meaning == kSquadGroup)
    {
        // In both cases they are awake for the next seconds
        const uint32_t search = frame.Address(0);
        ForEachSquad(ctx, base, ai, search, [&](uint32_t squad, uint32_t) {
            if (Force(squad))
                Call(ctx, base, squad_wake_up_for_a_while, Load32(search + 24));
        });
        return 0;
    }
    // It is about one actor: take its squad (+48)
    const uint32_t handle = Call(ctx, base, ai_handle_get_actor, ai);
    if (handle == kNone)
        return handle;
    const uint32_t actor = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, tls::kActors), handle);
    if (actor == 0)
        return 0;
    const uint32_t squad = Load32(actor + 48);
    if (squad == kNone || !Force(TlsElement(ctx, tls::kSquads, squad, kSquadSize)))
        return actor;
    return Call(ctx, base, squad_wake_up_for_a_while, Load32(actor + 48));
})

// Puts the squads of a group and their actors into another team.
//   In:  r3 ai: whom it is about
//        r4 team: the new team
//   Out: r3 = nothing of use
H3_REPLACE_INT(8250A360, ai_set_team, {
    const uint32_t ai = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    if (MeaningOf(ai) > kSquadGroup || ai == kNone || int16_t(team) == -1)
        return ai;
    const uint32_t actorSearch = frame.Address(0);
    ForEachSquad(ctx, base, ai, frame.Address(16), [&](uint32_t squad, uint32_t handle) {
        // The squad, for actors that come later, and those that it has now
        Store8(squad + 122, team);
        BeginSquadSearch(ctx, handle, actorSearch);
        while (Call(ctx, base, squad_actor_iterator_next, actorSearch) != 0)
            Call(ctx, base, actor_set_team, Load32(actorSearch + 4), team);
    });
    // Now others may be enemies or friends
    return Call(ctx, base, actors_update_team_relations);
})

// Keeps the actors away from a vehicle and all that belongs to it, or lets them use it again.
//   In:  r3 the vehicle
//        r4 isReserved: 1 = they may not use it
//   Out: r3 = 1 if there is a vehicle
H3_REPLACE_INT(8250A540, ai_vehicle_reserve, {
    const uint32_t vehicle = ctx.r3.u32, isReserved = ctx.r4.u32;
    GuestFrame frame(ctx, base, 816);
    constexpr uint32_t kMostSeats = 64, kSeatSize = 12, kVehicle = 1;
    if (vehicle == kNone)
        return 0;
    // All its seats, also those of what hangs on it: {vehicle, seat, ..}
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);
    Store16(countAt, 0);
    Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMostSeats, 0u);
    const uint32_t seatCount = SignedShort(countAt);
    uint32_t lastVehicle = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(seatCount); ++i)
    {
        // Seats of the same vehicle follow each other
        const uint32_t seatVehicle = Load32(seats + i * kSeatSize);
        if (seatVehicle == lastVehicle)
            continue;
        if (Load8(ObjectEntry(ctx, seatVehicle) + 3) == kVehicle)
        {
            // Two words with one bit for each seat that actors may not use
            const uint32_t data = Data(ctx, seatVehicle), reserved = True(isReserved) ? kNone : 0;
            Store32(data + 1296, reserved);
            Store32(data + 1300, reserved);
        }
        lastVehicle = Load32(seats + i * kSeatSize);
    }
    return 1;
})

// Compares two actors by how important their bodies are.
//   In:  r3 first: the one
//        r4 second: the other
//   Out: r3 = 1 if the second one is more important, or the first one has no body
// (name unconfirmed)
H3_REPLACE_INT(8250A638, actor_is_less_important, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // An actor without a body goes to the end
    const uint32_t unit = Load32(Actor(ctx, first) + 20);
    if (unit == kNone)
        return 1;
    Call(ctx, base, unit_get_importance, unit);
    const double importance = ctx.f1.f64;
    // (The answers come in f1)
    Call(ctx, base, unit_get_importance, Load32(Actor(ctx, second) + 20));
    return ctx.f1.f64 > importance ? 1 : 0;
})

// Plays a line of speech at the points of a set that are nearest to the players.
//   In:  r3 line: what to say
//        r4 pointSet: the set, as the handle of one of its points
//        r5 count: at how many points, 5 at most
//        r6 style: the style of the voice
//   Out: r3 = how long it lasts, in ticks
H3_REPLACE_INT(8250AC68, ai_play_line_on_point_set, {
    const uint32_t line = ctx.r3.u32, pointSet = ctx.r4.u32, count = ctx.r5.u32, style = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    constexpr int32_t kMostPoints = 5;
    constexpr int32_t kNobodyThere = 32767;  // the distance if there is no player
    const uint32_t set = PointSetOf(pointSet);
    if (set == 0)
        return 0;
    const uint32_t pointCount = Load32(set + 32);
    const int32_t wanted = std::min<int32_t>(int16_t(count), kMostPoints), used = int16_t(std::min(wanted, int32_t(pointCount)));
    if (used <= 0)
        return 0;
    // How far is each of its points from the players? {which point, how far}, 2 bytes each
    const uint32_t direction = frame.Address(8), position = frame.Address(24), distances = frame.Address(48);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(set + 32)); ++i)
    {
        Store16(distances + i * 4, i);
        Store16(distances + i * 4 + 2, Call(ctx, base, script_point_get_player_distance, Load32(set + 36) + i * kPointSize));
    }
    // The nearest first
    if (const uint32_t number = Load32(set + 32); number >= 2)
        Call(ctx, base, sort_values, distances, number, kCompareDistances, 0u);
    double longest = Real(kZero);
    for (uint32_t i = 0; int32_t(i) < used; ++i)
    {
        if (Short(distances + i * 4 + 2) >= kNobodyThere)
            continue;
        const uint32_t point = Load32(set + 36) + SignedShort(distances + i * 4) * kPointSize;
        Call(ctx, base, ai_point_get_world_position, point + 32, position);
        Call(ctx, base, vector3d_from_angles, direction, point + 52);
        Call(ctx, base, reference_frame_vector_to_world, Load16(point + 44), direction, direction);
        // The answer comes in f1: how many seconds it lasts
        Call(ctx, base, speech_play_line_at_place, position, direction, line, style);
        if (!(longest > ctx.f1.f64))
            longest = ctx.f1.f64;
    }
    return Signed16(ToWhole(Single(longest * Real(kTicksPerSecond) + Real(kHalf))));
})

// Tells whether an actor of a group runs a script now.
//   In:  r3 ai: whom it is about
//        r4 scriptNumber: which script
//   Out: r3 = 1 if so
H3_REPLACE_INT(8250AEF8, cs_command_script_running, {
    const uint32_t ai = ctx.r3.u32, scriptNumber = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    if (scriptNumber == kNone)
        return 0;
    // An actor can have several scripts that wait for each other: {.., +8 which one, .., +16 the next}
    constexpr uint32_t kRunSize = 392;
    uint32_t isRunning = 0;
    ForEachActor(ctx, base, ai, frame.Address(0), [&](uint32_t actor) {
        // Is it one of them?
        for (uint32_t run = Load32(actor + 2688); run != kNone; run = Load32(TlsElement(ctx, tls::kCommandScripts, run, kRunSize) + 16))
        {
            if (Load32(TlsElement(ctx, tls::kCommandScripts, run, kRunSize) + 8) != scriptNumber)
                continue;
            isRunning = 1;
            break;
        }
    });
    return isRunning;
})

// Kills the actors of a group.
//   In:  r3 ai: whom it is about
//        r4 isSilent: 1 if they shall vanish without a trace
//   Out: r3 = nothing of use
H3_REPLACE_INT(8250B180, ai_kill, {
    const uint32_t ai = ctx.r3.u32, isSilent = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    if (ai == kNone)
        return ai;
    const uint32_t search = frame.Address(0);
    ForEachActor(ctx, base, ai, search, [&](uint32_t) {
        // The one whose script runs now is still needed: only its body dies
        const uint32_t handle = Load32(search);
        Call(ctx, base, actor_destroy, handle, isSilent, handle == Load32(kActorNow) ? 1u : 0u);
    });
    return 0;
})

// Lets the actors of a group change into another shape, if they are of a kind that can.
//   In:  r3 ai: whom it is about
//        r4 shape: 0, 1 or 2
//   Out: r3 = 1 if one of them does
H3_REPLACE_INT(8250C7A8, ai_morph, {
    const uint32_t ai = ctx.r3.u32, shape = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kFloodThatChanges = 0x700000;  // kinds of actors (+4), one bit each
    if (int16_t(shape) < 0 || int16_t(shape) >= 3)
        return 0;
    const uint32_t search = frame.Address(0);
    uint32_t isDone = 0;
    ForEachActor(ctx, base, ai, search, [&](uint32_t actor) {
        // Its character needs settings for that, and has to be one of the three forms now
        const uint32_t settings = Call(ctx, base, character_get_morph_properties, Load32(actor + 92)), handle = Load32(search),
            self = Actor(ctx, handle);
        const bool canChange = (ShiftBit(SignedShort(self + 4)) & kFloodThatChanges) != 0;
        const uint32_t form = canChange ? Call(ctx, base, character_get_morph_form, Load32(self + 92)) : kNone;
        if (settings != 0 && form != kNone)
            isDone |= uint8_t(Call(ctx, base, actor_change_form, handle, Signed16(shape), 0u, 0u));
    });
    return isDone;
})

// Lets a body turn into the creature that the Flood makes of it.
//   In:  r3 unit: the body
//   Out: r3 = 0
H3_REPLACE_INT(8250C888, biped_morph, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kCharacter = 0, kReanimationCharacter = 1112, kMorphMuffins = 1128;  // a kind of object; two tags that a character's tag names
    constexpr uint32_t kTurnIntoFlood = 4, kActionSize = 52;
    if (unit == kNone || (ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & (1 << kCharacter)) == 0)
        return 0;
    const uint32_t definition = TagData(Load32(Data(ctx, unit)));
    if (Load32(definition + kReanimationCharacter) == kNone)
        return 0;
    // Ask the body for the action {which one, the new character, what covers it meanwhile, 4 bytes with choices, ..}
    const uint32_t action = frame.Address(0);
    SetToZero(action, kActionSize);
    Store32(action, kTurnIntoFlood);
    Store32(action + 4, Load32(definition + kReanimationCharacter));
    Store32(action + 8, Load32(definition + kMorphMuffins));
    Store8(action + 12, 0);
    Store8(action + 13, 0);
    Store8(action + 14, kNone);
    Store8(action + 15, 1);
    Call(ctx, base, object_submit_action, unit, action);
    return 0;
})

// An object was made that places of the computer players can belong to: remembers it for them.
//   In:  r3 the object
//   Out: r3 = 1 if there are such places
// (name unconfirmed)
H3_REPLACE_INT(8250CA68, reference_frame_attach_object, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kGiant = 12;
    if (!True(Call(ctx, base, object_is_pathfinding_mobile, object)))
        return 0;
    // The level has a list with the things on which actors can walk while they move: 16 bytes each, which begin with the object's id
    const uint32_t level = Load32(kScenario), data = Data(ctx, object), kind = Load8(data + 154);
    uint32_t isKnown = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(level + 1808)); ++i)
    {
        if (!True(Call(ctx, base, object_ids_equal, Load32(level + 1812) + i * 16, data + 148)))
            continue;
        // {the object, +4 (2 bytes) bit 0: it is a giant, such as a Scarab}
        const uint32_t place = TlsSlot(ctx, tls::kReferenceFrames) + i * 8, bits = Load16(place + 4);
        Store32(place, object);
        Store16(place + 4, Signed8(kind) == kGiant ? bits | 1 : bits & ~1u);
        isKnown = 1;
    }
    return isKnown;
})

// Sets what goes on in a task to its first values.
//   In:  r3 the objective
//        r4 task: which task in it
//   Out: r3 = the time of the game
// (name unconfirmed)
H3_REPLACE_INT(8250D028, ai_task_initialize, {
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32;
    constexpr uint32_t kSuppressCombat = 1 << 4;  // the first word of a task in the map
    constexpr uint32_t kNewBits = 1 << 9, kMayFight = 1 << 11;
    const uint32_t tasks = Load32(Load32(Load32(kScenario) + 1824) + Signed16(objective) * 20 + 12), record = TaskRecord(ctx, objective, task);
    // Nobody leads it, and nothing has happened yet
    for (const uint32_t at : { 0u, 12u, 16u, 20u, 24u, 32u })
        Store32(record + at, kNone);
    Store16(record + 6, kNone);
    Store16(record + 8, kNone);
    for (const uint32_t at : { 4u, 28u, 30u, 48u, 50u })
        Store16(record + at, 0);
    Store32(record + 36, Load32(kZeroVector));
    Store32(record + 40, Load32(kZeroVectorY));
    Store32(record + 44, Load32(kZeroVectorZ));
    // Since when it is so
    Store32(record + 52, Load32(TlsSlot(ctx, kGameTime) + 12));
    const uint32_t isPeaceful = Load16(tasks + Signed16(task) * 204) & kSuppressCombat;
    Store16(record + 10, isPeaceful != 0 ? kNewBits : kNewBits | kMayFight);
    return TlsSlot(ctx, kGameTime);
})

// The leader of a task orders all to throw grenades and attack, with a gesture and a word. Not too often.
//   In:  r3 the objective
//        r4 task: which task in it
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82510AD0, ai_task_leader_order_grenades, {
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kOrderAttack = 48;  // the name of the gesture
    const uint32_t record = TaskRecord(ctx, objective, task), leader = Load32(record);
    if (leader == kNone)
        return objective;
    // Not within eight seconds after the last time
    if (const uint32_t lastTime = Load32(record + 24); lastTime != kNone)
    {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const uint32_t shortest = ToWhole(Single(ToReal(SignedShort(time + 4)) * Real(kGestureWait) + Real(kHalf)));
        if (int32_t(Load32(time + 12) - lastTime) <= int32_t(shortest))
            return objective;
    }
    const uint32_t unit = Load32(Actor(ctx, leader) + 20);
    if (unit == kNone)
        return unit;
    // A gesture is only possible if the body doesn't react to a hit just now; the words come in any case
    const bool canMove = !True(Call(ctx, base, unit_has_active_stimulus, unit));
    if (canMove)
        Call(ctx, base, actor_make_gesture, leader, kOrderAttack, 0u, 0u);
    const uint32_t last = Call(ctx, base, actor_say, leader, speech::kAllThrowGrenades, kNone);
    if (canMove)
        Store32(record + 24, Load32(TlsSlot(ctx, kGameTime) + 12));
    return last;
})

// Sets whether the condition of a task is met.
//   In:  r3 taskHandle: the task's handle
//        r4 isMet: 1 if so
//   Out: r3 = 1 if there is such a task
H3_REPLACE_INT(82511C50, ai_set_task_condition, {
    const uint32_t taskHandle = ctx.r3.u32, isMet = ctx.r4.u32;
    // Two bits of a task's record: the condition is met, or it isn't met. (Without both nobody has set it yet)
    constexpr uint32_t kIsMet = 1, kIsNotMet = 2;
    const uint32_t level = Load32(kScenario), task = (taskHandle >> 16) & 0x1FFF;
    if (MeaningOf(taskHandle) != kTaskOfObjective || int16_t(taskHandle) < 0 || int16_t(taskHandle) >= int32_t(Load32(level + 1820)))
        return 0;
    // The objective in the map {.., +8 how many tasks, ..}
    if (int32_t(task) >= int32_t(Load32(Load32(level + 1824) + Signed16(taskHandle) * 20 + 8)))
        return 0;
    const uint32_t bitsAt = TaskRecord(ctx, taskHandle, task) + 10, bits = Load16(bitsAt);
    Store16(bitsAt, True(isMet) ? (bits | kIsMet) & ~kIsNotMet : (bits & ~kIsMet) | kIsNotMet);
    return 1;
})
